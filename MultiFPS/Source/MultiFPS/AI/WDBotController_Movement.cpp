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
	// Cover: spots weighed per move, the height it needs covering at and how near the cover, and how far it must see over it
	constexpr int32 CoverSamples = 8;
	constexpr float CoverChestHeight = 70.f;
	constexpr float CoverEyeHeight = 160.f;
	constexpr float CoverReach = 250.f;
	constexpr float WatchReach = 800.f;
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
