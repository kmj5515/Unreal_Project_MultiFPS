// Copyright Epic Games, Inc. All Rights Reserved.

#include "AI/WDBotController.h"
#include "Character/WDAgentDefinition.h"
#include "Character/WDCharacter.h"
#include "Comms/WDPingSubsystem.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerStart.h"
#include "Game/WDBomb.h"
#include "Game/WDBombSite.h"
#include "Game/WDGameMode.h"
#include "Game/WDGameState.h"
#include "GameFramework/ProjectileMovementComponent.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "Navigation/PathFollowingComponent.h"
#include "NavigationSystem.h"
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
#include "Weapon/WDProjectileWeapon.h"
#include "Weapon/WDWeapon.h"
#include "Weapon/WDWeaponCatalog.h"
#include "MultiFPS.h"

namespace WDBot
{
	// 봇 근처 테스트용. 이동과 청각은 그대로지만 목표를 고르지 않아 쏘지 않는다
	static TAutoConsoleVariable<bool> CVarPassive(TEXT("WD.BotsPassive"), false,
		TEXT("Bots pick no targets, so they never shoot. Server."), ECVF_Cheat);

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

FVector AWDBotController::GetFocalPointOnActor(const AActor* Actor) const
{
	FVector Point = Super::GetFocalPointOnActor(Actor) + FVector(0.f, 0.f, AimHeight);

	const APawn* BotPawn = GetPawn();
	const AWDCharacter* BotCharacter = GetBotCharacter();
	if (!Actor || Actor != Target.Get() || !BotPawn || !BotCharacter)
	{
		return Point;
	}

	// 거리에 따라 빗나감이 커지므로 퍼짐을 각도로 둔다
	const float Distance = FVector::Dist(BotPawn->GetPawnViewLocation(), Point);
	Point += AimErrorDirection * Distance * FMath::Tan(FMath::DegreesToRadians(GetAimErrorAngle()));
	return Point;
}

void AWDBotController::UpdateControlRotation(float DeltaTime, bool bUpdatePawn)
{
	Super::UpdateControlRotation(DeltaTime, bUpdatePawn);

	const APawn* BotPawn = GetPawn();
	if (ThrowAimPoint.IsSet() && BotPawn)
	{
		SetControlRotation((ThrowAimPoint.GetValue() - BotPawn->GetPawnViewLocation()).Rotation());
	}
}

void AWDBotController::OnMoveCompleted(FAIRequestID RequestID, const FPathFollowingResult& Result)
{
	Super::OnMoveCompleted(RequestID, Result);

	bMoving = false;
	NextWanderTime = GetWorld()->GetTimeSeconds() + FMath::FRandRange(WanderPause.X, WanderPause.Y);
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
			TimerManager.SetTimer(ThinkTimer, this, &AWDBotController::Think, ThinkInterval, true, FMath::FRandRange(0.01f, ThinkInterval));
		}
	}
	else if (TimerManager.IsTimerActive(ThinkTimer))
	{
		TimerManager.ClearTimer(ThinkTimer);
		StopActing();
	}
}

void AWDBotController::Think()
{
	AWDCharacter* BotCharacter = GetBotCharacter();
	if (!BotCharacter || BotCharacter->IsDead())
	{
		StopActing();
		return;
	}

	UpdateTarget();
	if (!UpdateAbilities())
	{
		UpdateWeapon();
	}
	UpdateMovement();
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
	PendingAbility.Reset();
	PendingAbilitySpot.Reset();
	ThrowAimPoint.Reset();
	LookAwayEndTime = -1.0;
	ReturnToArmsTime = -1.0;
}

void AWDBotController::UpdateTarget()
{
	SeenCharacters.RemoveAll([](const TWeakObjectPtr<AWDCharacter>& Seen) { return !Seen.IsValid() || Seen->IsDead(); });

	const FVector Location = GetBotCharacter()->GetActorLocation();
	AWDCharacter* Best = nullptr;
	double BestScore = TNumericLimits<double>::Max();
	// 섬광에 눈이 멀면 본 것은 기억하지만 다시 볼 수 있을 때까지 목표로 고르지 않는다. 수동 봇은 고르지 않는다
	const bool bPicksNone = GetBotCharacter()->IsBlinded() || WDBot::CVarPassive.GetValueOnGameThread();
	for (const TWeakObjectPtr<AWDCharacter>& Seen : SeenCharacters)
	{
		AWDCharacter* Enemy = Seen.Get();
		if (bPicksNone || !IsEnemy(Enemy))
		{
			continue;
		}
		const double Score = FVector::DistSquared(Location, Enemy->GetActorLocation());
		if (Score < BestScore)
		{
			Best = Enemy;
			BestScore = Score;
		}
	}

	if (Best != Target.Get())
	{
		Target = Best;
		TargetTime = GetWorld()->GetTimeSeconds();
		// 새로 찾은 적을 알려 같은 팀 플레이어도 보게 한다
		UWDPingSubsystem* Pings = GetWorld()->GetSubsystem<UWDPingSubsystem>();
		if (Best && Pings)
		{
			Pings->PingEnemy(GetPlayerState<AWDPlayerState>(), Best);
		}
	}

	if (Best)
	{
		SetFocus(Best, EAIFocusPriority::Gameplay);
		// 찾던 것을 찾았다
		AlertTime = -UE_BIG_NUMBER;
	}
	else if (HasAlert())
	{
		SetFocalPoint(AlertLocation, EAIFocusPriority::Gameplay);
	}
	else
	{
		ClearFocus(EAIFocusPriority::Gameplay);
	}
	AimErrorDirection = FMath::VRand();
}

void AWDBotController::UpdateWeapon()
{
	AWDCharacter* BotCharacter = GetBotCharacter();
	AWDWeapon* Weapon = BotCharacter->GetEquipment()->GetCurrentWeapon();
	if (!Weapon)
	{
		SetTriggerHeld(false);
		return;
	}
	if (!Weapon->HasAnyAmmo())
	{
		SetTriggerHeld(false);
		BotCharacter->GetEquipment()->CycleWeapon(1);
		return;
	}
	// 능력은 UpdateAbilities에서만 쓴다
	if (WDWeaponSlots::IsAbility(Weapon->Slot))
	{
		SetTriggerHeld(false);
		return;
	}

	const double Now = GetWorld()->GetTimeSeconds();
	const AWDCharacter* TargetCharacter = Target.Get();
	const bool bCanShoot = TargetCharacter && BotCharacter->CanUseWeapons() && Now - TargetTime >= ReactionTime
		&& FVector::Dist(BotCharacter->GetActorLocation(), TargetCharacter->GetActorLocation()) <= FMath::Min(MaxEngageDistance, Weapon->MaxRange);
	if (!bCanShoot)
	{
		SetTriggerHeld(false);
		// 전투 사이에 보충한다
		if (!TargetCharacter && Weapon->bUsesAmmo && Weapon->GetAmmo() < Weapon->MagazineSize / 2 && Weapon->CanReload())
		{
			BotCharacter->Reload();
		}
		return;
	}

	if (Weapon->FireMode == EWDFireMode::Automatic)
	{
		if (bTriggerHeld)
		{
			if (Now >= BurstEndTime)
			{
				SetTriggerHeld(false);
				NextBurstTime = Now + BurstPause * FMath::FRandRange(0.75f, 1.25f);
			}
		}
		else if (Now >= NextBurstTime)
		{
			SetTriggerHeld(true);
			BurstEndTime = Now + BurstDuration * FMath::FRandRange(0.75f, 1.25f);
		}
	}
	else
	{
		// 판단마다 한 발. 나머지는 무기 자체의 연사 속도가 제한한다
		BotCharacter->StartFiring();
		BotCharacter->StopFiring();
	}
}

bool AWDBotController::HasAlert() const
{
	return GetWorld()->GetTimeSeconds() - AlertTime <= AlertMemory;
}

void AWDBotController::Alert(const FVector& Location, bool bFromDamage)
{
	// 피격이 직후에 들린 소음보다 우선한다
	const double Now = GetWorld()->GetTimeSeconds();
	if (!bFromDamage && bAlertFromDamage && Now - AlertTime <= UnderFireTime)
	{
		return;
	}
	AlertLocation = Location;
	AlertTime = Now;
	bAlertFromDamage = bFromDamage;

	const AWDPlayerState* WDPlayerState = GetPlayerState<AWDPlayerState>();
	UE_LOGF(LogMultiFPS, Verbose, "%ls %ls something %.0f m away", WDPlayerState ? *WDPlayerState->GetPlayerName() : *GetName(),
		bFromDamage ? TEXT("was hurt by") : TEXT("heard"), FVector::Dist(GetBotCharacter()->GetActorLocation(), Location) / 100.f);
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

float AWDBotController::GetAimErrorAngle() const
{
	const double OnTarget = GetWorld()->GetTimeSeconds() - TargetTime - ReactionTime;
	const float Settled = AimSettleTime > 0.f ? FMath::Clamp(static_cast<float>(OnTarget) / AimSettleTime, 0.f, 1.f) : 1.f;
	return FMath::Lerp(AimErrorAngle, SettledAimErrorAngle, Settled);
}

void AWDBotController::SetTriggerHeld(bool bHeld)
{
	if (bTriggerHeld == bHeld)
	{
		return;
	}
	bTriggerHeld = bHeld;

	if (AWDCharacter* BotCharacter = GetBotCharacter())
	{
		if (bHeld)
		{
			BotCharacter->StartFiring();
		}
		else
		{
			BotCharacter->StopFiring();
		}
	}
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
	// 시야 안의 적은 이미 목표 후보다
	if (!(Source && SeenCharacters.ContainsByPredicate([Source](const TWeakObjectPtr<AWDCharacter>& Seen) { return Seen.Get() == Source; })))
	{
		Alert(Stimulus.StimulusLocation, bDamage);
	}
}

void AWDBotController::HandleCharacterDied(AWDCharacter* DeadCharacter)
{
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

void AWDBotController::BuyWeapons()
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

	if (!Soldier->GetEquipment()->GetWeapon(EWDWeaponSlot::Primary))
	{
		const FWDWeaponShopItem* Best = nullptr;
		for (const FWDWeaponShopItem& Item : Catalog->Items)
		{
			const AWDWeapon* Weapon = Item.WeaponClass ? GetDefault<AWDWeapon>(Item.WeaponClass) : nullptr;
			if (Weapon && Weapon->Slot == EWDWeaponSlot::Primary && Item.Price <= WDPlayerState->GetMoney() && (!Best || Item.Price > Best->Price))
			{
				Best = &Item;
			}
		}
		if (Best)
		{
			GameMode->BuyWeapon(*Soldier, Best->WeaponClass);
		}
	}

	// 남은 돈으로 살 수 있는 가장 좋은 방어구
	for (int32 Index = Catalog->Armors.Num() - 1; Index >= 0; --Index)
	{
		if (Catalog->Armors[Index].Price <= WDPlayerState->GetMoney() && GameMode->BuyArmor(*Soldier, Index) == EWDBuyResult::Bought)
		{
			break;
		}
	}
}
