// Copyright Epic Games, Inc. All Rights Reserved.

#include "Player/WDPlayerController.h"
#include "Character/WDCharacter.h"
#include "Comms/WDChatComponent.h"
#include "WDPingComponent.h"
#include "Weapon/WDFogZone.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "Engine/LocalPlayer.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "Audio/WDAudioSettings.h"
#include "Game/WDAssetPreloadSubsystem.h"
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
#include "Player/WDFlashEffectComponent.h"
#include "Player/WDHitFeedbackComponent.h"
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
	// 폰 컨텍스트(0)보다 위
	constexpr int32 MappingPriority = 1;
}

AWDPlayerController::AWDPlayerController()
{
	// WDDamageSelf 같은 테스트 명령. 치트가 허용될 때만
	CheatClass = UWDCheatManager::StaticClass();
	PlayerCameraManagerClass = AWDPlayerCameraManager::StaticClass();

	PingComponent = CreateDefaultSubobject<UWDPingComponent>(TEXT("PingComponent"));
	ChatComponent = CreateDefaultSubobject<UWDChatComponent>(TEXT("ChatComponent"));
	FlashEffect = CreateDefaultSubobject<UWDFlashEffectComponent>(TEXT("FlashEffect"));
	HitFeedback = CreateDefaultSubobject<UWDHitFeedbackComponent>(TEXT("HitFeedback"));
}

void AWDPlayerController::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME_CONDITION(AWDPlayerController, SpectatedPlayer, COND_OwnerOnly);
}

void AWDPlayerController::GetPlayerViewPoint(FVector& OutLocation, FRotator& OutRotation) const
{
	Super::GetPlayerViewPoint(OutLocation, OutRotation);

	// 복제는 시점 위치를 기준으로 이 플레이어에게 보낼 것을 정한다. 원격 관전자의 카메라는
	// 서버가 정확히 배치하는 관전 대상 팀원 근처에 있다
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
		// 사망 시점 중에 누르면 바로 관전으로
		GetWorldTimerManager().ClearTimer(DeathViewTimer);
		SetSpectatedPlayer(FindSpectateTarget(SpectatedPlayer, Direction >= 0 ? 1 : -1));
	}
}

void AWDPlayerController::BeginSpectating()
{
	if (!IsOutOfPlay())
	{
		return;
	}
	if (DeathViewDuration > 0.f)
	{
		GetWorldTimerManager().SetTimer(DeathViewTimer, this, &ThisClass::FinishDeathView, DeathViewDuration);
	}
	else
	{
		FinishDeathView();
	}
}

void AWDPlayerController::FinishDeathView()
{
	if (IsOutOfPlay() && !SpectatedPlayer)
	{
		SetSpectatedPlayer(FindSpectateTarget(nullptr, 1));
	}
}

void AWDPlayerController::HandleSpectatedPlayerLost()
{
	// 떠나는 팀원도 이 시점에는 폰이 남아 있다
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

	// 호출 사이에 순서가 유지되도록 이름순으로 살아 있는 팀원을 모은다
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

	// 목록에서 사라진 From이면 처음부터 다시 시작한다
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

	// 엔진은 로컬 플레이어에게만 입력을 설정하므로 서버의 원격 컨트롤러는 설정을 불러오지 않는다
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
	if (Config->AbilityHelpAction)
	{
		EnhancedInput->BindAction(Config->AbilityHelpAction, ETriggerEvent::Started, this, &ThisClass::Input_ShowAbilityHelp);
		EnhancedInput->BindAction(Config->AbilityHelpAction, ETriggerEvent::Completed, this, &ThisClass::Input_HideAbilityHelp);
	}
	for (int32 Slot = 0; Slot < Config->SlotActions.Num(); ++Slot)
	{
		EnhancedInput->BindAction(Config->SlotActions[Slot], ETriggerEvent::Started, this, &ThisClass::Input_SlotKey, Slot);
	}

	// 이 플레이어가 쓸 모든 컨텍스트에 대해 플레이어가 재설정한 키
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

	// 전투 복귀
	if (!IsOutOfPlay())
	{
		GetWorldTimerManager().ClearTimer(DeathViewTimer);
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

	// 적의 짙은 안개 안에서는 남의 핑을 받지 못한다(핑 플러그인은 안개를 모르므로 게임이 걸러 준다)
	PingComponent->ReceiveFilter.BindWeakLambda(this, [this](const FWDPing&) { return !UWDFogZoneSubsystem::IsPawnFogged(GetPawn()); });

	// 리슨 서버나 스탠드얼론 플레이어는 PlayerState가 처음부터 있다
	SendProfile();

	if (IsLocalController())
	{
		// 첫 병사에 빙의할 때 입력 매핑을 고른다(WDInput::GetProjectContexts)
		const UWDInputSettings* InputSettings = GetDefault<UWDInputSettings>();
		TArray<FSoftObjectPath> Paths = { InputSettings->CharacterInput.ToSoftObjectPath(), InputSettings->PlayerInput.ToSoftObjectPath() };
		GetDefault<UWDAudioSettings>()->GetInterfaceSoundPaths(Paths);
		UWDAssetPreloadSubsystem::Preload(this, MoveTemp(Paths));
	}

#if !UE_BUILD_SHIPPING
	// 헤드리스 클라이언트 시험용(지연 보상 측정 등): -ExecCmds는 서버에 붙기 전 첫 월드에서 돌아 이 컨트롤러가 없다.
	// -WDClientExec="명령, 명령"을 서버에 붙고 -WDClientExecDelay초(기본 5, 폰 · 경기 시작 대기) 뒤 차례로 실행한다
	FString Commands;
	if (IsLocalController() && GetNetMode() == NM_Client && FParse::Value(FCommandLine::Get(), TEXT("WDClientExec="), Commands, false))
	{
		float Delay = 5.f;
		FParse::Value(FCommandLine::Get(), TEXT("WDClientExecDelay="), Delay);
		FTimerHandle Timer;
		GetWorldTimerManager().SetTimer(Timer, FTimerDelegate::CreateWeakLambda(this, [this, Commands]()
		{
			TArray<FString> Lines;
			Commands.ParseIntoArray(Lines, TEXT(","));
			for (const FString& Line : Lines)
			{
				ConsoleCommand(Line.TrimStartAndEnd());
			}
		}), FMath::Max(Delay, KINDA_SMALL_NUMBER), false);
	}
#endif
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
	else
	{
		ClientBuySucceeded();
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
	// 폭탄은 손에 든 상태에서 설치한다
	const AWDWeapon* Held = Soldier->GetEquipment()->GetCurrentWeapon();
	const bool bStarted = bPlant ? Held && Held->Slot == EWDWeaponSlot::Bomb && Bomb->StartPlant(*Soldier) : Bomb->StartDefuse(*Soldier);
	if (bStarted)
	{
		// 설치와 해체는 두 손을 쓴다
		Soldier->StopFiring();
	}
}

void AWDPlayerController::ServerPracticeCommand_Implementation(EWDPracticeCommand Command)
{
	if (AWDGameMode* GameMode = GetWorld()->GetAuthGameMode<AWDGameMode>())
	{
		GameMode->HandlePracticeCommand(*this, Command);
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
	else
	{
		ClientBuySucceeded();
	}
}

void AWDPlayerController::ServerBuyAbilityCharge_Implementation(uint8 Slot)
{
	AWDGameMode* GameMode = GetWorld()->GetAuthGameMode<AWDGameMode>();
	AWDCharacter* Soldier = Cast<AWDCharacter>(GetPawn());
	if (Slot >= static_cast<uint8>(EWDWeaponSlot::MAX))
	{
		return;
	}
	const EWDBuyResult Result = GameMode && Soldier ? GameMode->BuyAbilityCharge(*Soldier, static_cast<EWDWeaponSlot>(Slot)) : EWDBuyResult::NotAlive;
	if (Result != EWDBuyResult::Bought)
	{
		ClientBuyFailed(Result);
	}
	else
	{
		ClientBuySucceeded();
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
	else
	{
		ClientBuySucceeded();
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
	else
	{
		ClientBuySucceeded();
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
	UWDAudioSettings::PlayInterfaceSound(this, GetDefault<UWDAudioSettings>()->BuyFailSound);
}

void AWDPlayerController::ClientBuySucceeded_Implementation()
{
	UWDAudioSettings::PlayInterfaceSound(this, GetDefault<UWDAudioSettings>()->BuySound);
}

void AWDPlayerController::ServerSetProfile_Implementation(const FString& Name, int32 Experience)
{
	AWDPlayerState* WDPlayerState = GetPlayerState<AWDPlayerState>();
	if (!WDPlayerState)
	{
		return;
	}
	// 플레이어 컴퓨터에 저장되므로 받은 값을 그대로 쓴다. 범위만 제한한다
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
	// 로컬 플레이어와 입력 서브시스템은 이동 중에도 이 컨트롤러보다 오래 산다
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
	// 다른 설정과 함께 기억되어 오버레이가 마지막 상태로 남는다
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
	// 소유 클라이언트에서는 OwnedCharacter와 달리 빙의한 폰을 알 수 있다
	AWDCharacter* OnFootCharacter = Cast<AWDCharacter>(GetPawn());
	if (!OnFootCharacter)
	{
		return;
	}
	// 손에 든 능력이나 폭탄의 키를 다시 누르면 집어넣는다
	UWDEquipmentComponent* Equipment = OnFootCharacter->GetEquipment();
	// 즉시 사용 능력은 꺼내지 않고 바로 쓴다
	if (const AWDDeviceWeapon* Device = Cast<AWDDeviceWeapon>(Equipment->GetWeapon(static_cast<EWDWeaponSlot>(Slot))); Device && Device->bUseAtOnce)
	{
		OnFootCharacter->UseDeviceAtOnce(*Device);
		return;
	}
	// 지도 지정 능력도 꺼내지 않는다. 지도에서 고른 지점을 서버로 보낸다(ServerUseMapTarget)
	if (const AWDDeviceWeapon* Device = Cast<AWDDeviceWeapon>(Equipment->GetWeapon(static_cast<EWDWeaponSlot>(Slot))); Device && Device->UsesMapTarget())
	{
		if (Device->GetAmmo() > 0 && OnFootCharacter->CanUseWeapons())
		{
			OnMapTargetRequested.Broadcast(static_cast<uint8>(Slot));
		}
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

void AWDPlayerController::ServerUseMapTarget_Implementation(uint8 Slot, FVector2D Target)
{
	AWDCharacter* OnFootCharacter = Cast<AWDCharacter>(GetPawn());
	AWDDeviceWeapon* Device = OnFootCharacter ? Cast<AWDDeviceWeapon>(OnFootCharacter->GetEquipment()->GetWeapon(static_cast<EWDWeaponSlot>(Slot))) : nullptr;
	if (Device && Device->UsesMapTarget())
	{
		Device->UseAtMapTarget(*OnFootCharacter, Target);
	}
}

void AWDPlayerController::ClientAddKillfeedEntry_Implementation(const FWDKillfeedEntry& Entry)
{
	OnKillfeedEntry.Broadcast(Entry);
}

void AWDPlayerController::ClientReceivedDamage_Implementation(FVector_NetQuantize SourceLocation, float Damage)
{
	OnDamageTaken.Broadcast(SourceLocation, Damage);
}

void AWDPlayerController::ClientFlashed_Implementation(float Duration, float Strength, FVector_NetQuantize Origin)
{
	FlashEffect->Flash(Duration, Strength, Origin);
}

void AWDPlayerController::ClientConfirmedHit_Implementation(bool bKilled, bool bHeadshot)
{
	OnHitConfirmed.Broadcast(bKilled, bHeadshot);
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
	// 변경은 이동 자체가 알린다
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

