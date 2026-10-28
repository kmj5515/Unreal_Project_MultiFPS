// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "WDSessionSubsystem.generated.h"

class FOnlineSessionSearch;

/** A game FindGames found. */
struct FWDFoundGame
{
	FString HostName;
	int32 Players = 0;
	int32 MaxPlayers = 0;
};

DECLARE_MULTICAST_DELEGATE_OneParam(FWDOnGamesFound, bool /*bSucceeded*/);
DECLARE_MULTICAST_DELEGATE(FWDOnJoinGameFailed);

/**
 * Games on the local network through the online subsystem's sessions (OnlineSubsystemNull, LAN). A lobby advertises
 * itself while it is up and not full (AWDLobbyGameMode), and stays hidden through the match it starts; the main menu
 * searches for them, joins one and leaves whatever session it was in when it opens. Joining by address keeps working
 * without any of this, a match in progress included.
 */
UCLASS()
class MULTIFPS_API UWDSessionSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	static UWDSessionSubsystem* Get(const UObject* WorldContextObject);

	/** Server: advertises this game, unless it already is. */
	void AdvertiseGame(int32 MaxPlayers);

	/** Leaves the session this game hosts or joined, if any. */
	void LeaveGame();

	/** Searches the local network; OnGamesFound tells when it is done. */
	void FindGames();
	bool IsSearching() const { return bSearching; }
	const TArray<FWDFoundGame>& GetFoundGames() const { return FoundGames; }
	FWDOnGamesFound OnGamesFound;

	/** Joins the found game at Index and travels there; OnJoinGameFailed if that does not work out. */
	bool JoinGame(int32 Index);
	FWDOnJoinGameFailed OnJoinGameFailed;

private:
	void HandleFindComplete(bool bSucceeded);
	void JoinFound(int32 Index);

	TSharedPtr<FOnlineSessionSearch> Search;
	TArray<FWDFoundGame> FoundGames;
	FDelegateHandle FindHandle;
	FDelegateHandle JoinHandle;
	bool bSearching = false;
};
