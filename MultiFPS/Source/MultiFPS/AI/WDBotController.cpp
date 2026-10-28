// Copyright Epic Games, Inc. All Rights Reserved.

#include "AI/WDBotController.h"
#include "Character/WDCharacter.h"
#include "Character/WDDownedRegistry.h"
#include "Comms/WDPingSubsystem.h"
#include "Engine/World.h"
#include "Game/WDControlZone.h"
#include "Game/WDGameState.h"
#include "HAL/IConsoleManager.h"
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
#include "Squad/WDSquadComponent.h"
#include "TimerManager.h"
#include "Weapon/WDEquipmentComponent.h"
#include "Weapon/WDWeapon.h"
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
	// After a teammate could not be reached or revived, the next look for one
	constexpr float ReviveRetryDelay = 3.f;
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

	// Ahead of a moving target and above it by the bullet's drop, over the time the bullet takes to get there
	const AWDWeapon* Weapon = BotCharacter->GetEquipment()->GetCurrentWeapon();
	const FVector Eye = BotPawn->GetPawnViewLocation();
	if (Weapon && !Weapon->IsHitscan())
	{
		float FlightTime = FVector::Dist(Eye, Point) / Weapon->MuzzleVelocity;
		const FVector LeadPoint = Point + Actor->GetVelocity() * FlightTime;
		FlightTime = FVector::Dist(Eye, LeadPoint) / Weapon->MuzzleVelocity;
		Point = LeadPoint - FVector(0.f, 0.f, 0.5f * GetWorld()->GetGravityZ() * FlightTime * FlightTime);
	}

	// The miss grows with distance, so the spread is an angle
	const float Distance = FVector::Dist(Eye, Point);
	Point += AimErrorDirection * Distance * FMath::Tan(FMath::DegreesToRadians(GetAimErrorAngle()));
	return Point;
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
		ZoneChangedHandle = GameState->OnZoneChanged.AddUObject(this, &AWDBotController::HandleZoneChanged);
	}
	UpdateThinking();
}

void AWDBotController::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (AWDGameState* GameState = GetWDGameState())
	{
		GameState->OnPhaseChanged.Remove(PhaseChangedHandle);
		GameState->OnZoneChanged.Remove(ZoneChangedHandle);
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
	if (!BotCharacter || !BotCharacter->IsUp())
	{
		StopActing();
		return;
	}

	UpdateTarget();
	UpdateWeapon();
	UpdateMovement();
}

void AWDBotController::StopActing()
{
	SetTriggerHeld(false);
	ClearFocus(EAIFocusPriority::Gameplay);
	StopMovement();
	Target = nullptr;
	bMoving = false;
	ReviveGoal = nullptr;
	AlertTime = -UE_BIG_NUMBER;
	DamagedTime = -UE_BIG_NUMBER;
	InvestigateGoal.Reset();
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
		// Downed enemies are no threat, so they come after any standing one nearby
		const double Score = FVector::DistSquared(Location, Enemy->GetActorLocation()) * (Enemy->IsDowned() ? 4.0 : 1.0);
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
	// Both hands are on the patient while reviving
	if (!Weapon || BotCharacter->GetReviveTarget())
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

void AWDBotController::UpdateMovement()
{
	if (UpdateRevive())
	{
		return;
	}

	// Holds still to shoot
	if (Target.IsValid())
	{
		if (bMoving)
		{
			StopMovement();
			bMoving = false;
		}
		return;
	}

	if (UpdateInvestigation())
	{
		return;
	}

	if (const APawn* Leader = GetLeaderToFollow())
	{
		const FVector LeaderLocation = Leader->GetActorLocation();
		const bool bGoalNearLeader = bMoving && FVector::Dist(MoveGoal, LeaderLocation) <= FollowDistance;
		if (FVector::Dist(GetPawn()->GetActorLocation(), LeaderLocation) <= FollowDistance)
		{
			if (bMoving && !bGoalNearLeader)
			{
				StopMovement();
				bMoving = false;
			}
		}
		else if (!bGoalNearLeader)
		{
			MoveNear(LeaderLocation, FollowRadius);
		}
		return;
	}

	const AWDGameState* GameState = GetWDGameState();
	const AWDControlZone* Zone = GameState ? GameState->GetActiveZone() : nullptr;
	if (Zone && !bMoving && GetWorld()->GetTimeSeconds() >= NextWanderTime)
	{
		MoveNear(Zone->GetActorLocation(), Zone->Radius * 0.8f);
	}
}

bool AWDBotController::UpdateInvestigation()
{
	if (!HasAlert())
	{
		if (InvestigateGoal.IsSet())
		{
			if (bMoving)
			{
				StopMovement();
				bMoving = false;
			}
			InvestigateGoal.Reset();
		}
		return false;
	}

	// Turns toward a noise farther off, or any alert while a player leads it, and carries on
	const bool bGoLook = !GetLeaderToFollow()
		&& (bAlertFromDamage || FVector::Dist(GetBotCharacter()->GetActorLocation(), AlertLocation) <= InvestigateDistance);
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

bool AWDBotController::IsUnderFire() const
{
	return GetWorld()->GetTimeSeconds() - DamagedTime <= UnderFireTime;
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

bool AWDBotController::UpdateRevive()
{
	AWDCharacter* BotCharacter = GetBotCharacter();
	const AWDCharacter* Enemy = Target.Get();
	const bool bThreatened = IsUnderFire() || (Enemy && FVector::Dist(BotCharacter->GetActorLocation(), Enemy->GetActorLocation()) <= ReviveAbortDistance);

	// Holds the revive; the character breaks it off itself if either side can no longer take part
	if (BotCharacter->GetReviveTarget())
	{
		if (bThreatened)
		{
			BotCharacter->StopReviving();
			return false;
		}
		return true;
	}

	// Fights an enemy close by first; one farther off does not keep a teammate on the ground
	const double Now = GetWorld()->GetTimeSeconds();
	AWDCharacter* Downed = !bThreatened && Now >= NextReviveSearchTime ? FindTeammateToRevive() : nullptr;
	if (!Downed)
	{
		if (ReviveGoal.IsValid() && bMoving)
		{
			StopMovement();
			bMoving = false;
		}
		ReviveGoal = nullptr;
		return false;
	}

	if (FVector::Dist(BotCharacter->GetActorLocation(), Downed->GetActorLocation()) < BotCharacter->GetReviveRange())
	{
		StopMovement();
		bMoving = false;
		ReviveGoal = nullptr;
		if (!BotCharacter->StartReviving(Downed))
		{
			NextReviveSearchTime = Now + WDBot::ReviveRetryDelay;
			return false;
		}
		return true;
	}

	if (ReviveGoal.Get() != Downed || !bMoving)
	{
		if (MoveToActor(Downed, BotCharacter->GetReviveRange() * 0.4f, /*bStopOnOverlap*/ true, true, /*bCanStrafe*/ false) != EPathFollowingRequestResult::RequestSuccessful)
		{
			// Out of reach on foot; looks again later rather than every think
			ReviveGoal = nullptr;
			bMoving = false;
			NextReviveSearchTime = Now + WDBot::ReviveRetryDelay;
			return false;
		}
		ReviveGoal = Downed;
		bMoving = true;
		MoveGoal = Downed->GetActorLocation();
	}
	return true;
}

AWDCharacter* AWDBotController::FindTeammateToRevive() const
{
	const AWDCharacter* BotCharacter = GetBotCharacter();
	const UWDDownedRegistry* Registry = GetWorld()->GetSubsystem<UWDDownedRegistry>();
	const FGenericTeamId Team = BotCharacter->GetGenericTeamId();
	if (!Registry || Team == FGenericTeamId::NoTeam)
	{
		return nullptr;
	}

	AWDCharacter* Best = nullptr;
	double BestDistance = ReviveSearchRadius;
	for (const TWeakObjectPtr<AWDCharacter>& Entry : Registry->GetDownedCharacters())
	{
		AWDCharacter* Candidate = Entry.Get();
		// Someone else already at work shows on the downed side
		if (!Candidate || Candidate == BotCharacter || !Candidate->IsDowned() || Candidate->IsDead()
			|| Candidate->GetDownedState().ReviveTime > 0.0 || Candidate->GetGenericTeamId() != Team)
		{
			continue;
		}
		const double Distance = FVector::Dist(BotCharacter->GetActorLocation(), Candidate->GetActorLocation());
		if (Distance <= BestDistance)
		{
			Best = Candidate;
			BestDistance = Distance;
		}
	}
	return Best;
}

AWDCharacter* AWDBotController::GetSquadLeaderCharacter() const
{
	const AWDPlayerState* WDPlayerState = GetPlayerState<AWDPlayerState>();
	const UWDSquadComponent* Squads = UWDSquadComponent::Get(this);
	const FWDSquad* Squad = Squads && WDPlayerState ? Squads->FindSquadOf(WDPlayerState) : nullptr;
	const AWDPlayerState* Leader = Squad ? Squad->GetLeader() : nullptr;
	if (!Leader || Leader == WDPlayerState)
	{
		return nullptr;
	}

	AWDCharacter* LeaderCharacter = Cast<AWDCharacter>(Leader->GetPawn());
	return LeaderCharacter && !LeaderCharacter->IsDead() ? LeaderCharacter : nullptr;
}

AWDCharacter* AWDBotController::GetLeaderToFollow() const
{
	AWDCharacter* Leader = GetSquadLeaderCharacter();
	const AWDPlayerState* LeaderState = Leader ? Leader->GetWDPlayerState() : nullptr;
	return LeaderState && !LeaderState->IsABot() ? Leader : nullptr;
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

void AWDBotController::MoveNear(const FVector& Location, float Radius)
{
	const UNavigationSystemV1* Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
	FNavLocation Point;
	if (Navigation && Navigation->GetRandomPointInNavigableRadius(Location, Radius, Point)
		&& MoveToLocation(Point.Location, 100.f, true, true, false, /*bCanStrafe*/ false) == EPathFollowingRequestResult::RequestSuccessful)
	{
		bMoving = true;
		MoveGoal = Point.Location;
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

	// Hurt, or heard gunfire or a blast. Its own and its team's are ignored; a source it cannot tell, like a
	// vehicle blowing up, is worth a look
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
	if (bDamage)
	{
		DamagedTime = GetWorld()->GetTimeSeconds();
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
	UpdateThinking();
}

void AWDBotController::HandleZoneChanged(AWDGameState* GameState)
{
	// Heads for the new zone now unless it follows its leader
	if (!GetLeaderToFollow() && bMoving)
	{
		StopMovement();
		bMoving = false;
	}
	NextWanderTime = 0.0;
}
