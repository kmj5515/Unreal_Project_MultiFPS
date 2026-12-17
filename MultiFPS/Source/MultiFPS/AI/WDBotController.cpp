// Copyright Epic Games, Inc. All Rights Reserved.

#include "AI/WDBotController.h"
#include "AI/WDBotSkill.h"
#include "AI/WDBotSquad.h"
#include "Character/WDAgentDefinition.h"
#include "Character/WDCharacter.h"
#include "WDPingSubsystem.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerStart.h"
#include "Game/WDBomb.h"
#include "Game/WDBombSite.h"
#include "Game/WDGameMode.h"
#include "Game/WDGameState.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/ProjectileMovementComponent.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "Navigation/PathFollowingComponent.h"
#include "NavigationSystem.h"
#include "ProfilingDebugging/CsvProfiler.h"
#include "Perception/AIPerceptionComponent.h"
#include "Perception/AISense_Damage.h"
#include "Perception/AISense_Hearing.h"
#include "Perception/AISense_Sight.h"
#include "Perception/AISenseConfig_Damage.h"
#include "Perception/AISenseConfig_Hearing.h"
#include "Perception/AISenseConfig_Sight.h"
#include "Player/WDPlayerState.h"
#include "TimerManager.h"
#include "AbilitySystem/WDAttributeSet.h"
#include "Weapon/WDAgentDevices.h"
#include "Weapon/WDEquipmentComponent.h"
#include "Weapon/WDExplosiveProjectile.h"
#include "Weapon/WDFlashProjectile.h"
#include "Weapon/WDSmokeProjectile.h"
#include "Weapon/WDSmokeSubsystem.h"
#include "Weapon/WDFogZone.h"
#include "Weapon/WDProjectileWeapon.h"
#include "Weapon/WDWeapon.h"
#include "Weapon/WDWeaponCatalog.h"
#include "MultiFPS.h"

CSV_DEFINE_CATEGORY(WDBots, true);

namespace WDBot
{
	// 시야를 잃는 거리는 얻는 거리보다 이만큼 더 멀다
	constexpr float LoseSightMargin = 1.1f;
	// 소음마다 도달 거리가 정해져 있고, 이 값은 상한일 뿐이다
	constexpr float MaxHearingRange = 50000.f;
}

AWDBotController::AWDBotController(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	bWantsPlayerState = true;

	UAIPerceptionComponent* Perception = CreateDefaultSubobject<UAIPerceptionComponent>(TEXT("Perception"));
	SightConfig = CreateDefaultSubobject<UAISenseConfig_Sight>(TEXT("SightConfig"));
	SightConfig->SightRadius = SightRadius;
	SightConfig->LoseSightRadius = SightRadius * WDBot::LoseSightMargin;
	SightConfig->PeripheralVisionAngleDegrees = 75.f;
	// 시야는 게임 모드가 팀을 정하기 전, 등록 시점에 폰의 팀을 캐시한다. 그래서 팀은 IsEnemy에서 확인한다
	SightConfig->DetectionByAffiliation.bDetectEnemies = true;
	SightConfig->DetectionByAffiliation.bDetectNeutrals = true;
	SightConfig->DetectionByAffiliation.bDetectFriendlies = true;
	Perception->ConfigureSense(*SightConfig);

	// 총성과 폭발. 시야와 같이 팀은 HandleTargetPerceptionUpdated에서 확인한다
	HearingConfig = CreateDefaultSubobject<UAISenseConfig_Hearing>(TEXT("HearingConfig"));
	HearingConfig->HearingRange = WDBot::MaxHearingRange;
	HearingConfig->DetectionByAffiliation.bDetectEnemies = true;
	HearingConfig->DetectionByAffiliation.bDetectNeutrals = true;
	HearingConfig->DetectionByAffiliation.bDetectFriendlies = true;
	Perception->ConfigureSense(*HearingConfig);

	DamageConfig = CreateDefaultSubobject<UAISenseConfig_Damage>(TEXT("DamageConfig"));
	Perception->ConfigureSense(*DamageConfig);

	Perception->SetDominantSense(SightConfig->GetSenseImplementation());
	SetPerceptionComponent(*Perception);
}

FGenericTeamId AWDBotController::GetGenericTeamId() const
{
	const AWDPlayerState* WDPlayerState = GetPlayerState<AWDPlayerState>();
	return WDPlayerState ? WDPlayerState->GetGenericTeamId() : Super::GetGenericTeamId();
}

void AWDBotController::OnMoveCompleted(FAIRequestID RequestID, const FPathFollowingResult& Result)
{
	Super::OnMoveCompleted(RequestID, Result);

	bMoving = false;
	// 먼 목표의 중간 지점에 닿았으면 쉬지 않고 이어 간다
	NextWanderTime = GetWorld()->GetTimeSeconds() + (bMovingInSteps ? 0.0 : FMath::FRandRange(WanderPause.X, WanderPause.Y));
	bMovingInSteps = false;
}

void AWDBotController::BeginPlay()
{
	Super::BeginPlay();

	// 생성자는 config 값을 불러오기 전에 실행된다
	SightConfig->SightRadius = SightRadius;
	SightConfig->LoseSightRadius = SightRadius * WDBot::LoseSightMargin;
	GetPerceptionComponent()->ConfigureSense(*SightConfig);
	GetPerceptionComponent()->OnTargetPerceptionUpdated.AddDynamic(this, &AWDBotController::HandleTargetPerceptionUpdated);

	if (AWDGameState* GameState = GetWDGameState())
	{
		PhaseChangedHandle = GameState->OnPhaseChanged.AddUObject(this, &AWDBotController::HandlePhaseChanged);
	}
	UpdateThinking();
}

void AWDBotController::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (AWDGameState* GameState = GetWDGameState())
	{
		GameState->OnPhaseChanged.Remove(PhaseChangedHandle);
	}
	SetOwnedCharacter(nullptr);
	GetWorldTimerManager().ClearTimer(ThinkTimer);

	Super::EndPlay(EndPlayReason);
}

void AWDBotController::OnPossess(APawn* InPawn)
{
	Super::OnPossess(InPawn);

	if (InPawn)
	{
		UNavigationSystemV1::RegisterNavigationInvoker(*InPawn, NavigationRadius, NavigationRemovalRadius);
	}
	if (AWDCharacter* NewCharacter = Cast<AWDCharacter>(InPawn))
	{
		SetOwnedCharacter(NewCharacter);
		// 봇끼리 서로 비켜 간다. 없으면 같은 문으로 가는 봇들이 벽 모서리에서 서로 밀며 라운드 내내 엉켰다
		if (UCharacterMovementComponent* Movement = NewCharacter->GetCharacterMovement())
		{
			Movement->SetAvoidanceEnabled(true);
		}
	}
	UpdateThinking();
}

void AWDBotController::OnUnPossess()
{
	StopActing();
	if (APawn* LeftPawn = GetPawn())
	{
		UNavigationSystemV1::UnregisterNavigationInvoker(*LeftPawn);
	}

	Super::OnUnPossess();

	UpdateThinking();
}

void AWDBotController::SetOwnedCharacter(AWDCharacter* NewCharacter)
{
	if (OwnedCharacter.Get() == NewCharacter)
	{
		return;
	}
	if (AWDCharacter* OldCharacter = OwnedCharacter.Get())
	{
		OldCharacter->OnDied.Remove(DiedHandle);
	}
	OwnedCharacter = NewCharacter;
	if (NewCharacter)
	{
		DiedHandle = NewCharacter->OnDied.AddUObject(this, &AWDBotController::HandleCharacterDied);
	}
}

AWDGameState* AWDBotController::GetWDGameState() const
{
	const UWorld* World = GetWorld();
	return World ? World->GetGameState<AWDGameState>() : nullptr;
}

void AWDBotController::UpdateThinking()
{
	const AWDCharacter* BotCharacter = GetBotCharacter();
	const AWDGameState* GameState = GetWDGameState();
	const bool bShouldThink = GetPawn() && BotCharacter && !BotCharacter->IsDead() && GameState && GameState->IsMatchInProgress();

	FTimerManager& TimerManager = GetWorldTimerManager();
	if (bShouldThink)
	{
		// 처음 지연을 무작위로 주어 봇들의 판단이 간격 안에 퍼지게 한다
		if (!TimerManager.IsTimerActive(ThinkTimer))
		{
			CurrentThinkInterval = ThinkInterval;
			TimerManager.SetTimer(ThinkTimer, this, &AWDBotController::Think, ThinkInterval, true, FMath::FRandRange(0.01f, ThinkInterval));
		}
	}
	else if (TimerManager.IsTimerActive(ThinkTimer))
	{
		TimerManager.ClearTimer(ThinkTimer);
		CurrentThinkInterval = 0.f;
		StopActing();
	}
}

void AWDBotController::SetThinkInterval(float Interval)
{
	if (Interval == CurrentThinkInterval || !GetWorldTimerManager().IsTimerActive(ThinkTimer))
	{
		return;
	}
	CurrentThinkInterval = Interval;
	GetWorldTimerManager().SetTimer(ThinkTimer, this, &AWDBotController::Think, Interval, true);
}

void AWDBotController::Think()
{
	// 봇 비용 측정: csvprofile의 WDBots 열 · Insights
	CSV_SCOPED_TIMING_STAT(WDBots, Think);
	TRACE_CPUPROFILER_EVENT_SCOPE(AWDBotController::Think);
	AWDCharacter* BotCharacter = GetBotCharacter();
	if (!BotCharacter || BotCharacter->IsDead())
	{
		StopActing();
		return;
	}
	if (PracticeDrill != EWDPracticeDrill::None)
	{
		ThinkDrill();
		return;
	}

	UpdateTarget();
	SetThinkInterval(Target.IsValid() ? CombatThinkInterval : ThinkInterval);
	if (!UpdateAbilities())
	{
		UpdateWeapon();
	}
	UpdateMovement();
	CheckStuck();
}

void AWDBotController::SetPracticeDrill(EWDPracticeDrill Drill, const FTransform& Anchor)
{
	PracticeDrill = Drill;
	PracticeAnchor = Anchor;
}

void AWDBotController::ThinkDrill()
{
	SetTriggerHeld(false);
	// 세운 사람 쪽을 계속 본다. 맞아서 돌아봐도 다음 판단에 돌아온다
	const FVector Anchor = PracticeAnchor.GetLocation();
	const FQuat Facing = PracticeAnchor.GetRotation();
	SetFocalPoint(Anchor + Facing.GetForwardVector() * 10000.f, EAIFocusPriority::Gameplay);
	if (PracticeDrill != EWDPracticeDrill::Strafe || bMoving)
	{
		return;
	}
	// 도착했거나(OnMoveCompleted) 갈 수 없었으면 반대쪽으로
	bDrillRight = !bDrillRight;
	const FVector Goal = Anchor + Facing.GetRightVector() * (bDrillRight ? DrillStrafeDistance : -DrillStrafeDistance);
	bMoving = MoveToLocation(Goal, 20.f, false, true, true, true) == EPathFollowingRequestResult::RequestSuccessful;
}

void AWDBotController::StopActing()
{
	SetTriggerHeld(false);
	ClearFocus(EAIFocusPriority::Gameplay);
	StopMovement();
	Target = nullptr;
	bMoving = false;
	AlertTime = -UE_BIG_NUMBER;
	InvestigateGoal.Reset();
	ExactSettledSpot.Reset();
	PendingAbility.Reset();
	PendingAbilitySpot.Reset();
	PendingAimTarget.Reset();
	ThrowAimPoint.Reset();
	LookAwayEndTime = -1.0;
	ReturnToArmsTime = -1.0;
	bStrafing = false;
	RetreatEndTime = -1.0;
	HoldAngleEndTime = -1.0;
	SetCrouching(false);
	SetSlowWalking(false);
}

bool AWDBotController::HasAlert() const
{
	return GetWorld()->GetTimeSeconds() - AlertTime <= AlertMemory;
}

void AWDBotController::Alert(const FVector& Location, bool bFromDamage, bool bShared)
{
	// 피격이 직후에 들린 소음보다, 직접 겪은 것이 직후에 들은 팀원의 말보다 우선한다
	const double Now = GetWorld()->GetTimeSeconds();
	if ((!bFromDamage && bAlertFromDamage && Now - AlertTime <= UnderFireTime)
		|| (bShared && !bAlertShared && Now - AlertTime <= UnderFireTime))
	{
		return;
	}
	AlertLocation = Location;
	AlertTime = Now;
	bAlertFromDamage = bFromDamage;
	bAlertShared = bShared;

	// 직접 듣거나 맞은 것만. 연막 안인지는 쏠 때(IsSuppressing) 본다. 정확한 자리를 아는 셈이라 흩어서 쏜다
	SuppressEndTime = -1.0;
	if (!bShared && FMath::FRand() < SmokeSuppressChance)
	{
		FVector Scatter = FMath::VRand() * FMath::FRandRange(0.f, SmokeSuppressSpread);
		Scatter.Z = FMath::Abs(Scatter.Z) * 0.3f;
		SuppressPoint = Location + FVector(0.f, 0.f, AimHeight) + Scatter;
		SuppressStartTime = Now + ReactionTime * FMath::FRandRange(1.f - ReactionJitter, 1.f + ReactionJitter);
		SuppressEndTime = SuppressStartTime + SmokeSuppressTime;
	}

	const AWDPlayerState* WDPlayerState = GetPlayerState<AWDPlayerState>();
	UE_LOGF(LogMultiFPS, Verbose, "%ls %ls something %.0f m away", WDPlayerState ? *WDPlayerState->GetPlayerName() : *GetName(),
		bFromDamage ? TEXT("was hurt by") : bShared ? TEXT("was told about") : TEXT("heard"), FVector::Dist(GetBotCharacter()->GetActorLocation(), Location) / 100.f);
}

void AWDBotController::ReceiveCallout(const FVector& Location)
{
	if (!Target.IsValid() && GetBotCharacter())
	{
		Alert(Location, false, true);
	}
}

bool AWDBotController::IsEnemy(const AWDCharacter* Other) const
{
	const AWDPlayerState* WDPlayerState = GetPlayerState<AWDPlayerState>();
	const AWDPlayerState* OtherState = Other ? Other->GetWDPlayerState() : nullptr;
	return WDPlayerState && OtherState && WDPlayerState->GetTeamIndex() != INDEX_NONE && OtherState->GetTeamIndex() != INDEX_NONE
		&& WDPlayerState->GetTeamIndex() != OtherState->GetTeamIndex();
}

AWDCharacter* AWDBotController::GetSoldierBehind(AActor* Actor)
{
	if (AWDCharacter* Soldier = Cast<AWDCharacter>(Actor))
	{
		return Soldier;
	}
	// 수류탄을 던진 사람
	return Actor ? Cast<AWDCharacter>(Actor->GetInstigator()) : nullptr;
}

void AWDBotController::HandleTargetPerceptionUpdated(AActor* Actor, FAIStimulus Stimulus)
{
	if (Stimulus.Type == UAISense::GetSenseID<UAISense_Sight>())
	{
		AWDCharacter* Seen = Cast<AWDCharacter>(Actor);
		if (!Seen || Seen == GetBotCharacter())
		{
			return;
		}
		if (Stimulus.WasSuccessfullySensed())
		{
			SeenCharacters.AddUnique(Seen);
			UWDBotSquad* Squad = IsEnemy(Seen) ? GetSquad() : nullptr;
			if (Squad)
			{
				Squad->ReportEnemy(*this, *Seen, Seen->GetActorLocation(), true);
			}
		}
		else
		{
			SeenCharacters.Remove(Seen);
		}
		return;
	}

	// 피격, 총성, 폭발, 발소리. 자신과 팀의 것은 무시한다. 구분할 수 없는 출처는
	// 확인해 볼 만하다
	const bool bDamage = Stimulus.Type == UAISense::GetSenseID<UAISense_Damage>();
	if (!Stimulus.WasSuccessfullySensed() || !(bDamage || Stimulus.Type == UAISense::GetSenseID<UAISense_Hearing>()))
	{
		return;
	}
	const AWDCharacter* Source = GetSoldierBehind(Actor);
	if (Source && (Source == GetBotCharacter() || !IsEnemy(Source)))
	{
		return;
	}
	// 적의 짙은 안개 안에서는 소리를 듣지 못한다. 맞은 것은 안다
	if (!bDamage && UWDFogZoneSubsystem::IsPawnFogged(GetBotCharacter()))
	{
		return;
	}
	// 시야 안의 적은 이미 목표 후보다
	if (!(Source && SeenCharacters.ContainsByPredicate([Source](const TWeakObjectPtr<AWDCharacter>& Seen) { return Seen.Get() == Source; })))
	{
		Alert(Stimulus.StimulusLocation, bDamage);
	}
	// 누가 낸 소리인지 알면 분대가 그 적이 어디 있는지 센다
	UWDBotSquad* Squad = Source ? GetSquad() : nullptr;
	if (Squad)
	{
		Squad->ReportEnemy(*this, *Source, Stimulus.StimulusLocation, false);
	}
}

void AWDBotController::HandleCharacterDied(AWDCharacter* DeadCharacter)
{
	if (UWDBotSquad* Squad = GetSquad())
	{
		Squad->HandleMemberDied();
	}
	UpdateThinking();
}

void AWDBotController::HandlePhaseChanged(AWDGameState* GameState)
{
	// 새 라운드나 페이즈. 새 위치와, 폭탄용 새 지점을 고른다
	NextWanderTime = 0.0;
	if (GameState && GameState->GetRound().Phase == EWDRoundPhase::Buy)
	{
		ObjectiveSite.Reset();
	}
	UpdateThinking();
}

void AWDBotController::ApplySkill(const FWDBotSkillLevel& Level)
{
	ReactionTime = Level.ReactionTime;
	MaxTurnRate = Level.MaxTurnRate;
	AimErrorAngle = Level.AimErrorAngle;
	SettledAimErrorAngle = Level.SettledAimErrorAngle;
	HeadAimChance = Level.HeadAimChance;
	AbilityPause = Level.AbilityPause;
}

void AWDBotController::BuyLoadout(const FWDBuyBudget& Budget)
{
	AWDCharacter* Soldier = Cast<AWDCharacter>(GetPawn());
	AWDGameMode* GameMode = GetWorld()->GetAuthGameMode<AWDGameMode>();
	const AWDGameState* WDGameState = GetWorld()->GetGameState<AWDGameState>();
	const AWDPlayerState* WDPlayerState = GetPlayerState<AWDPlayerState>();
	const UWDWeaponCatalog* Catalog = WDGameState ? WDGameState->GetWeaponCatalog() : nullptr;
	if (!Soldier || !GameMode || !WDPlayerState || !Catalog)
	{
		return;
	}
	auto CanSpend = [&](int32 Price) { return WDPlayerState->GetMoney() - Price >= Budget.KeepMoney; };

	if (!Soldier->GetEquipment()->GetWeapon(EWDWeaponSlot::Primary))
	{
		// 기본 소총을 살 수 있으면 그것, 아니면 상한 아래 가장 비싼 주무기
		const FWDWeaponShopItem* Preferred = Budget.PreferredPrimary ? Catalog->FindItem(Budget.PreferredPrimary) : nullptr;
		const FWDWeaponShopItem* Chosen = Preferred && CanSpend(Preferred->Price) ? Preferred : nullptr;
		for (const FWDWeaponShopItem& Item : Catalog->Items)
		{
			const AWDWeapon* Weapon = Item.WeaponClass ? GetDefault<AWDWeapon>(Item.WeaponClass) : nullptr;
			if (Chosen == Preferred && Chosen)
			{
				break;
			}
			if (Weapon && Weapon->Slot == EWDWeaponSlot::Primary && Item.Price <= Budget.MaxPrimaryPrice && CanSpend(Item.Price) && (!Chosen || Item.Price > Chosen->Price))
			{
				Chosen = &Item;
			}
		}
		if (Chosen)
		{
			UE_LOGF(LogMultiFPS, Verbose, "%ls buys %ls", *WDPlayerState->GetPlayerName(), *GetNameSafe(Chosen->WeaponClass));
			GameMode->BuyWeapon(*Soldier, Chosen->WeaponClass);
		}
	}

	for (int32 Index = Catalog->Armors.Num() - 1; Index >= 0; --Index)
	{
		if (CanSpend(Catalog->Armors[Index].Price) && GameMode->BuyArmor(*Soldier, Index) == EWDBuyResult::Bought)
		{
			break;
		}
	}

	// 능력은 슬롯마다 한 번씩 돌아가며 채운다. 한 능력에 몰지 않게
	const UWDAgentDefinition* Agent = WDPlayerState->GetAgent();
	for (bool bBoughtAny = true; bBoughtAny && Agent;)
	{
		bBoughtAny = false;
		for (const EWDWeaponSlot Slot : { EWDWeaponSlot::Ability1, EWDWeaponSlot::Ability2, EWDWeaponSlot::Signature })
		{
			const FWDAgentAbility* Ability = Agent->FindAbility(Slot);
			if (Ability && CanSpend(Ability->Price))
			{
				bBoughtAny |= GameMode->BuyAbilityCharge(*Soldier, Slot) == EWDBuyResult::Bought;
			}
		}
	}
}
