// Copyright Epic Games, Inc. All Rights Reserved.

#include "Player/WDPlayerController.h"
#include "Character/WDCharacter.h"
#include "Comms/WDChatComponent.h"
#include "Comms/WDPingComponent.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "Engine/LocalPlayer.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "Game/WDControlZone.h"
#include "Game/WDGameMode.h"
#include "Game/WDGameState.h"
#include "Input/WDInputConfig.h"
#include "Input/WDInputHelpers.h"
#include "Input/WDInputSettings.h"
#include "InputAction.h"
#include "InputMappingContext.h"
#include "Net/UnrealNetwork.h"
#include "Player/WDCheatManager.h"
#include "Player/WDPlayerCameraManager.h"
#include "Player/WDPlayerState.h"
#include "Progression/WDProfileSubsystem.h"
#include "Settings/WDGameUserSettings.h"
#include "Squad/WDSquadComponent.h"
#include "TimerManager.h"
#include "UI/WDLanguage.h"
#include "Vehicle/WDVehicleSeatComponent.h"
#include "MultiFPS.h"
#include "Weapon/WDWeaponCatalog.h"
#include "Weapon/WDEquipmentComponent.h"
#include "Weapon/WDWeapon.h"

namespace WDPlayerInput
{
	// Above the pawn contexts, which use 0
	constexpr int32 MappingPriority = 1;
}

namespace WDFlash
{
	// The last part of a flash, over which the view and the sound come back
	constexpr float RecoverFraction = 0.5f;
}

AWDPlayerController::AWDPlayerController()
{
	// Test commands such as WDDamageSelf, where cheats are allowed
	CheatClass = UWDCheatManager::StaticClass();
	PlayerCameraManagerClass = AWDPlayerCameraManager::StaticClass();

	PingComponent = CreateDefaultSubobject<UWDPingComponent>(TEXT("PingComponent"));
	ChatComponent = CreateDefaultSubobject<UWDChatComponent>(TEXT("ChatComponent"));
}

void AWDPlayerController::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME_CONDITION(AWDPlayerController, SpectatedPlayer, COND_OwnerOnly);
	DOREPLIFETIME_CONDITION(AWDPlayerController, bDeployRequested, COND_OwnerOnly);
}

void AWDPlayerController::GetPlayerViewPoint(FVector& OutLocation, FRotator& OutRotation) const
{
	Super::GetPlayerViewPoint(OutLocation, OutRotation);

	// Replication decides what this player gets from where it looks from; a remote spectator's camera is near
	// the watched teammate, whom the server places exactly
	if (!IsLocalController())
	{
		if (const APawn* Watched = GetSpectatedPawn())
		{
			OutLocation = Watched->GetActorLocation();
		}
	}
}

APawn* AWDPlayerController::GetSpectatedPawn() const
{
	APawn* Watched = SpectatedPlayer ? SpectatedPlayer->GetPawn() : nullptr;
	const AWDCharacter* WatchedCharacter = Cast<AWDCharacter>(Watched);
	return WatchedCharacter && WatchedCharacter->IsDead() ? nullptr : Watched;
}

bool AWDPlayerController::IsWaitingToDeploy() const
{
	const AWDCharacter* PossessedCharacter = Cast<AWDCharacter>(GetPawn());
	return !GetPawn() || (PossessedCharacter && PossessedCharacter->IsDead());
}

void AWDPlayerController::ServerCycleSpectate_Implementation(int32 Direction)
{
	if (IsWaitingToDeploy())
	{
		SetSpectatedPlayer(FindSpectateTarget(SpectatedPlayer, Direction >= 0 ? 1 : -1));
	}
}

void AWDPlayerController::HandleSpectatedPlayerLost()
{
	// A leaving teammate still has a pawn now
	SetSpectatedPlayer(FindSpectateTarget(SpectatedPlayer, 1, SpectatedPlayer));
}

AWDPlayerState* AWDPlayerController::FindSpectateTarget(const AWDPlayerState* From, int32 Direction, const AWDPlayerState* Excluded) const
{
	const AWDPlayerState* Self = GetPlayerState<AWDPlayerState>();
	const AGameStateBase* GameState = GetWorld()->GetGameState();
	if (!Self || !GameState || Self->GetTeamIndex() == INDEX_NONE)
	{
		return nullptr;
	}

	// Living teammates, squadmates first and then by name, so the order holds from one call to the next
	const UWDSquadComponent* Squads = UWDSquadComponent::Get(this);
	const FWDSquad* OwnSquad = Squads ? Squads->FindSquadOf(Self) : nullptr;
	const auto IsSquadmate = [OwnSquad](const AWDPlayerState* Other) { return OwnSquad && OwnSquad->Members.Contains(Other); };
	TArray<AWDPlayerState*> Candidates;
	for (APlayerState* Other : GameState->PlayerArray)
	{
		AWDPlayerState* Teammate = Cast<AWDPlayerState>(Other);
		const APawn* TeammatePawn = Teammate ? Teammate->GetPawn() : nullptr;
		const AWDCharacter* TeammateCharacter = Cast<AWDCharacter>(TeammatePawn);
		if (Teammate && Teammate != Self && Teammate != Excluded && Teammate->GetTeamIndex() == Self->GetTeamIndex() && TeammatePawn
			&& !(TeammateCharacter && TeammateCharacter->IsDead()))
		{
			Candidates.Add(Teammate);
		}
	}
	if (Candidates.IsEmpty())
	{
		return nullptr;
	}
	Candidates.Sort([&IsSquadmate](const AWDPlayerState& A, const AWDPlayerState& B)
	{
		const bool bSquadA = IsSquadmate(&A);
		const bool bSquadB = IsSquadmate(&B);
		return bSquadA != bSquadB ? bSquadA : A.GetPlayerName() < B.GetPlayerName();
	});

	// A From that is no longer in the list starts again from the top
	const int32 Current = Candidates.IndexOfByKey(From);
	const int32 Next = Current == INDEX_NONE ? (Direction >= 0 ? 0 : Candidates.Num() - 1) : (Current + Direction + Candidates.Num()) % Candidates.Num();
	return Candidates[Next];
}

void AWDPlayerController::SetSpectatedPlayer(AWDPlayerState* NewSpectatedPlayer)
{
	if (SpectatedPlayer == NewSpectatedPlayer)
	{
		return;
	}
	SpectatedPlayer = NewSpectatedPlayer;
	UE_LOGF(LogMultiFPS, Verbose, "%ls watches %ls", PlayerState ? *PlayerState->GetPlayerName() : *GetName(), NewSpectatedPlayer ? *NewSpectatedPlayer->GetPlayerName() : TEXT("nobody"));
	if (IsLocalController())
	{
		OnRep_DeployState();
	}
}

void AWDPlayerController::ServerRequestDeploy_Implementation()
{
	AWDGameMode* GameMode = GetWorld()->GetAuthGameMode<AWDGameMode>();
	if (IsWaitingToDeploy() && GameMode && GameMode->RequestDeploy(this))
	{
		SetDeployRequested(true);
	}
}

void AWDPlayerController::SetDeployRequested(bool bRequested)
{
	if (bDeployRequested == bRequested)
	{
		return;
	}
	bDeployRequested = bRequested;
	if (IsLocalController())
	{
		OnRep_DeployState();
	}
}

void AWDPlayerController::OnRep_DeployState()
{
	OnDeployStateChanged.Broadcast();
}

void AWDPlayerController::PawnLeavingGame()
{
	// The possessed pawn may be a vehicle. Take the character out first so the vehicle stays and the character is destroyed.
	AWDCharacter* OnFootCharacter = OwnedCharacter.Get();
	if (UWDVehicleSeatComponent* Seats = OnFootCharacter ? OnFootCharacter->GetVehicleSeats() : nullptr)
	{
		Seats->ExitSeat(OnFootCharacter);
	}

	Super::PawnLeavingGame();
}

void AWDPlayerController::SetupInputComponent()
{
	Super::SetupInputComponent();

	UEnhancedInputComponent* EnhancedInput = Cast<UEnhancedInputComponent>(InputComponent);
	if (!EnhancedInput)
	{
		UE_LOGF(LogMultiFPS, Error, "%ls needs an EnhancedInputComponent", *GetName());
		return;
	}

	// The engine sets up input only for local players, so remote controllers on the server never load the config
	const UWDPlayerInputConfig* Config = LoadInputConfig();
	if (!Config)
	{
		return;
	}

	EnhancedInput->BindAction(Config->InteractAction, ETriggerEvent::Started, this, &ThisClass::Input_Interact);
	EnhancedInput->BindAction(Config->InteractAction, ETriggerEvent::Completed, this, &ThisClass::Input_StopInteract);
	EnhancedInput->BindAction(Config->ScoreboardAction, ETriggerEvent::Started, this, &ThisClass::Input_ShowScoreboard);
	EnhancedInput->BindAction(Config->ScoreboardAction, ETriggerEvent::Completed, this, &ThisClass::Input_HideScoreboard);
	EnhancedInput->BindAction(Config->ShopAction, ETriggerEvent::Started, this, &ThisClass::Input_ToggleShop);
	EnhancedInput->BindAction(Config->SquadAction, ETriggerEvent::Started, this, &ThisClass::Input_ToggleSquadMenu);
	EnhancedInput->BindAction(Config->LoadoutAction, ETriggerEvent::Started, this, &ThisClass::Input_ToggleLoadout);
	EnhancedInput->BindAction(Config->MapAction, ETriggerEvent::Started, this, &ThisClass::Input_ToggleMap);
	EnhancedInput->BindAction(Config->MenuAction, ETriggerEvent::Started, this, &ThisClass::Input_ToggleGameMenu);
	EnhancedInput->BindAction(Config->PingAction, ETriggerEvent::Started, this, &ThisClass::Input_Ping);
	EnhancedInput->BindAction(Config->ChatAction, ETriggerEvent::Started, this, &ThisClass::Input_OpenChat);
	EnhancedInput->BindAction(Config->DebugStatsAction, ETriggerEvent::Started, this, &ThisClass::Input_ToggleDebugStats);
	for (int32 Slot = 0; Slot < Config->SlotActions.Num(); ++Slot)
	{
		EnhancedInput->BindAction(Config->SlotActions[Slot], ETriggerEvent::Started, this, &ThisClass::Input_SlotKey, Slot);
	}

	// The keys the player rebound, for every context this player will use
	WDInput::RegisterPlayerMappableKeys(GetLocalPlayer());
	if (UEnhancedInputLocalPlayerSubsystem* InputSubsystem = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(GetLocalPlayer()))
	{
		InputSubsystem->ControlMappingsRebuiltDelegate.AddUniqueDynamic(this, &ThisClass::HandleControlMappingsRebuilt);
	}
	WDInput::MoveMappingContext(Config->MappingContext, WDPlayerInput::MappingPriority, nullptr, this);
}

void AWDPlayerController::OnPossess(APawn* InPawn)
{
	Super::OnPossess(InPawn);

	if (AWDCharacter* OnFootCharacter = Cast<AWDCharacter>(InPawn))
	{
		OwnedCharacter = OnFootCharacter;
	}

	// Back in the fight
	if (!IsWaitingToDeploy())
	{
		SetSpectatedPlayer(nullptr);
		SetDeployRequested(false);
	}
}

void AWDPlayerController::OnRep_PlayerState()
{
	Super::OnRep_PlayerState();

	if (AWDGameState* WDGameState = GetWorld()->GetGameState<AWDGameState>())
	{
		WDGameState->NotifyLocalTeamChanged();
	}
	SendSavedLoadout();
}

void AWDPlayerController::BeginPlay()
{
	Super::BeginPlay();

	// A listen server's or standalone player's PlayerState is there from the start
	SendSavedLoadout();
}

void AWDPlayerController::SendSavedLoadout()
{
	if (bSentSavedLoadout || !IsLocalController() || !PlayerState)
	{
		return;
	}
	bSentSavedLoadout = true;

	// The profile first: the loadout is checked against the level it brings
	if (const UWDProfileSubsystem* Profiles = UWDProfileSubsystem::Get(this))
	{
		ServerSetProfile(Profiles->GetProfile().DisplayName, Profiles->GetProfile().Experience);
	}

	const TArray<TSubclassOf<AWDWeapon>> Weapons = UWDLoadoutSaveGame::FromSaved(UWDLoadoutSaveGame::Load()->LastLoadout);
	if (!Weapons.IsEmpty())
	{
		ServerSetLoadout(Weapons);
	}
}

void AWDPlayerController::ServerSetLoadout_Implementation(const TArray<TSubclassOf<AWDWeapon>>& Weapons)
{
	const AWDGameState* WDGameState = GetWorld()->GetGameState<AWDGameState>();
	const UWDWeaponCatalog* Catalog = WDGameState ? WDGameState->GetWeaponCatalog() : nullptr;
	AWDPlayerState* WDPlayerState = GetPlayerState<AWDPlayerState>();
	if (!WDPlayerState || (!Weapons.IsEmpty() && (!Catalog || Catalog->GetLoadoutPrice(Weapons) == INDEX_NONE
		|| !Catalog->AreUnlocked(Weapons, WDPlayerState->GetPlayerLevel()))))
	{
		return;
	}
	WDPlayerState->SetLoadoutSelection(Weapons);
}

void AWDPlayerController::ServerSetProfile_Implementation(const FString& Name, int32 Experience)
{
	AWDPlayerState* WDPlayerState = GetPlayerState<AWDPlayerState>();
	if (!WDPlayerState)
	{
		return;
	}
	// Kept on the player's machine, so taken as it comes; only kept in range
	WDPlayerState->SetProfileExperience(Experience);
	const FString CleanName = WDProgression::SanitizeName(Name);
	AGameModeBase* GameMode = GetWorld()->GetAuthGameMode();
	if (GameMode && !CleanName.IsEmpty() && CleanName != WDPlayerState->GetPlayerName())
	{
		GameMode->ChangeName(this, CleanName, false);
	}
}

void AWDPlayerController::NotifyLevelUp(int32 OldLevel, int32 NewLevel)
{
	TArray<FText> Lines;
	Lines.Add(FText::Format(NSLOCTEXT("WDPlayerController", "LevelUp", "LEVEL {0}"), FText::AsNumber(NewLevel)));

	const AWDGameState* WDGameState = GetWorld()->GetGameState<AWDGameState>();
	const UWDWeaponCatalog* Catalog = WDGameState ? WDGameState->GetWeaponCatalog() : nullptr;
	for (int32 Index = 0; Catalog && Index < Catalog->Items.Num(); ++Index)
	{
		const FWDWeaponShopItem& Item = Catalog->Items[Index];
		if (Item.WeaponClass && Item.UnlockLevel > OldLevel && Item.UnlockLevel <= NewLevel)
		{
			Lines.Add(FText::Format(NSLOCTEXT("WDPlayerController", "WeaponUnlocked", "Unlocked: {0}"), GetDefault<AWDWeapon>(Item.WeaponClass)->DisplayName));
		}
	}
	ShowNotice(FText::Join(FText::AsCultureInvariant(TEXT("\n")), Lines));
}

void AWDPlayerController::ServerSelectSpawn_Implementation(APlayerStart* Start)
{
	const AWDGameState* WDGameState = GetWorld()->GetGameState<AWDGameState>();
	AWDPlayerState* WDPlayerState = GetPlayerState<AWDPlayerState>();
	if (!WDPlayerState || !WDGameState || (Start && !WDGameState->IsTeamStart(Start, WDPlayerState->GetTeamIndex())))
	{
		return;
	}
	WDPlayerState->SetSelectedSpawn(Start);
}

void AWDPlayerController::ServerSelectSquadSpawn_Implementation(AWDPlayerState* Squadmate)
{
	AWDPlayerState* WDPlayerState = GetPlayerState<AWDPlayerState>();
	const UWDSquadComponent* Squads = UWDSquadComponent::Get(this);
	if (!WDPlayerState || !Squads || Squadmate == WDPlayerState || !Squads->AreSquadmates(WDPlayerState, Squadmate))
	{
		return;
	}
	WDPlayerState->SetSelectedSquadmate(Squadmate);
}

void AWDPlayerController::ServerSelectZoneSpawn_Implementation()
{
	const AWDGameState* WDGameState = GetWorld()->GetGameState<AWDGameState>();
	AWDPlayerState* WDPlayerState = GetPlayerState<AWDPlayerState>();
	const AWDControlZone* Zone = WDGameState ? WDGameState->GetActiveZone() : nullptr;
	if (!WDPlayerState || !Zone || !Zone->IsSpawnableFor(WDPlayerState->GetTeamIndex()))
	{
		return;
	}
	WDPlayerState->SetZoneSpawnSelected();
}

void AWDPlayerController::ClientLoadoutCharged_Implementation(int32 Price, bool bFellBack)
{
	OnLoadoutCharged.Broadcast(Price, bFellBack);
}

UWDPlayerInputConfig* AWDPlayerController::LoadInputConfig()
{
	if (!LoadedInputConfig)
	{
		LoadedInputConfig = WDInput::LoadConfig(InputConfig, GetDefault<UWDInputSettings>()->PlayerInput, *this);
	}
	return LoadedInputConfig;
}

void AWDPlayerController::Input_Interact()
{
	ServerInteract();
}

void AWDPlayerController::Input_StopInteract()
{
	// Sent even before the revive has replicated back, so a quick tap cannot leave one running
	ServerStopInteract();
}

void AWDPlayerController::Input_ShowScoreboard()
{
	OnScoreboardRequested.Broadcast(true);
}

void AWDPlayerController::Input_HideScoreboard()
{
	OnScoreboardRequested.Broadcast(false);
}

void AWDPlayerController::Input_ToggleShop()
{
	OnShopRequested.Broadcast();
}

void AWDPlayerController::Input_ToggleLoadout()
{
	OnLoadoutRequested.Broadcast();
}

void AWDPlayerController::Input_ToggleMap()
{
	OnMapRequested.Broadcast();
}

void AWDPlayerController::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	// The local player and its input subsystem outlive this controller across travel
	if (UEnhancedInputLocalPlayerSubsystem* InputSubsystem = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(GetLocalPlayer()))
	{
		InputSubsystem->ControlMappingsRebuiltDelegate.RemoveDynamic(this, &ThisClass::HandleControlMappingsRebuilt);
	}

	Super::EndPlay(EndPlayReason);
}

void AWDPlayerController::HandleControlMappingsRebuilt()
{
	OnKeyBindingsChanged.Broadcast();
}

void AWDPlayerController::Input_ToggleGameMenu()
{
	OnGameMenuRequested.Broadcast();
}

void AWDPlayerController::Input_Ping()
{
	PingComponent->RequestPing();
}

void AWDPlayerController::Input_OpenChat()
{
	OnChatRequested.Broadcast();
}

void AWDPlayerController::Input_ToggleDebugStats()
{
	// Remembered with the other settings, so the overlay stays as left
	if (UWDGameUserSettings* Settings = UWDGameUserSettings::Get())
	{
		Settings->SetDebugStatsShown(!Settings->IsDebugStatsShown());
		Settings->SaveSettings();
		OnDebugStatsToggled.Broadcast();
	}
}

void AWDPlayerController::ChatAll(const FString& Text)
{
	ChatComponent->Send(EWDChatChannel::All, Text);
}

void AWDPlayerController::ChatTeam(const FString& Text)
{
	ChatComponent->Send(EWDChatChannel::Team, Text);
}

void AWDPlayerController::ChatSquad(const FString& Text)
{
	ChatComponent->Send(EWDChatChannel::Squad, Text);
}

void AWDPlayerController::Input_ToggleSquadMenu()
{
	OnSquadMenuRequested.Broadcast();
}

void AWDPlayerController::Input_SlotKey(int32 Slot)
{
	// The possessed pawn is known on the owning client, unlike OwnedCharacter
	AWDCharacter* OnFootCharacter = Cast<AWDCharacter>(GetPawn());
	if (OnFootCharacter && !OnFootCharacter->IsSeated())
	{
		OnFootCharacter->GetEquipment()->EquipSlot(Slot);
		return;
	}
	ServerSwitchSeat(Slot);
}

void AWDPlayerController::ServerInteract_Implementation()
{
	AWDCharacter* OnFootCharacter = OwnedCharacter.Get();
	if (!OnFootCharacter || OnFootCharacter->IsDead())
	{
		return;
	}

	if (OnFootCharacter->IsDowned())
	{
		OnFootCharacter->GiveUp();
		return;
	}

	if (UWDVehicleSeatComponent* Seats = OnFootCharacter->GetVehicleSeats())
	{
		Seats->ExitSeat(OnFootCharacter);
		return;
	}

	if (GetPawn() != OnFootCharacter)
	{
		return;
	}

	// A downed teammate close by comes before any vehicle
	if (OnFootCharacter->StartReviving(OnFootCharacter->FindRevivableTeammate()))
	{
		return;
	}

	if (UWDVehicleSeatComponent* Seats = FindVehicleToEnter(OnFootCharacter))
	{
		Seats->EnterSeat(OnFootCharacter);
	}
}

void AWDPlayerController::ServerStopInteract_Implementation()
{
	if (AWDCharacter* OnFootCharacter = OwnedCharacter.Get())
	{
		OnFootCharacter->StopReviving();
	}
}

void AWDPlayerController::ServerSwitchSeat_Implementation(int32 SeatIndex)
{
	AWDCharacter* OnFootCharacter = OwnedCharacter.Get();
	if (UWDVehicleSeatComponent* Seats = OnFootCharacter ? OnFootCharacter->GetVehicleSeats() : nullptr)
	{
		Seats->SwitchSeat(OnFootCharacter, SeatIndex);
	}
}

UWDVehicleSeatComponent* AWDPlayerController::FindVehicleToEnter(const AWDCharacter* OnFootCharacter) const
{
	const FVector Origin = OnFootCharacter->GetActorLocation();

	TArray<FOverlapResult> Overlaps;
	const FCollisionQueryParams Params(SCENE_QUERY_STAT(WDFindVehicle), false, OnFootCharacter);
	GetWorld()->OverlapMultiByObjectType(Overlaps, Origin, FQuat::Identity, FCollisionObjectQueryParams(ECC_Vehicle),
		FCollisionShape::MakeSphere(VehicleEnterRange), Params);

	UWDVehicleSeatComponent* BestSeats = nullptr;
	float BestDistance = TNumericLimits<float>::Max();
	for (const FOverlapResult& Overlap : Overlaps)
	{
		const AActor* Vehicle = Overlap.GetActor();
		UWDVehicleSeatComponent* Seats = Vehicle ? Vehicle->FindComponentByClass<UWDVehicleSeatComponent>() : nullptr;
		if (!Seats || !Seats->HasFreeSeat())
		{
			continue;
		}

		FVector ClosestPoint;
		float Distance = Overlap.GetComponent()->GetClosestPointOnCollision(Origin, ClosestPoint);
		if (Distance < 0.f)
		{
			Distance = FVector::Dist(Origin, Vehicle->GetActorLocation());
		}

		if (Distance < BestDistance)
		{
			BestDistance = Distance;
			BestSeats = Seats;
		}
	}
	return BestSeats;
}

void AWDPlayerController::ClientAddKillfeedEntry_Implementation(const FWDKillfeedEntry& Entry)
{
	OnKillfeedEntry.Broadcast(Entry);
}

void AWDPlayerController::ClientReceivedDamage_Implementation(FVector_NetQuantize SourceLocation, float Damage)
{
	OnDamageTaken.Broadcast(SourceLocation, Damage);
}

void AWDPlayerController::ClientFlashed_Implementation(float Duration)
{
	const double Now = GetWorld()->GetTimeSeconds();
	if (!PlayerCameraManager || Duration <= 0.f || Now + Duration <= FlashEndTime)
	{
		return;
	}
	FlashEndTime = Now + Duration;

	// Fully white first, then the view and the sound come back together
	const float RecoverTime = Duration * WDFlash::RecoverFraction;
	PlayerCameraManager->StartCameraFade(1.f, 1.f, Duration - RecoverTime, FLinearColor::White, true, true);
	GetWorldTimerManager().SetTimer(FlashRecoverTimer, FTimerDelegate::CreateWeakLambda(this, [this, RecoverTime]()
	{
		if (PlayerCameraManager)
		{
			PlayerCameraManager->StartCameraFade(1.f, 0.f, RecoverTime, FLinearColor::White, true, false);
		}
	}), Duration - RecoverTime, false);
}

void AWDPlayerController::ClientConfirmedHit_Implementation(bool bKilled)
{
	OnHitConfirmed.Broadcast(bKilled);
}

void AWDPlayerController::ClientReceivedReward_Implementation(EWDRewardReason Reason, int32 Amount, int32 Experience)
{
	OnRewardReceived.Broadcast(Reason, Amount, Experience);
}

void AWDPlayerController::ServerPurchaseVehicle_Implementation(int32 ItemIndex)
{
	AWDGameMode* GameMode = GetWorld()->GetAuthGameMode<AWDGameMode>();
	const EWDVehiclePurchaseResult Result = GameMode
		? GameMode->PurchaseVehicle(GetPlayerState<AWDPlayerState>(), ItemIndex)
		: EWDVehiclePurchaseResult::Unavailable;
	ClientVehiclePurchaseResult(ItemIndex, Result);
}

void AWDPlayerController::ClientVehiclePurchaseResult_Implementation(int32 ItemIndex, EWDVehiclePurchaseResult Result)
{
	OnVehiclePurchaseResult.Broadcast(ItemIndex, Result);
}

void AWDPlayerController::Language(const FString& Culture)
{
	if (Culture.IsEmpty() || !WDLanguage::SetLanguage(Culture))
	{
		TArray<FString> Choices;
		for (const FString& Available : WDLanguage::GetAvailableLanguages())
		{
			Choices.Add(FString::Printf(TEXT("%s (%s)"), *Available, *WDLanguage::GetLanguageDisplayName(Available).ToString()));
		}
		ClientMessage(FString::Printf(TEXT("Language %s. Choices: %s"), *WDLanguage::GetCurrentLanguage(), *FString::Join(Choices, TEXT(", "))));
	}
}

void AWDPlayerController::ServerRequestTeamChange_Implementation(uint8 Team)
{
	AWDGameMode* GameMode = GetWorld()->GetAuthGameMode<AWDGameMode>();
	const EWDTeamChangeResult Result = GameMode ? GameMode->RequestTeamChange(this, Team) : EWDTeamChangeResult::NoSuchTeam;
	// A change is reported by the move itself
	if (Result != EWDTeamChangeResult::Changed)
	{
		ClientTeamChangeResult(Result, Team);
	}
}

void AWDPlayerController::ClientTeamChangeResult_Implementation(EWDTeamChangeResult Result, uint8 Team)
{
	OnTeamChangeResult.Broadcast(Result, Team);
	ShowNotice(DescribeTeamChange(Result, Team));
}

FText AWDPlayerController::DescribeTeamChange(EWDTeamChangeResult Result, int32 Team)
{
	const FText TeamName = AWDGameState::GetTeamName(Team);
	switch (Result)
	{
	case EWDTeamChangeResult::Changed:
		return FText::Format(NSLOCTEXT("WDTeamChange", "Changed", "You joined {0}."), TeamName);
	case EWDTeamChangeResult::Balanced:
		return FText::Format(NSLOCTEXT("WDTeamChange", "Balanced", "You were moved to {0} to even the teams."), TeamName);
	case EWDTeamChangeResult::SameTeam:
		return FText::Format(NSLOCTEXT("WDTeamChange", "SameTeam", "You are already on {0}."), TeamName);
	case EWDTeamChangeResult::Unbalanced:
		return FText::Format(NSLOCTEXT("WDTeamChange", "Unbalanced", "{0} has too many players already."), TeamName);
	case EWDTeamChangeResult::TooSoon:
		return NSLOCTEXT("WDTeamChange", "TooSoon", "You changed team too recently. Try again shortly.");
	case EWDTeamChangeResult::MatchOver:
		return NSLOCTEXT("WDTeamChange", "MatchOver", "Teams cannot be changed after the match.");
	case EWDTeamChangeResult::NoSuchTeam:
		break;
	}
	return NSLOCTEXT("WDTeamChange", "NoSuchTeam", "There is no such team.");
}

void AWDPlayerController::JoinSquad(int32 Number)
{
	// Squads are named in order on every machine, so the number the player sees picks the id
	const UWDSquadComponent* Squads = UWDSquadComponent::Get(this);
	const AWDPlayerState* WDPlayerState = GetPlayerState<AWDPlayerState>();
	const TArray<const FWDSquad*> TeamSquads = Squads && WDPlayerState ? Squads->GetTeamSquads(WDPlayerState->GetTeamIndex()) : TArray<const FWDSquad*>();
	if (!TeamSquads.IsValidIndex(Number - 1))
	{
		OnSquadResult.Broadcast(EWDSquadResult::NotFound);
		return;
	}
	ServerJoinSquad(TeamSquads[Number - 1]->Id);
}

void AWDPlayerController::ServerCreateSquad_Implementation()
{
	UWDSquadComponent* Squads = UWDSquadComponent::Get(this);
	ClientSquadResult(Squads ? Squads->CreateSquad(GetPlayerState<AWDPlayerState>()) : EWDSquadResult::NotFound);
}

void AWDPlayerController::ServerJoinSquad_Implementation(int32 SquadId)
{
	UWDSquadComponent* Squads = UWDSquadComponent::Get(this);
	ClientSquadResult(Squads ? Squads->JoinSquad(GetPlayerState<AWDPlayerState>(), SquadId) : EWDSquadResult::NotFound);
}

void AWDPlayerController::ServerLeaveSquad_Implementation()
{
	UWDSquadComponent* Squads = UWDSquadComponent::Get(this);
	ClientSquadResult(Squads ? Squads->LeaveSquad(GetPlayerState<AWDPlayerState>()) : EWDSquadResult::NotFound);
}

void AWDPlayerController::ServerKickSquadMember_Implementation(AWDPlayerState* Member)
{
	UWDSquadComponent* Squads = UWDSquadComponent::Get(this);
	ClientSquadResult(Squads ? Squads->KickMember(GetPlayerState<AWDPlayerState>(), Member) : EWDSquadResult::NotFound);
}

void AWDPlayerController::ServerPromoteSquadMember_Implementation(AWDPlayerState* Member)
{
	UWDSquadComponent* Squads = UWDSquadComponent::Get(this);
	ClientSquadResult(Squads ? Squads->PromoteMember(GetPlayerState<AWDPlayerState>(), Member) : EWDSquadResult::NotFound);
}

void AWDPlayerController::ServerSetSquadLocked_Implementation(bool bLocked)
{
	UWDSquadComponent* Squads = UWDSquadComponent::Get(this);
	ClientSquadResult(Squads ? Squads->SetSquadLocked(GetPlayerState<AWDPlayerState>(), bLocked) : EWDSquadResult::NotFound);
}

void AWDPlayerController::ClientSquadResult_Implementation(EWDSquadResult Result)
{
	OnSquadResult.Broadcast(Result);
}
