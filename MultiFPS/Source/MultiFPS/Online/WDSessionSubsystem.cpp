// Copyright Epic Games, Inc. All Rights Reserved.

#include "Online/WDSessionSubsystem.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Interfaces/OnlineSessionInterface.h"
#include "OnlineSessionSettings.h"
#include "OnlineSubsystemUtils.h"
#include "Progression/WDProfileSubsystem.h"
#include "MultiFPS.h"

namespace WDSession
{
	/** The host's name, carried in the session's settings. */
	const FName HostNameKey(TEXT("WDHOSTNAME"));
	constexpr int32 MaxResults = 20;
}

UWDSessionSubsystem* UWDSessionSubsystem::Get(const UObject* WorldContextObject)
{
	const UWorld* World = GEngine ? GEngine->GetWorldFromContextObject(WorldContextObject, EGetWorldErrorMode::ReturnNull) : nullptr;
	const UGameInstance* GameInstance = World ? World->GetGameInstance() : nullptr;
	return GameInstance ? GameInstance->GetSubsystem<UWDSessionSubsystem>() : nullptr;
}

void UWDSessionSubsystem::AdvertiseGame(int32 MaxPlayers)
{
	const UWorld* World = GetWorld();
	const IOnlineSessionPtr Sessions = Online::GetSessionInterface(World);
	if (!World || !Sessions.IsValid() || Sessions->GetNamedSession(NAME_GameSession))
	{
		return;
	}

	FString HostName = FPlatformProcess::ComputerName();
	const UWDProfileSubsystem* Profiles = GetGameInstance()->GetSubsystem<UWDProfileSubsystem>();
	if (Profiles && World->GetNetMode() != NM_DedicatedServer && !Profiles->GetProfile().DisplayName.IsEmpty())
	{
		HostName = Profiles->GetProfile().DisplayName;
	}

	FOnlineSessionSettings Settings;
	Settings.bIsLANMatch = true;
	Settings.bIsDedicated = World->GetNetMode() == NM_DedicatedServer;
	Settings.NumPublicConnections = MaxPlayers;
	Settings.bShouldAdvertise = true;
	// Rounds are five against five from the start: the engine starts the session with the match (AGameSession), and
	// from then on the lobby stops answering searches until the match ends. Full games never answer either.
	Settings.bAllowJoinInProgress = false;
	Settings.bUsesPresence = false;
	Settings.Set(WDSession::HostNameKey, HostName, EOnlineDataAdvertisementType::ViaOnlineService);
	const bool bCreated = Sessions->CreateSession(0, NAME_GameSession, Settings);
	UE_LOGF(LogMultiFPS, Log, "Advertising %ls's game for %d players: %ls", *HostName, MaxPlayers, bCreated ? TEXT("ok") : TEXT("failed"));
}

void UWDSessionSubsystem::LeaveGame()
{
	const IOnlineSessionPtr Sessions = Online::GetSessionInterface(GetWorld());
	if (Sessions.IsValid() && Sessions->GetNamedSession(NAME_GameSession))
	{
		Sessions->DestroySession(NAME_GameSession);
	}
}

void UWDSessionSubsystem::FindGames()
{
	const IOnlineSessionPtr Sessions = Online::GetSessionInterface(GetWorld());
	if (bSearching)
	{
		return;
	}
	if (!Sessions.IsValid())
	{
		FoundGames.Reset();
		OnGamesFound.Broadcast(false);
		return;
	}

	Search = MakeShared<FOnlineSessionSearch>();
	Search->bIsLanQuery = true;
	Search->MaxSearchResults = WDSession::MaxResults;
	bSearching = true;
	FindHandle = Sessions->AddOnFindSessionsCompleteDelegate_Handle(FOnFindSessionsCompleteDelegate::CreateUObject(this, &ThisClass::HandleFindComplete));
	if (!Sessions->FindSessions(0, Search.ToSharedRef()))
	{
		HandleFindComplete(false);
	}
}

void UWDSessionSubsystem::HandleFindComplete(bool bSucceeded)
{
	if (const IOnlineSessionPtr Sessions = Online::GetSessionInterface(GetWorld()))
	{
		Sessions->ClearOnFindSessionsCompleteDelegate_Handle(FindHandle);
	}
	bSearching = false;

	FoundGames.Reset();
	for (const FOnlineSessionSearchResult& Result : Search.IsValid() ? Search->SearchResults : TArray<FOnlineSessionSearchResult>())
	{
		FWDFoundGame& Game = FoundGames.AddDefaulted_GetRef();
		if (!Result.Session.SessionSettings.Get(WDSession::HostNameKey, Game.HostName))
		{
			Game.HostName = Result.Session.OwningUserName;
		}
		Game.MaxPlayers = Result.Session.SessionSettings.NumPublicConnections;
		Game.Players = FMath::Max(0, Game.MaxPlayers - Result.Session.NumOpenPublicConnections);
	}
	UE_LOGF(LogMultiFPS, Log, "Game search %ls: %d found", bSucceeded ? TEXT("done") : TEXT("failed"), FoundGames.Num());
	OnGamesFound.Broadcast(bSucceeded);
}

bool UWDSessionSubsystem::JoinGame(int32 Index)
{
	const IOnlineSessionPtr Sessions = Online::GetSessionInterface(GetWorld());
	if (!Sessions.IsValid() || !Search.IsValid() || !Search->SearchResults.IsValidIndex(Index))
	{
		return false;
	}

	// Out of the last game's session first
	if (Sessions->GetNamedSession(NAME_GameSession))
	{
		Sessions->DestroySession(NAME_GameSession, FOnDestroySessionCompleteDelegate::CreateWeakLambda(this, [this, Index](FName, bool)
		{
			JoinFound(Index);
		}));
	}
	else
	{
		JoinFound(Index);
	}
	return true;
}

void UWDSessionSubsystem::JoinFound(int32 Index)
{
	const IOnlineSessionPtr Sessions = Online::GetSessionInterface(GetWorld());
	if (!Sessions.IsValid() || !Search.IsValid() || !Search->SearchResults.IsValidIndex(Index))
	{
		OnJoinGameFailed.Broadcast();
		return;
	}

	JoinHandle = Sessions->AddOnJoinSessionCompleteDelegate_Handle(FOnJoinSessionCompleteDelegate::CreateWeakLambda(this,
		[this](FName SessionName, EOnJoinSessionCompleteResult::Type Result)
		{
			const IOnlineSessionPtr JoinedSessions = Online::GetSessionInterface(GetWorld());
			FString Address;
			if (JoinedSessions.IsValid())
			{
				JoinedSessions->ClearOnJoinSessionCompleteDelegate_Handle(JoinHandle);
			}
			APlayerController* Controller = GetGameInstance()->GetFirstLocalPlayerController();
			if (Result != EOnJoinSessionCompleteResult::Success || !JoinedSessions.IsValid() || !Controller
				|| !JoinedSessions->GetResolvedConnectString(SessionName, Address))
			{
				UE_LOGF(LogMultiFPS, Warning, "Could not join the game: %ls", LexToString(Result));
				OnJoinGameFailed.Broadcast();
				return;
			}
			UE_LOGF(LogMultiFPS, Log, "Joined the game at %ls", *Address);
			Controller->ClientTravel(Address, TRAVEL_Absolute);
		}));
	if (!Sessions->JoinSession(0, NAME_GameSession, Search->SearchResults[Index]))
	{
		Sessions->ClearOnJoinSessionCompleteDelegate_Handle(JoinHandle);
		OnJoinGameFailed.Broadcast();
	}
}
