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
	// 엄폐: 이동마다 비교하는 지점 수, 엄폐해야 하는 높이와 엄폐물과의 거리, 그 위로 보여야 하는 거리
	constexpr int32 CoverSamples = 8;
	constexpr float CoverChestHeight = 70.f;
	constexpr float CoverEyeHeight = 160.f;
	constexpr float CoverReach = 250.f;
	constexpr float WatchReach = 800.f;
}

void AWDBotController::UpdateMovement()
{
	if (Target.IsValid())
	{
		UpdateCombatMovement();
		return;
	}
	SetCrouching(false);
	// 경계를 확인하러 갈 때만 걷는다(UpdateInvestigation)
	SetSlowWalking(false);

	// 구매 시간에는 가만히 있는다. 스폰 구역이 어차피 가둔다
	const AWDGameState* GameState = GetWDGameState();
	if (GameState && GameState->IsBuyPhase())
	{
		if (bMoving)
		{
			HaltMovement();
		}
		return;
	}
	// 물러나는 중이면 숨을 곳까지 간다
	if (bMoving && GetWorld()->GetTimeSeconds() < RetreatEndTime)
	{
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
		// 호위하는 소지자처럼 위치가 멀어지면 다시 출발한다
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
	// 설치나 해체 중에는 그 자리를 지킨다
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

	// 목표마다 한 번만 출발한다. 실패한 경로는 쉬는 시간이 지난 뒤 다시 시도한다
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
	// 봇 소지자는 이미 골랐다
	const AWDBotController* CarrierBot = Carrier ? Cast<AWDBotController>(Carrier->GetController()) : nullptr;
	if (CarrierBot && CarrierBot->ObjectiveSite.IsValid())
	{
		return CarrierBot->ObjectiveSite.Get();
	}

	// 아니면 폭탄이 가장 가까운 곳. 플레이어가 들고 있으면 그 위치, 떨어졌으면 떨어진 위치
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
		// 수비는 팀 순서대로 지점에 흩어진다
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

	// Entry와 Recon 요원이 먼저 가고, 나머지는 소지자가 있는 동안 함께한다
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

	// 엄폐가 가장 중요하고 그다음이 엄폐물 위 시야다. 나머지는 약간의 무작위로 정한다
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

	// 놓친 적이 다시 나올 곳을 겨누고 기다린다. 다쳤거나 재장전 중이면 찾으러 가지 않는다
	const double Now = GetWorld()->GetTimeSeconds();
	if (Now < HoldAngleEndTime || IsReloading() || GetHealthFraction(*GetBotCharacter()) < RetreatHealth)
	{
		if (bMoving)
		{
			HaltMovement();
		}
		InvestigateGoal.Reset();
		return true;
	}

	// 먼 소음은 몸만 돌리고 하던 일을 계속한다
	const float AlertDistance = FVector::Dist(GetBotCharacter()->GetActorLocation(), AlertLocation);
	if (!bAlertFromDamage && AlertDistance > InvestigateDistance)
	{
		return false;
	}
	SetSlowWalking(AlertDistance <= CautiousDistance);

	// 경계 위치마다 한 번만 출발한다. 닿을 수 없는 곳은 경계가 옮겨질 때까지 다시 시도하지 않는다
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

	// 이미 도착했거나 갈 길이 없다. 쉬는 시간 뒤 다시 시도한다
	bMoving = false;
	NextWanderTime = GetWorld()->GetTimeSeconds() + FMath::FRandRange(WanderPause.X, WanderPause.Y);
}
