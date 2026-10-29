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
#include "Game/WDBomb.h"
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
#include "TimerManager.h"
#include "UI/WDLanguage.h"
#include "MultiFPS.h"
#include "Weapon/WDDeviceWeapon.h"
#include "Weapon/WDEquipmentComponent.h"
#include "Weapon/WDWeapon.h"
#include "Weapon/WDWeaponPickup.h"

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

bool AWDPlayerController::IsOutOfPlay() const
{
	const AWDCharacter* PossessedCharacter = Cast<AWDCharacter>(GetPawn());
	return !GetPawn() || (PossessedCharacter && PossessedCharacter->IsDead());
}

void AWDPlayerController::ServerCycleSpectate_Implementation(int32 Direction)
{
	if (IsOutOfPlay())
	{
		SetSpectatedPlayer(FindSpectateTarget(SpectatedPlayer, Direction >= 0 ? 1 : -1));
	}
}

void AWDPlayerController::BeginSpectating()
{
	if (IsOutOfPlay())
	{
		SetSpectatedPlayer(FindSpectateTarget(nullptr, 1));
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

	// Living teammates by name, so the order holds from one call to the next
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
	Candidates.Sort([](const AWDPlayerState& A, const AWDPlayerState& B)
	{
		return A.GetPlayerName() < B.GetPlayerName();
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
		OnRep_SpectatedPlayer();
	}
}

void AWDPlayerController::OnRep_SpectatedPlayer()
{
	OnSpectateChanged.Broadcast();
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

	EnhancedInput->BindAction(Config->ScoreboardAction, ETriggerEvent::Started, this, &ThisClass::Input_ShowScoreboard);
	EnhancedInput->BindAction(Config->ScoreboardAction, ETriggerEvent::Completed, this, &ThisClass::Input_HideScoreboard);
	EnhancedInput->BindAction(Config->ShopAction, ETriggerEvent::Started, this, &ThisClass::Input_ToggleShop);
	EnhancedInput->BindAction(Config->InteractAction, ETriggerEvent::Started, this, &ThisClass::Input_StartUse);
	EnhancedInput->BindAction(Config->InteractAction, ETriggerEvent::Completed, this, &ThisClass::Input_StopUse);
	EnhancedInput->BindAction(Config->DropAction, ETriggerEvent::Started, this, &ThisClass::Input_Drop);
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
	if (!IsOutOfPlay())
	{
		SetSpectatedPlayer(nullptr);
	}
}

void AWDPlayerController::OnRep_PlayerState()
{
	Super::OnRep_PlayerState();

	if (AWDGameState* WDGameState = GetWorld()->GetGameState<AWDGameState>())
	{
		WDGameState->NotifyLocalTeamChanged();
	}
	SendProfile();
}

void AWDPlayerController::BeginPlay()
{
	Super::BeginPlay();

	// A listen server's or standalone player's PlayerState is there from the start
	SendProfile();
}

void AWDPlayerController::SendProfile()
{
	if (bSentProfile || !IsLocalController() || !PlayerState)
	{
		return;
	}
	bSentProfile = true;

	if (const UWDProfileSubsystem* Profiles = UWDProfileSubsystem::Get(this))
	{
		ServerSetProfile(Profiles->GetProfile().DisplayName, Profiles->GetProfile().Experience);
	}
}

void AWDPlayerController::ServerBuyWeapon_Implementation(TSubclassOf<AWDWeapon> WeaponClass)
{
	AWDGameMode* GameMode = GetWorld()->GetAuthGameMode<AWDGameMode>();
	AWDCharacter* Soldier = Cast<AWDCharacter>(GetPawn());
	const EWDBuyResult Result = GameMode && Soldier ? GameMode->BuyWeapon(*Soldier, WeaponClass) : EWDBuyResult::NotAlive;
	if (Result != EWDBuyResult::Bought)
	{
		ClientBuyFailed(Result);
	}
}

void AWDPlayerController::ServerStartBombAction_Implementation(bool bPlant)
{
	const AWDGameState* WDGameState = GetWorld()->GetGameState<AWDGameState>();
	AWDBomb* Bomb = WDGameState ? WDGameState->GetBomb() : nullptr;
	AWDCharacter* Soldier = Cast<AWDCharacter>(GetPawn());
	if (!Soldier || !Bomb)
	{
		return;
	}
	// The bomb is planted from the hands
	const AWDWeapon* Held = Soldier->GetEquipment()->GetCurrentWeapon();
	const bool bStarted = bPlant ? Held && Held->Slot == EWDWeaponSlot::Bomb && Bomb->StartPlant(*Soldier) : Bomb->StartDefuse(*Soldier);
	if (bStarted)
	{
		// Planting and defusing take both hands
		Soldier->StopFiring();
	}
}

void AWDPlayerController::ServerDropHeld_Implementation()
{
	AWDCharacter* Soldier = Cast<AWDCharacter>(GetPawn());
	const AWDWeapon* Held = Soldier && !Soldier->IsDead() ? Soldier->GetEquipment()->GetCurrentWeapon() : nullptr;
	if (!Held)
	{
		return;
	}
	if (Held->Slot == EWDWeaponSlot::Bomb)
	{
		const AWDGameState* WDGameState = GetWorld()->GetGameState<AWDGameState>();
		if (AWDBomb* Bomb = WDGameState ? WDGameState->GetBomb() : nullptr)
		{
			Bomb->DropFrom(*Soldier);
		}
		return;
	}
	Soldier->StopFiring();
	AWDWeaponPickup::Drop(*Soldier, Held->Slot, true);
}

void AWDPlayerController::ServerStopBombAction_Implementation()
{
	const AWDGameState* WDGameState = GetWorld()->GetGameState<AWDGameState>();
	AWDBomb* Bomb = WDGameState ? WDGameState->GetBomb() : nullptr;
	if (const AWDCharacter* Soldier = Cast<AWDCharacter>(GetPawn()); Soldier && Bomb)
	{
		Bomb->StopAction(*Soldier);
	}
}

void AWDPlayerController::ServerSellWeapon_Implementation(uint8 Slot)
{
	AWDGameMode* GameMode = GetWorld()->GetAuthGameMode<AWDGameMode>();
	AWDCharacter* Soldier = Cast<AWDCharacter>(GetPawn());
	if (Slot >= static_cast<uint8>(EWDWeaponSlot::MAX))
	{
		return;
	}
	const EWDBuyResult Result = GameMode && Soldier ? GameMode->SellWeapon(*Soldier, static_cast<EWDWeaponSlot>(Slot)) : EWDBuyResult::NotAlive;
	if (Result != EWDBuyResult::Sold)
	{
		ClientBuyFailed(Result);
	}
}

void AWDPlayerController::ServerChooseAgent_Implementation(const UWDAgentDefinition* Agent)
{
	AWDGameMode* GameMode = GetWorld()->GetAuthGameMode<AWDGameMode>();
	AWDPlayerState* WDPlayerState = GetPlayerState<AWDPlayerState>();
	if (GameMode && WDPlayerState)
	{
		GameMode->ChooseAgent(*WDPlayerState, Agent);
	}
}

void AWDPlayerController::ServerBuyArmor_Implementation(uint8 Index)
{
	AWDGameMode* GameMode = GetWorld()->GetAuthGameMode<AWDGameMode>();
	AWDCharacter* Soldier = Cast<AWDCharacter>(GetPawn());
	const EWDBuyResult Result = GameMode && Soldier ? GameMode->BuyArmor(*Soldier, Index) : EWDBuyResult::NotAlive;
	if (Result != EWDBuyResult::Bought)
	{
		ClientBuyFailed(Result);
	}
}

void AWDPlayerController::ServerSellArmor_Implementation()
{
	AWDGameMode* GameMode = GetWorld()->GetAuthGameMode<AWDGameMode>();
	AWDCharacter* Soldier = Cast<AWDCharacter>(GetPawn());
	const EWDBuyResult Result = GameMode && Soldier ? GameMode->SellArmor(*Soldier) : EWDBuyResult::NotAlive;
	if (Result != EWDBuyResult::Sold)
	{
		ClientBuyFailed(Result);
	}
}

void AWDPlayerController::ClientBuyFailed_Implementation(EWDBuyResult Result)
{
	FText Message;
	switch (Result)
	{
	case EWDBuyResult::NotBuyPhase: Message = NSLOCTEXT("WDPlayerController", "BuyClosed", "Buying is only open in the buy phase"); break;
	case EWDBuyResult::NotAlive: Message = NSLOCTEXT("WDPlayerController", "BuyDead", "You can only buy while alive"); break;
	case EWDBuyResult::NotForSale: Message = NSLOCTEXT("WDPlayerController", "BuyNotForSale", "Not for sale"); break;
	case EWDBuyResult::AlreadyOwned: Message = NSLOCTEXT("WDPlayerController", "BuyOwned", "You already have it"); break;
	case EWDBuyResult::NotEnoughMoney: Message = NSLOCTEXT("WDPlayerController", "BuyNoMoney", "Not enough money"); break;
	case EWDBuyResult::NothingToSell: Message = NSLOCTEXT("WDPlayerController", "BuyNothingToSell", "Only what you bought this buy phase can be sold back"); break;
	default: return;
	}
	ShowNotice(Message);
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
	ShowNotice(FText::Format(NSLOCTEXT("WDPlayerController", "LevelUp", "LEVEL {0}"), FText::AsNumber(NewLevel)));
}

UWDPlayerInputConfig* AWDPlayerController::LoadInputConfig()
{
	if (!LoadedInputConfig)
	{
		LoadedInputConfig = WDInput::LoadConfig(InputConfig, GetDefault<UWDInputSettings>()->PlayerInput, *this);
	}
	return LoadedInputConfig;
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

void AWDPlayerController::Input_StartUse()
{
	ServerStartBombAction(false);
}

void AWDPlayerController::Input_Drop()
{
	ServerDropHeld();
}

void AWDPlayerController::Input_StopUse()
{
	ServerStopBombAction();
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

void AWDPlayerController::Input_SlotKey(int32 Slot)
{
	// The possessed pawn is known on the owning client, unlike OwnedCharacter
	AWDCharacter* OnFootCharacter = Cast<AWDCharacter>(GetPawn());
	if (!OnFootCharacter)
	{
		return;
	}
	// The key of the ability or bomb in hand puts it away again
	UWDEquipmentComponent* Equipment = OnFootCharacter->GetEquipment();
	// One used at once is used, not taken out
	if (const AWDDeviceWeapon* Device = Cast<AWDDeviceWeapon>(Equipment->GetWeapon(static_cast<EWDWeaponSlot>(Slot))); Device && Device->bUseAtOnce)
	{
		OnFootCharacter->UseDeviceAtOnce(*Device);
		return;
	}
	const AWDWeapon* Held = Equipment->GetCurrentWeapon();
	if (Held && static_cast<int32>(Held->Slot) == Slot && !WDWeaponSlots::IsArmament(Held->Slot))
	{
		Equipment->EquipPreviousWeapon();
		return;
	}
	Equipment->EquipSlot(Slot);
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

void AWDPlayerController::ServerVoteSurrender_Implementation()
{
	if (AWDGameMode* GameMode = GetWorld()->GetAuthGameMode<AWDGameMode>())
	{
		GameMode->VoteSurrender(this);
	}
}

void AWDPlayerController::ClientSurrenderVote_Implementation(uint8 Votes, uint8 Needed)
{
	ShowNotice(Needed == 0 ? NSLOCTEXT("WDSurrender", "Failed", "The surrender vote ran out.")
		: FText::Format(NSLOCTEXT("WDSurrender", "Votes", "Surrender vote: {0} of {1}. Vote from the menu to agree."), FText::AsNumber(Votes), FText::AsNumber(Needed)));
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
	case EWDTeamChangeResult::TeamFull:
		return FText::Format(NSLOCTEXT("WDTeamChange", "TeamFull", "{0} is full."), TeamName);
	case EWDTeamChangeResult::TooSoon:
		return NSLOCTEXT("WDTeamChange", "TooSoon", "You changed team too recently. Try again shortly.");
	case EWDTeamChangeResult::MatchOver:
		return NSLOCTEXT("WDTeamChange", "MatchOver", "Teams cannot be changed after the match.");
	case EWDTeamChangeResult::Locked:
		return NSLOCTEXT("WDTeamChange", "Locked", "Teams were picked in the lobby and stay for the whole match.");
	case EWDTeamChangeResult::NoSuchTeam:
		break;
	}
	return NSLOCTEXT("WDTeamChange", "NoSuchTeam", "There is no such team.");
}

