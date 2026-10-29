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
	// For testing near bots: they still move and hear, but pick no targets, so they never shoot
	static TAutoConsoleVariable<bool> CVarPassive(TEXT("WD.BotsPassive"), false,
		TEXT("Bots pick no targets, so they never shoot. Server."), ECVF_Cheat);

	// Sight is lost this much farther out than it is gained
	constexpr float LoseSightMargin = 1.1f;
	// Each noise says how far it carries; this only caps it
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
	// Sight caches a pawn's team when it registers, before the game mode sets it, so teams are checked in IsEnemy
	SightConfig->DetectionByAffiliation.bDetectEnemies = true;
	SightConfig->DetectionByAffiliation.bDetectNeutrals = true;
	SightConfig->DetectionByAffiliation.bDetectFriendlies = true;
	Perception->ConfigureSense(*SightConfig);

	// Gunfire and blasts; teams are checked in HandleTargetPerceptionUpdated as for sight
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

	// The miss grows with distance, so the spread is an angle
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

	// The constructor runs before config values are loaded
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
		// A random first delay spreads the bots' thinking over the interval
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
	// Blinded by a flash, it keeps what it saw but picks none of it until it can see again; passive ones never do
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
		// Calls out a newly found enemy, so players in its team see it too
		UWDPingSubsystem* Pings = GetWorld()->GetSubsystem<UWDPingSubsystem>();
		if (Best && Pings)
		{
			Pings->PingEnemy(GetPlayerState<AWDPlayerState>(), Best);
		}
	}

	if (Best)
	{
		SetFocus(Best, EAIFocusPriority::Gameplay);
		// Found what it was looking for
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
	// Abilities are only used by UpdateAbilities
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
		// Tops up between fights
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
		// One shot a think; the weapon's own fire rate limits the rest
		BotCharacter->StartFiring();
		BotCharacter->StopFiring();
	}
}

namespace WDBot
{
	// Time an ability is held before use, for the draw
	constexpr double AbilityDrawTime = 0.4;
	// Gives up on an ability that never came to hand
	constexpr double AbilityGiveUpTime = 2.0;
	// Time after a use before going back to the gun, for the throw or the device's recovery
	constexpr double AbilityRecoveryTime = 1.0;
	// Health fraction below which it heals
	constexpr float HurtFraction = 0.6f;
	// It throws a flash or smoke no nearer than this, and goes for a site with them from no farther
	constexpr float MinThrowDistance = 700.f;
	constexpr float SiteThrowDistance = 2500.f;
	// How far past a site's middle, toward the defenders' side, the attackers' smoke goes
	constexpr float SiteSmokeDepth = 800.f;
	// A throw aims this high above the ground at its spot
	constexpr float ThrowSpotHeight = 60.f;
	// It dashes onto a site or to the bomb from no farther than this, and speeds up from this far
	constexpr float DashDistance = 1500.f;
	constexpr float BoostDistance = 3000.f;
	// Looks away from its flash until this long after the fuse
	constexpr double FlashLookAwayMargin = 0.3;
	// Cover: spots weighed per move, the height it needs covering at and how near the cover, and how far it must see over it
	constexpr int32 CoverSamples = 8;
	constexpr float CoverChestHeight = 70.f;
	constexpr float CoverEyeHeight = 160.f;
	constexpr float CoverReach = 250.f;
	constexpr float WatchReach = 800.f;

	/** The ground under Location, raised by ThrowSpotHeight, or Location itself over nothing. */
	FVector GetThrowSpot(const UWorld& World, const FVector& Location)
	{
		FHitResult Ground;
		if (World.LineTraceSingleByChannel(Ground, Location + FVector(0.f, 0.f, 300.f), Location - FVector(0.f, 0.f, 1000.f), ECC_Visibility))
		{
			return Ground.Location + FVector(0.f, 0.f, ThrowSpotHeight);
		}
		return Location;
	}

	float GetHealthFraction(const AWDCharacter& Character)
	{
		const AWDPlayerState* WDPlayerState = Character.GetWDPlayerState();
		const UWDAttributeSet* Attributes = WDPlayerState ? WDPlayerState->GetAttributeSet() : nullptr;
		return Attributes && Attributes->GetMaxHealth() > 0.f ? Attributes->GetHealth() / Attributes->GetMaxHealth() : 1.f;
	}
}

bool AWDBotController::UpdateAbilities()
{
	AWDCharacter* BotCharacter = GetBotCharacter();
	UWDEquipmentComponent* Equipment = BotCharacter->GetEquipment();
	const AWDWeapon* Held = Equipment->GetCurrentWeapon();
	const double Now = GetWorld()->GetTimeSeconds();

	if (PendingAbility.IsSet())
	{
		// Aims a throw at its spot afresh each think, as it may be moving
		const AWDProjectileWeapon* Thrown = Cast<AWDProjectileWeapon>(Held);
		FVector AimPoint;
		if (PendingAbilitySpot.IsSet() && Thrown && Held->Slot == PendingAbility.GetValue() && GetThrowAim(*Thrown, PendingAbilitySpot.GetValue(), AimPoint))
		{
			ThrowAimPoint = AimPoint;
			SetFocalPoint(AimPoint, EAIFocusPriority::Gameplay);
		}
		if (!Held || Held->Slot != PendingAbility.GetValue())
		{
			// Not in hand yet
			if (Now - PendingAbilityTime > WDBot::AbilityGiveUpTime)
			{
				PendingAbility.Reset();
				PendingAbilitySpot.Reset();
				ThrowAimPoint.Reset();
			}
			return PendingAbility.IsSet();
		}
		if (Now - Held->GetLastEquipTime() >= WDBot::AbilityDrawTime)
		{
			UE_LOGF(LogMultiFPS, Verbose, "%ls uses %ls", *GetNameSafe(GetPlayerState<APlayerState>()), *Held->GetName());
			BotCharacter->StartFiring();
			BotCharacter->StopFiring();
			if (Thrown && Thrown->ProjectileClass && Thrown->ProjectileClass->IsChildOf<AWDFlashProjectile>() && PendingAbilitySpot.IsSet())
			{
				FlashSpot = PendingAbilitySpot.GetValue();
				LookAwayEndTime = Now + GetDefault<AWDProjectile>(Thrown->ProjectileClass)->FuseTime + WDBot::FlashLookAwayMargin;
			}
			PendingAbility.Reset();
			PendingAbilitySpot.Reset();
			ThrowAimPoint.Reset();
			ReturnToArmsTime = Now + WDBot::AbilityRecoveryTime;
			NextAbilityTime = Now + AbilityPause;
		}
		return true;
	}

	// Turns its back on its own flash until it goes off, unless there is someone to shoot
	if (LookAwayEndTime >= 0.0)
	{
		if (Now >= LookAwayEndTime)
		{
			LookAwayEndTime = -1.0;
		}
		else if (!Target.IsValid())
		{
			const FVector Location = BotCharacter->GetActorLocation();
			SetFocalPoint(Location + (Location - FlashSpot).GetSafeNormal2D() * 1000.f, EAIFocusPriority::Gameplay);
		}
	}

	// The last charge puts the ability away by itself; one with charges left stays in hand
	if (ReturnToArmsTime >= 0.0 && Now >= ReturnToArmsTime)
	{
		ReturnToArmsTime = -1.0;
		if (Held && WDWeaponSlots::IsAbility(Held->Slot))
		{
			Equipment->EquipPreviousWeapon();
		}
	}

	// Nothing new once the round is decided: it would only be wasted
	const AWDGameState* WDGameState = GetWDGameState();
	const bool bCombat = WDGameState && WDGameState->GetRound().Phase == EWDRoundPhase::Combat;
	if (!bCombat || !BotCharacter->CanUseWeapons() || Now < NextAbilityTime || ReturnToArmsTime >= 0.0)
	{
		return false;
	}
	const FAbilitySituation Situation = GetAbilitySituation();
	for (const AWDWeapon* Ability : Equipment->GetWeapons())
	{
		TOptional<FVector> Spot;
		if (Ability && WDWeaponSlots::IsAbility(Ability->Slot) && Ability->GetAmmo() > 0 && WantsToUse(*Ability, Situation, Spot))
		{
			// One used at once stays out of the hands: no drawing, no going back to arms
			if (const AWDDeviceWeapon* AtOnce = Cast<AWDDeviceWeapon>(Ability); AtOnce && AtOnce->bUseAtOnce)
			{
				if (BotCharacter->UseDeviceAtOnce(*AtOnce))
				{
					UE_LOGF(LogMultiFPS, Verbose, "%ls uses %ls", *GetNameSafe(GetPlayerState<APlayerState>()), *Ability->GetName());
					NextAbilityTime = Now + AbilityPause;
				}
				return false;
			}
			SetTriggerHeld(false);
			Equipment->EquipSlot(static_cast<int32>(Ability->Slot));
			PendingAbility = Ability->Slot;
			PendingAbilitySpot = Spot;
			PendingAbilityTime = Now;
			return true;
		}
	}
	return false;
}

AWDBotController::FAbilitySituation AWDBotController::GetAbilitySituation() const
{
	FAbilitySituation Situation;
	Situation.Location = GetBotCharacter()->GetActorLocation();
	Situation.TargetCharacter = Target.Get();
	Situation.TargetDistance = Situation.TargetCharacter ? FVector::Dist(Situation.Location, Situation.TargetCharacter->GetActorLocation()) : 0.f;
	const AWDGameState* WDGameState = GetWDGameState();
	const AWDPlayerState* WDPlayerState = GetPlayerState<AWDPlayerState>();
	Situation.bAttacker = WDGameState && WDPlayerState && WDGameState->IsAttacking(WDPlayerState->GetTeamIndex());
	Situation.Bomb = WDGameState ? WDGameState->GetBomb() : nullptr;
	const bool bPlanted = Situation.Bomb && Situation.Bomb->GetState() == EWDBombState::Planted;
	Situation.SiteAhead = Situation.bAttacker && !bPlanted ? GetAttackSite() : nullptr;
	Situation.SiteDistance = Situation.SiteAhead ? FVector::Dist2D(Situation.Location, Situation.SiteAhead->GetActorLocation()) : 0.f;
	if (Situation.SiteAhead && (Situation.SiteDistance <= SiteRadius || AWDBombSite::FindAt(GetWorld(), Situation.Location)))
	{
		Situation.SiteAhead = nullptr;
	}
	Situation.BombDistance = Situation.Bomb ? FVector::Dist(Situation.Location, Situation.Bomb->GetActorLocation()) : 0.f;
	Situation.bGoingToDefuse = bPlanted && !Situation.bAttacker && Situation.BombDistance > Situation.Bomb->DefuseRange;
	return Situation;
}

bool AWDBotController::WantsToUse(const AWDWeapon& Weapon, const FAbilitySituation& Situation, TOptional<FVector>& OutSpot) const
{
	if (const AWDDeviceWeapon* Device = Cast<AWDDeviceWeapon>(&Weapon))
	{
		return WantsToUseDevice(*Device, Situation);
	}
	const AWDProjectileWeapon* Thrown = Cast<AWDProjectileWeapon>(&Weapon);
	return Thrown && Thrown->ProjectileClass && WantsToThrow(*Thrown, Situation, OutSpot);
}

bool AWDBotController::WantsToUseDevice(const AWDDeviceWeapon& Device, const FAbilitySituation& Situation) const
{
	const AWDCharacter* BotCharacter = GetBotCharacter();
	const AWDCharacter* TargetCharacter = Situation.TargetCharacter;
	const float TargetDistance = Situation.TargetDistance;
	if (!Device.CanUse(*BotCharacter))
	{
		return false;
	}
	if (const AWDHealDevice* Heal = Cast<AWDHealDevice>(&Device))
	{
		if (WDBot::GetHealthFraction(*BotCharacter) < WDBot::HurtFraction)
		{
			// Not in the middle of a fight, unless it is the ultimate
			return !TargetCharacter || Heal->Slot == EWDWeaponSlot::Ultimate;
		}
		// A heal for the team: when a teammate in reach is hurt
		for (TActorIterator<AWDCharacter> It(GetWorld()); Heal->Radius > 0.f && It; ++It)
		{
			const AWDCharacter* Teammate = *It;
			if (Teammate != BotCharacter && !Teammate->IsDead() && Teammate->GetGenericTeamId() == BotCharacter->GetGenericTeamId()
				&& FVector::Dist(Teammate->GetActorLocation(), Situation.Location) <= Heal->Radius
				&& WDBot::GetHealthFraction(*Teammate) < WDBot::HurtFraction)
			{
				return true;
			}
		}
		return false;
	}
	if (const AWDScanDevice* Scan = Cast<AWDScanDevice>(&Device))
	{
		if (TargetCharacter)
		{
			return false;
		}
		if (Scan->Radius <= 0.f || HasAlert())
		{
			return true;
		}
		// Attackers before walking onto the site
		const AWDBombSite* Site = Situation.bAttacker ? GetAttackSite() : nullptr;
		return Site && FVector::Dist(Site->GetActorLocation(), Situation.Location) <= Scan->Radius;
	}
	if (const AWDBarrageDevice* Barrage = Cast<AWDBarrageDevice>(&Device))
	{
		return TargetCharacter && TargetDistance >= 1500.f && TargetDistance <= Barrage->Range;
	}
	if (Cast<AWDShieldDevice>(&Device))
	{
		// Cover against what it holds the site against
		return TargetCharacter && !Situation.bAttacker && TargetDistance >= 800.f;
	}
	// Onto the site, or to the bomb, along the way it goes: a boost from farther off than a dash
	const float MoveAbilityDistance = Cast<AWDBoostDevice>(&Device) ? WDBot::BoostDistance : Cast<AWDDashDevice>(&Device) ? WDBot::DashDistance : 0.f;
	if (MoveAbilityDistance > 0.f)
	{
		return !TargetCharacter && bMoving
			&& ((Situation.SiteAhead && Situation.SiteDistance <= MoveAbilityDistance) || (Situation.bGoingToDefuse && Situation.BombDistance <= MoveAbilityDistance));
	}
	return false;
}

bool AWDBotController::WantsToThrow(const AWDProjectileWeapon& Thrown, const FAbilitySituation& Situation, TOptional<FVector>& OutSpot) const
{
	// A frag at the target; a flash or smoke at it would blind the bot or hide the target
	if (Thrown.ProjectileClass->IsChildOf<AWDExplosiveProjectile>())
	{
		return Situation.TargetCharacter && Situation.TargetDistance >= 700.f && Situation.TargetDistance <= 2000.f;
	}
	if (Situation.TargetCharacter)
	{
		return false;
	}

	const AWDBombSite* SiteAhead = Situation.SiteAhead;
	const bool bSiteInReach = SiteAhead && Situation.SiteDistance <= WDBot::SiteThrowDistance;
	TOptional<FVector> Spot;
	if (Thrown.ProjectileClass->IsChildOf<AWDFlashProjectile>())
	{
		// At an enemy it heard or was hurt by, or onto the site before stepping on
		if (HasAlert())
		{
			Spot = AlertLocation;
		}
		else if (bSiteInReach)
		{
			Spot = SiteAhead->GetActorLocation();
		}
	}
	else if (Thrown.ProjectileClass->IsChildOf<AWDSmokeProjectile>())
	{
		// The site's far side, where defenders watch it from, or cover over the bomb to defuse it
		FVector DefendersCenter;
		if (bSiteInReach && GetStartsCenter(AWDGameState::DefenseStartTag, DefendersCenter))
		{
			const FVector SiteLocation = SiteAhead->GetActorLocation();
			Spot = SiteLocation + (DefendersCenter - SiteLocation).GetSafeNormal2D() * WDBot::SiteSmokeDepth;
		}
		else if (Situation.bGoingToDefuse && Situation.BombDistance <= WDBot::SiteThrowDistance)
		{
			Spot = Situation.Bomb->GetActorLocation();
		}
	}
	if (!Spot.IsSet())
	{
		return false;
	}
	const FVector ThrowSpot = WDBot::GetThrowSpot(*GetWorld(), Spot.GetValue());
	const UWDSmokeSubsystem* Smoke = GetWorld()->GetSubsystem<UWDSmokeSubsystem>();
	// Not one already smoked
	if (FVector::Dist(Situation.Location, ThrowSpot) < WDBot::MinThrowDistance
		|| (Thrown.ProjectileClass->IsChildOf<AWDSmokeProjectile>() && Smoke && Smoke->BlocksSight(ThrowSpot, ThrowSpot)))
	{
		return false;
	}
	FVector AimPoint;
	if (!GetThrowAim(Thrown, ThrowSpot, AimPoint))
	{
		return false;
	}
	OutSpot = ThrowSpot;
	return true;
}

bool AWDBotController::GetThrowAim(const AWDProjectileWeapon& Weapon, const FVector& Spot, FVector& OutAimPoint) const
{
	const APawn* BotPawn = GetPawn();
	const AWDProjectile* Projectile = Weapon.ProjectileClass ? GetDefault<AWDProjectile>(Weapon.ProjectileClass) : nullptr;
	if (!BotPawn || !Projectile)
	{
		return false;
	}
	const float GravityScale = Projectile->GetProjectileMovement() ? Projectile->GetProjectileMovement()->ProjectileGravityScale : 1.f;

	// A flat throw when nothing is in the way, otherwise a lob over it
	UGameplayStatics::FSuggestProjectileVelocityParameters Params(this, BotPawn->GetPawnViewLocation(), Spot, Weapon.LaunchSpeed);
	Params.OverrideGravityZ = GetWorld()->GetGravityZ() * GravityScale;
	Params.CollisionRadius = 10.f;
	Params.ActorsToIgnore.Add(const_cast<APawn*>(BotPawn));
	FVector Velocity;
	bool bFound = UGameplayStatics::SuggestProjectileVelocity(Params, Velocity);
	if (!bFound)
	{
		Params.bFavorHighArc = true;
		bFound = UGameplayStatics::SuggestProjectileVelocity(Params, Velocity);
	}
	if (!bFound)
	{
		return false;
	}

	// The launch lofts the aim by the weapon's angle, so aim that much lower
	FRotator Aim = Velocity.Rotation();
	Aim.Pitch -= Weapon.LaunchLoftAngle;
	OutAimPoint = BotPawn->GetPawnViewLocation() + Aim.Vector() * 1000.f;
	return true;
}

void AWDBotController::UpdateMovement()
{
	// Holds still to shoot, and in the buy phase, when the spawn area keeps everyone in anyway
	const AWDGameState* GameState = GetWDGameState();
	if (Target.IsValid() || (GameState && GameState->IsBuyPhase()))
	{
		if (bMoving)
		{
			HaltMovement();
		}
		return;
	}

	if (UpdateBombObjective() || UpdateInvestigation())
	{
		return;
	}

	FVector Post;
	float PostRadius = 0.f;
	TOptional<FVector> ThreatFrom;
	if (GetPost(Post, PostRadius, ThreatFrom))
	{
		// Sets out again when the post moves away, as an escorted carrier does
		HeadFor(Post, PostRadius, 300.f, ThreatFrom);
		return;
	}

	if (bMoving || GetWorld()->GetTimeSeconds() < NextWanderTime)
	{
		return;
	}
	const TArray<const APlayerStart*> DefenderStarts = GetStarts(AWDGameState::DefenseStartTag);
	if (!DefenderStarts.IsEmpty())
	{
		MoveNear(DefenderStarts[FMath::RandRange(0, DefenderStarts.Num() - 1)]->GetActorLocation(), WanderRadius);
	}
}

bool AWDBotController::UpdateBombObjective()
{
	const AWDGameState* WDGameState = GetWDGameState();
	AWDBomb* Bomb = WDGameState ? WDGameState->GetBomb() : nullptr;
	AWDCharacter* BotCharacter = GetBotCharacter();
	const AWDPlayerState* WDPlayerState = GetPlayerState<AWDPlayerState>();
	if (!Bomb || !BotCharacter || !WDPlayerState || WDGameState->GetRound().Phase != EWDRoundPhase::Combat)
	{
		return false;
	}
	// Planting or defusing: stays at it
	if (Bomb->GetActionCharacter() == BotCharacter)
	{
		return true;
	}

	const bool bAttacker = WDGameState->IsAttacking(WDPlayerState->GetTeamIndex());
	const FVector Location = BotCharacter->GetActorLocation();
	FVector Goal;
	float Radius = 0.f;
	switch (Bomb->GetState())
	{
	case EWDBombState::Carried:
		if (Bomb->GetCarrier() != BotCharacter)
		{
			return false;
		}
		if (AWDBombSite::FindAt(GetWorld(), Location) && Bomb->StartAction(*BotCharacter))
		{
			HaltMovement();
			return true;
		}
		if (!ObjectiveSite.IsValid())
		{
			const TArray<AWDBombSite*> Sites = AWDBombSite::GetAll(GetWorld());
			if (Sites.IsEmpty())
			{
				return false;
			}
			ObjectiveSite = Sites[FMath::RandRange(0, Sites.Num() - 1)];
		}
		Goal = ObjectiveSite->GetActorLocation();
		Radius = 400.f;
		break;
	case EWDBombState::Dropped:
		if (!bAttacker)
		{
			return false;
		}
		Goal = Bomb->GetActorLocation();
		Radius = 50.f;
		break;
	case EWDBombState::Planted:
		if (bAttacker)
		{
			return false;
		}
		if (FVector::Dist(Location, Bomb->GetActorLocation()) <= Bomb->DefuseRange && Bomb->StartAction(*BotCharacter))
		{
			HaltMovement();
			return true;
		}
		Goal = Bomb->GetActorLocation();
		Radius = 50.f;
		break;
	default:
		return false;
	}

	// Sets out once for the goal; a path that failed waits out the pause before the next try
	HeadFor(Goal, Radius, 100.f);
	return true;
}

void AWDBotController::HeadFor(const FVector& Goal, float Radius, float Slack, const TOptional<FVector>& ThreatFrom)
{
	const bool bHeadingThere = bMoving && FVector::Dist2D(MoveGoal, Goal) <= Radius + Slack;
	if (!bHeadingThere && (bMoving || GetWorld()->GetTimeSeconds() >= NextWanderTime))
	{
		MoveNear(Goal, Radius, ThreatFrom);
	}
}

void AWDBotController::HaltMovement()
{
	StopMovement();
	bMoving = false;
}

AWDBombSite* AWDBotController::GetAttackSite() const
{
	const AWDGameState* WDGameState = GetWDGameState();
	const AWDBomb* Bomb = WDGameState ? WDGameState->GetBomb() : nullptr;
	const AWDCharacter* Carrier = Bomb ? Bomb->GetCarrier() : nullptr;
	// A bot carrier has picked one
	const AWDBotController* CarrierBot = Carrier ? Cast<AWDBotController>(Carrier->GetController()) : nullptr;
	if (CarrierBot && CarrierBot->ObjectiveSite.IsValid())
	{
		return CarrierBot->ObjectiveSite.Get();
	}

	// Otherwise wherever the bomb is closest to: where a player carries it, or where it lies
	const FVector BombLocation = Carrier ? Carrier->GetActorLocation() : Bomb ? Bomb->GetActorLocation() : GetBotCharacter()->GetActorLocation();
	AWDBombSite* Nearest = nullptr;
	for (AWDBombSite* Site : AWDBombSite::GetAll(GetWorld()))
	{
		if (!Nearest || FVector::DistSquared(Site->GetActorLocation(), BombLocation) < FVector::DistSquared(Nearest->GetActorLocation(), BombLocation))
		{
			Nearest = Site;
		}
	}
	return Nearest;
}

bool AWDBotController::GetPost(FVector& OutLocation, float& OutRadius, TOptional<FVector>& OutThreatFrom) const
{
	const AWDGameState* WDGameState = GetWDGameState();
	const AWDPlayerState* WDPlayerState = GetPlayerState<AWDPlayerState>();
	const AWDCharacter* BotCharacter = GetBotCharacter();
	const TArray<AWDBombSite*> Sites = AWDBombSite::GetAll(GetWorld());
	if (!WDGameState || !WDPlayerState || !BotCharacter || Sites.IsEmpty())
	{
		return false;
	}
	const AWDBomb* Bomb = WDGameState->GetBomb();

	if (!WDGameState->IsAttacking(WDPlayerState->GetTeamIndex()))
	{
		// Defenders spread over the sites in their team's order
		int32 Order = 0;
		for (const APlayerState* Other : WDGameState->PlayerArray)
		{
			if (Other == WDPlayerState)
			{
				break;
			}
			const AWDPlayerState* Teammate = Cast<AWDPlayerState>(Other);
			Order += Teammate && Teammate->GetTeamIndex() == WDPlayerState->GetTeamIndex() ? 1 : 0;
		}
		OutLocation = Sites[Order % Sites.Num()]->GetActorLocation();
		OutRadius = SiteRadius;
		FVector AttackersCenter;
		if (GetStartsCenter(AWDGameState::AttackStartTag, AttackersCenter))
		{
			OutThreatFrom = AttackersCenter;
		}
		return true;
	}

	if (Bomb && Bomb->GetState() == EWDBombState::Planted)
	{
		OutLocation = Bomb->GetActorLocation();
		OutRadius = EscortRadius;
		FVector DefendersCenter;
		if (GetStartsCenter(AWDGameState::DefenseStartTag, DefendersCenter))
		{
			OutThreatFrom = DefendersCenter;
		}
		return true;
	}

	// Entry and Recon agents go ahead; the rest stay with the carrier while there is one
	const UWDAgentDefinition* Agent = WDPlayerState->GetAgent();
	const bool bGoesAhead = Agent && (Agent->Role == EWDAgentRole::Entry || Agent->Role == EWDAgentRole::Recon);
	const AWDCharacter* Carrier = Bomb ? Bomb->GetCarrier() : nullptr;
	if (!bGoesAhead && Carrier && Carrier != BotCharacter && !Carrier->IsDead())
	{
		OutLocation = Carrier->GetActorLocation();
		OutRadius = EscortRadius;
		return true;
	}
	const AWDBombSite* Site = GetAttackSite();
	OutLocation = Site ? Site->GetActorLocation() : Sites[0]->GetActorLocation();
	OutRadius = SiteRadius;
	return true;
}

TArray<const APlayerStart*> AWDBotController::GetStarts(FName Tag) const
{
	TArray<const APlayerStart*> Starts;
	for (TActorIterator<APlayerStart> It(GetWorld()); It; ++It)
	{
		if (It->PlayerStartTag == Tag)
		{
			Starts.Add(*It);
		}
	}
	return Starts;
}

bool AWDBotController::GetStartsCenter(FName Tag, FVector& OutCenter) const
{
	const TArray<const APlayerStart*> Starts = GetStarts(Tag);
	if (Starts.IsEmpty())
	{
		return false;
	}
	FVector Sum = FVector::ZeroVector;
	for (const APlayerStart* Start : Starts)
	{
		Sum += Start->GetActorLocation();
	}
	OutCenter = Sum / Starts.Num();
	return true;
}

bool AWDBotController::PickCoverSpot(const FVector& Center, float Radius, const FVector& ThreatFrom, FVector& OutSpot) const
{
	const UNavigationSystemV1* Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
	if (!Navigation)
	{
		return false;
	}
	FCollisionQueryParams Params(SCENE_QUERY_STAT(BotCover), false, GetPawn());
	const FCollisionObjectQueryParams Geometry(FCollisionObjectQueryParams::InitType::AllStaticObjects);

	// Covered counts most, then a view over the cover; a little chance settles the rest
	float BestScore = -1.f;
	for (int32 Sample = 0; Sample < WDBot::CoverSamples; ++Sample)
	{
		FNavLocation Point;
		if (!Navigation->GetRandomPointInNavigableRadius(Center, Radius, Point))
		{
			continue;
		}
		const FVector Toward = (ThreatFrom - Point.Location).GetSafeNormal2D();
		const FVector Chest = Point.Location + FVector(0.f, 0.f, WDBot::CoverChestHeight);
		const FVector Eye = Point.Location + FVector(0.f, 0.f, WDBot::CoverEyeHeight);
		FHitResult Hit;
		const bool bCovered = GetWorld()->LineTraceSingleByObjectType(Hit, Chest, Chest + Toward * WDBot::CoverReach, Geometry, Params);
		const bool bWatches = !GetWorld()->LineTraceSingleByObjectType(Hit, Eye, Eye + Toward * WDBot::WatchReach, Geometry, Params);
		const float Score = (bCovered ? 2.f : 0.f) + (bWatches ? 1.f : 0.f) + FMath::FRand() * 0.5f;
		if (Score > BestScore)
		{
			BestScore = Score;
			OutSpot = Point.Location;
		}
	}
	return BestScore >= 0.f;
}

bool AWDBotController::UpdateInvestigation()
{
	if (!HasAlert())
	{
		if (InvestigateGoal.IsSet())
		{
			if (bMoving)
			{
				HaltMovement();
			}
			InvestigateGoal.Reset();
		}
		return false;
	}

	// Turns toward a noise farther off, or any alert while a player leads it, and carries on
	const bool bGoLook = (bAlertFromDamage || FVector::Dist(GetBotCharacter()->GetActorLocation(), AlertLocation) <= InvestigateDistance);
	if (!bGoLook)
	{
		return false;
	}

	// Sets out once per alert location; one that cannot be reached is not retried until the alert moves
	if (!InvestigateGoal.IsSet() || FVector::Dist(InvestigateGoal.GetValue(), AlertLocation) > InvestigateRadius)
	{
		InvestigateGoal = AlertLocation;
		MoveNear(AlertLocation, InvestigateRadius);
	}
	return true;
}

bool AWDBotController::HasAlert() const
{
	return GetWorld()->GetTimeSeconds() - AlertTime <= AlertMemory;
}

void AWDBotController::Alert(const FVector& Location, bool bFromDamage)
{
	// Being hurt outranks a noise heard just after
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
	// A grenade's thrower
	return Actor ? Cast<AWDCharacter>(Actor->GetInstigator()) : nullptr;
}

float AWDBotController::GetAimErrorAngle() const
{
	const double OnTarget = GetWorld()->GetTimeSeconds() - TargetTime - ReactionTime;
	const float Settled = AimSettleTime > 0.f ? FMath::Clamp(static_cast<float>(OnTarget) / AimSettleTime, 0.f, 1.f) : 1.f;
	return FMath::Lerp(AimErrorAngle, SettledAimErrorAngle, Settled);
}

void AWDBotController::MoveNear(const FVector& Location, float Radius, const TOptional<FVector>& ThreatFrom)
{
	const UNavigationSystemV1* Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
	FVector Spot;
	bool bFound = ThreatFrom.IsSet() && PickCoverSpot(Location, Radius, ThreatFrom.GetValue(), Spot);
	if (!bFound)
	{
		FNavLocation Point;
		bFound = Navigation && Navigation->GetRandomPointInNavigableRadius(Location, Radius, Point);
		Spot = Point.Location;
	}
	if (bFound && MoveToLocation(Spot, 100.f, true, true, false, /*bCanStrafe*/ false) == EPathFollowingRequestResult::RequestSuccessful)
	{
		bMoving = true;
		MoveGoal = Spot;
		return;
	}

	// Already there, or no way there: try again after a pause
	bMoving = false;
	NextWanderTime = GetWorld()->GetTimeSeconds() + FMath::FRandRange(WanderPause.X, WanderPause.Y);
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

	// Hurt, or heard gunfire, a blast or running steps. Its own and its team's are ignored; a source it cannot tell is
	// worth a look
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
	// One in sight is already a target candidate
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
	// A new round or phase: picks a fresh spot, and a fresh site for the bomb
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

	// The most armor the rest of the money buys
	for (int32 Index = Catalog->Armors.Num() - 1; Index >= 0; --Index)
	{
		if (Catalog->Armors[Index].Price <= WDPlayerState->GetMoney() && GameMode->BuyArmor(*Soldier, Index) == EWDBuyResult::Bought)
		{
			break;
		}
	}
}
