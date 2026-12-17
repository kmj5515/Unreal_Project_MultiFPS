// Copyright Epic Games, Inc. All Rights Reserved.

#include "AI/WDBotController.h"
#include "AI/WDBotSquad.h"
#include "AI/WDNavBlocker.h"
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
	const FWDBotOrder* Order = GetOrder();
	if (Target.IsValid())
	{
		// 줍는 봇은 폭탄이 가까우면 싸우면서 줍는다. 아니면 폭탄이 떨어진 채 모두 교전만 하다 라운드가 끝난다
		const AWDGameState* CombatGameState = GetWDGameState();
		const AWDBomb* Bomb = CombatGameState ? CombatGameState->GetBomb() : nullptr;
		const bool bRetrieve = Order && Order->Role == EWDBotRole::Retriever && Bomb
			&& FVector::Dist(Bomb->GetActorLocation(), GetBotCharacter()->GetActorLocation()) <= RetrieveUnderFireDistance;
		if (bRetrieve)
		{
			SetCrouching(false);
			bStrafing = false;
		}
		if (!bRetrieve || !UpdateBombObjective())
		{
			UpdateCombatMovement();
		}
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
	// 물러나거나 끼인 곳에서 빠져나오는 중이면 거기까지 간다
	const double Now = GetWorld()->GetTimeSeconds();
	if (bMoving && (Now < RetreatEndTime || Now < UnstickEndTime))
	{
		return;
	}

	if (UpdateBombObjective())
	{
		return;
	}
	// 설치 뒤 자리는 소리가 나도 떠나지 않는다. 시선은 경계 쪽으로 돈다(UpdateTarget)
	if (Order && Order->Role == EWDBotRole::PostPlant)
	{
		MoveExactly(Order->Location, 30.f);
		return;
	}
	if (UpdateInvestigation())
	{
		return;
	}
	// 찍어 둔 수비 · 진입 대기 자리: 가까운 소리는 확인하러 갔다가(위) 다시 돌아온다. 자리 없이 맡은 봇은 그 둘레(GetPost)
	if (Order && (Order->Role == EWDBotRole::Hold || Order->Role == EWDBotRole::Stage) && Order->Radius <= 0.f)
	{
		MoveExactly(Order->Location, 30.f);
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
	{
		// 분대가 모이라고 했으면 진입 신호까지 지점에 가지 않는다
		const FWDBotOrder* Order = GetOrder();
		if (Bomb->GetCarrier() != BotCharacter || (Order && Order->Role == EWDBotRole::Stage))
		{
			return false;
		}
	}
		if (AWDBombSite::FindAt(GetWorld(), Location) && Bomb->StartAction(*BotCharacter))
		{
			// 사람처럼 폭탄을 꺼내 들고 설치한다(3인칭에서 총 대신 폭탄을 내려놓는 모습). 끊기면 UpdateWeapon이 총으로 되돌린다
			BotCharacter->GetEquipment()->EquipSlot(static_cast<int32>(EWDWeaponSlot::Bomb));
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
	{
		// 분대가 있으면 줍는 봇 하나만 간다. 나머지는 엄호(GetPost)
		const FWDBotOrder* Order = GetOrder();
		if (!bAttacker || (Order && Order->Role != EWDBotRole::Retriever))
		{
			return false;
		}
		FetchBomb(*Bomb);
		return true;
	}
	case EWDBombState::Planted:
	{
		const FWDBotOrder* Order = GetOrder();
		if (bAttacker || (Order && Order->Role != EWDBotRole::Defuser))
		{
			return false;
		}
		// 해체 범위(DefuseRange)는 넉넉하지만 무릎 꿇은 손이 폭탄에 닿으려면 바로 앞이어야 한다.
		// 더 다가갈 수 없을 때(이동이 끝남)만 범위 안 어디서든 시작
		constexpr float DefuseReach = 70.f;
		const bool bWithinReach = FVector::Dist2D(Location, Bomb->GetActorLocation()) <= DefuseReach;
		const bool bInRange = FVector::Dist(Location, Bomb->GetActorLocation()) <= Bomb->DefuseRange;
		if ((bWithinReach || (bInRange && !bMoving)) && Bomb->StartAction(*BotCharacter))
		{
			HaltMovement();
			return true;
		}
		Goal = Bomb->GetActorLocation();
		Radius = 50.f;
		break;
	}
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

bool AWDBotController::HasTarget() const
{
	return Target.IsValid();
}

AWDBombSite* AWDBotController::GetObjectiveSite() const
{
	return ObjectiveSite.Get();
}

void AWDBotController::SetObjectiveSite(AWDBombSite* Site)
{
	ObjectiveSite = Site;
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
	// 사람 소지자가 핑으로 부른 지점
	if (const UWDBotSquad* Squad = GetSquad())
	{
		if (AWDBombSite* Called = Squad->GetCalledSite())
		{
			return Called;
		}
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

	const FWDBotOrder* SquadOrder = GetOrder();
	if (SquadOrder && SquadOrder->Role != EWDBotRole::None && SquadOrder->Role != EWDBotRole::Retriever && SquadOrder->Role != EWDBotRole::Defuser)
	{
		OutLocation = SquadOrder->Location;
		OutRadius = SquadOrder->Radius;
		OutThreatFrom = SquadOrder->WatchFrom;
		if (const AActor* Followed = SquadOrder->Follow.Get())
		{
			// 호위하는 사람이 가는 쪽 앞에 선다. 서 있으면 그 둘레
			OutLocation = Followed->GetActorLocation() + Followed->GetVelocity().GetSafeNormal2D() * SquadOrder->Radius;
		}
		return true;
	}

	if (!WDGameState->IsAttacking(WDPlayerState->GetTeamIndex()))
	{
		// 수비는 팀 순서대로 지점에 흩어진다. 분대가 찍어 둔 자리를 줬으면 그리 간다(UpdateMovement)
		OutLocation = Sites[GetTeamOrder() % Sites.Num()]->GetActorLocation();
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
	// 사람 소지자는 분대가 정한 호위(Escort 역할, 위)만 붙고 나머지는 지점으로 먼저 간다
	const bool bHumanCarrier = Carrier && !Cast<AWDBotController>(Carrier->GetController());
	if (!bGoesAhead && !bHumanCarrier && Carrier && Carrier != BotCharacter && !Carrier->IsDead())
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

	// 놓친 적이 다시 나올 곳을 겨누고 기다린다. 재장전 중이거나, 다친 채 방금 맞았으면 찾으러 가지 않는다.
	// 다친 것만으로 기다리면 경계가 이어지는 동안(소리가 계속 나면 몇십 초) 제자리에 멈춰 있었다
	const double Now = GetWorld()->GetTimeSeconds();
	const bool bHurtUnderFire = bAlertFromDamage && Now - AlertTime <= UnderFireTime && GetHealthFraction(*GetBotCharacter()) < RetreatHealth;
	// 안 보이는 적(연막 너머 등)에게 다친 채 맞고 있으면 그 자리에서 버티지 않고 벽 뒤로 간다. 이미 벽 뒤면 아래처럼 겨누고 기다린다
	if (bHurtUnderFire && HideFromUnseen(AlertLocation + FVector(0.f, 0.f, AimHeight)))
	{
		InvestigateGoal.Reset();
		return true;
	}
	// 연막에 대고 쏘는 동안은 멈춰 있는다(움직이면 쏘지 않는다)
	if (Now < HoldAngleEndTime || IsReloading() || bHurtUnderFire || IsSuppressing())
	{
		if (bMoving)
		{
			HaltMovement();
		}
		InvestigateGoal.Reset();
		return true;
	}

	// 먼 소음은 몸만 돌리고 하던 일을 계속한다. 팀원이 알려 준 적도 자리를 지키는 봇은 몸만 돌린다(자리를 비우면 각이 빈다)
	const float AlertDistance = FVector::Dist(GetBotCharacter()->GetActorLocation(), AlertLocation);
	const FWDBotOrder* Order = bAlertShared ? GetOrder() : nullptr;
	const bool bKeepsSpot = Order && (Order->Role == EWDBotRole::Hold || Order->Role == EWDBotRole::PostPlant || Order->Role == EWDBotRole::Stage
		|| Order->Role == EWDBotRole::FollowPing);
	if ((!bAlertFromDamage && AlertDistance > InvestigateDistance) || bKeepsSpot)
	{
		return false;
	}
	SetSlowWalking(AlertDistance <= CautiousDistance);

	// 경계 위치마다 한 번만 출발한다. 닿을 수 없는 곳은 경계가 옮겨질 때까지 다시 시도하지 않는다
	if (!InvestigateGoal.IsSet() || FVector::Dist(InvestigateGoal.GetValue(), AlertLocation) > InvestigateRadius)
	{
		InvestigateGoal = AlertLocation;
		// 연막 속 소리는 연막 안으로 걸어 들어가지 않고 내 쪽 가장자리 앞에서 멈춰 그쪽을 겨눈다(나오는 적을 먼저 본다)
		const UWDSmokeSubsystem* Smoke = GetWorld()->GetSubsystem<UWDSmokeSubsystem>();
		const AWDSmokeProjectile* Cloud = Smoke ? Smoke->FindCloud(AlertLocation) : nullptr;
		const FVector Location = GetBotCharacter()->GetActorLocation();
		if (Cloud && !Smoke->FindCloud(Location))
		{
			const FVector Centre = Cloud->GetCloudCentre();
			FVector Edge = Centre + (Location - Centre).GetSafeNormal2D() * (Cloud->GetCloudRadius() + SmokeEdgeStandOff);
			Edge.Z = AlertLocation.Z;
			MoveNear(Edge, SmokeEdgeStandOff * 0.5f);
			UE_LOGF(LogMultiFPS, Verbose, "%ls checks smoke from its edge", *GetNameSafe(GetPlayerState<APlayerState>()));
		}
		else
		{
			MoveNear(AlertLocation, InvestigateRadius);
		}
	}
	return true;
}

void AWDBotController::MoveNear(const FVector& Location, float Radius, const TOptional<FVector>& ThreatFrom)
{
	const UNavigationSystemV1* Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
	FVector Spot = Location;
	bool bFound = ThreatFrom.IsSet() && PickCoverSpot(Location, Radius, ThreatFrom.GetValue(), Spot);
	if (!bFound)
	{
		FNavLocation Point;
		bFound = Navigation && Navigation->GetRandomPointInNavigableRadius(Location, Radius, Point);
		Spot = Point.Location;
	}
	EPathFollowingRequestResult::Type Result = bFound ? MoveToLocation(Spot, 100.f, true, true, false, /*bCanStrafe*/ false) : EPathFollowingRequestResult::Failed;
	if (Result == EPathFollowingRequestResult::Failed && StepToward(Location, Radius))
	{
		return;
	}
	bMovingInSteps = false;
	if (Result == EPathFollowingRequestResult::RequestSuccessful)
	{
		bMoving = true;
		MoveGoal = Spot;
		return;
	}

	// 이미 도착했으면 쉬었다 옮기고, 갈 길이 없으면 곧 다시 시도한다
	bMoving = false;
	NextWanderTime = GetWorld()->GetTimeSeconds() + (Result == EPathFollowingRequestResult::AlreadyAtGoal ? FMath::FRandRange(WanderPause.X, WanderPause.Y) : 1.0);
}

bool AWDBotController::StepToward(const FVector& Location, float Radius)
{
	const UNavigationSystemV1* Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
	if (!Navigation || !GetBotCharacter())
	{
		return false;
	}
	// 목표 주변이 아직 내비메시 밖(봇 주변 NavigationRadius에만 만들어짐)이면 경로가 없다. 그 방향으로
	// 내비메시가 있는 곳까지라도 간다. 가면서 내비메시가 따라 생긴다. 여기서 멈추면 봇이 몇 초씩 서 있었다
	const FVector From = GetBotCharacter()->GetActorLocation();
	const FVector Toward = Location - From;
	const float Reach = NavigationRadius * 0.7f;
	const FVector Step = Toward.Size2D() <= Reach ? Location : From + Toward.GetSafeNormal2D() * Reach;
	FNavLocation Projected;
	if (!Navigation->ProjectPointToNavigation(Step, Projected, FVector(Radius + 300.f, Radius + 300.f, 500.f))
		|| MoveToLocation(Projected.Location, 100.f, true, true, false, false) != EPathFollowingRequestResult::RequestSuccessful)
	{
		return false;
	}
	// 목표는 그대로 둬야 HeadFor · MoveExactly가 중간 지점을 다른 목표로 보고 판단마다 다시 출발하지 않는다
	bMoving = true;
	bMovingInSteps = true;
	MoveGoal = Location;
	return true;
}

int32 AWDBotController::GetTeamOrder() const
{
	const AWDGameState* WDGameState = GetWDGameState();
	const AWDPlayerState* WDPlayerState = GetPlayerState<AWDPlayerState>();
	int32 Order = 0;
	if (!WDGameState || !WDPlayerState)
	{
		return Order;
	}
	for (const APlayerState* Other : WDGameState->PlayerArray)
	{
		if (Other == WDPlayerState)
		{
			break;
		}
		const AWDPlayerState* Teammate = Cast<AWDPlayerState>(Other);
		Order += Teammate && Teammate->GetTeamIndex() == WDPlayerState->GetTeamIndex() ? 1 : 0;
	}
	return Order;
}

UWDBotSquad* AWDBotController::GetSquad() const
{
	const AWDPlayerState* WDPlayerState = GetPlayerState<AWDPlayerState>();
	AWDGameMode* GameMode = GetWorld()->GetAuthGameMode<AWDGameMode>();
	return GameMode && WDPlayerState ? GameMode->GetBotSquad(WDPlayerState->GetTeamIndex()) : nullptr;
}

const FWDBotOrder* AWDBotController::GetOrder() const
{
	const UWDBotSquad* Squad = GetSquad();
	return Squad ? Squad->GetOrder(*this) : nullptr;
}

void AWDBotController::MoveExactly(const FVector& Spot, float Acceptance, bool bDirect)
{
	const double Now = GetWorld()->GetTimeSeconds();
	const float Reached = ExactSettledSpot.IsSet() && FVector::Dist2D(ExactSettledSpot.GetValue(), Spot) <= 1.f ? 150.f : Acceptance;
	if (FVector::Dist2D(GetBotCharacter()->GetActorLocation(), Spot) <= Reached)
	{
		if (bMoving && FVector::Dist2D(MoveGoal, Spot) > Acceptance)
		{
			HaltMovement();
		}
		return;
	}
	if ((bMoving && FVector::Dist2D(MoveGoal, Spot) <= Acceptance) || (!bMoving && Now < NextExactMoveTime))
	{
		return;
	}
	// 교전 중이면 목표를 겨눈 채 옆걸음으로
	const EPathFollowingRequestResult::Type Result = MoveToLocation(Spot, Acceptance, /*bStopOnOverlap*/ false, !bDirect, false, /*bCanStrafe*/ Target.IsValid());
	bMoving = Result == EPathFollowingRequestResult::RequestSuccessful;
	MoveGoal = Spot;
	// 찍어 둔 자리는 아직 내비메시가 없는 먼 곳일 수 있다
	if (!bMoving && !bDirect && StepToward(Spot, 0.f))
	{
		return;
	}
	if (!bMoving)
	{
		UE_LOGF(LogMultiFPS, Verbose, "%ls can't move to %ls (%ls, result %d)", *GetNameSafe(GetPlayerState<APlayerState>()), *Spot.ToCompactString(),
			bDirect ? TEXT("direct") : TEXT("path"), static_cast<int32>(Result));
		NextExactMoveTime = Now + 1.0;
	}
}

void AWDBotController::FetchBomb(const AWDBomb& Bomb)
{
	// 폭탄은 바닥에 떨어져 있어 내비메시 위로 옮겨야 경로가 나온다. 바로 옆이면 경로 없이 곧장 밟는다
	// (내비메시 가장자리 · 소품 옆에 떨어지면 경로의 끝이 줍는 반경 밖일 수 있음)
	FVector Spot = Bomb.GetActorLocation();
	const FVector Location = GetBotCharacter()->GetActorLocation();
	const bool bDirect = FVector::Dist2D(Location, Spot) <= 150.f;
	FNavLocation Projected;
	const UNavigationSystemV1* Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
	if (!bDirect && Navigation && Navigation->ProjectPointToNavigation(Spot, Projected, FVector(200.f, 200.f, 300.f)))
	{
		Spot = Projected.Location;
	}
	// 폭탄은 가까이로는 안 되고 밟아야 줍는다
	ExactSettledSpot.Reset();
	MoveExactly(Spot, 10.f, bDirect);
}

void AWDBotController::CheckStuck()
{
	const double Now = GetWorld()->GetTimeSeconds();
	const FVector Location = GetBotCharacter()->GetActorLocation();
	// 교전 중 멈춰 쏘기와 일부러 서 있는 것은 끼임이 아니다
	if (!bMoving || Target.IsValid() || FVector::Dist(Location, StuckCheckLocation) > StuckDistance)
	{
		StuckCheckLocation = Location;
		StuckCheckTime = Now;
		return;
	}
	if (Now - StuckCheckTime < StuckTime)
	{
		return;
	}

	StuckCheckLocation = Location;
	StuckCheckTime = Now;
	// 목표 바로 앞에서 막혔으면(소품 위 · 다른 병사가 선 자리) 거기를 도착으로 친다. 빠져나오면 다시 같은 곳에 막힌다
	if (FVector::Dist2D(Location, MoveGoal) <= 150.f)
	{
		HaltMovement();
		ExactSettledSpot = MoveGoal;
		return;
	}
	const UNavigationSystemV1* Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
	FNavLocation Point;
	// 끼인 방향(가려던 쪽)이 아닌 곳으로
	const FVector Away = (Location - MoveGoal).GetSafeNormal2D();
	const FVector Probe = Location + (Away.IsNearlyZero() ? FMath::VRand().GetSafeNormal2D() : Away) * FMath::FRandRange(UnstickDistance.X, UnstickDistance.Y);
	const bool bFound = Navigation && Navigation->GetRandomPointInNavigableRadius(Probe, UnstickDistance.X, Point);

	// 가려던 경로의 다음 점. 다른 병사에 막힌 게 아니면 내비메시와 실제 충돌이 어긋난 곳이라 그 앞을 잠시 막아 다음 경로가 돌아가게 한다
	TOptional<FVector> NextPoint;
	const UPathFollowingComponent* PathFollowing = GetPathFollowingComponent();
	if (const FNavPathSharedPtr Path = PathFollowing ? PathFollowing->GetPath() : nullptr; Path.IsValid())
	{
		const int32 Next = static_cast<int32>(PathFollowing->GetNextPathIndex());
		if (Path->GetPathPoints().IsValidIndex(Next))
		{
			NextPoint = Path->GetPathPoints()[Next].Location;
		}
	}
	bool bPawnInTheWay = false;
	for (TActorIterator<AWDCharacter> It(GetWorld()); It && !bPawnInTheWay; ++It)
	{
		bPawnInTheWay = *It != GetBotCharacter() && !It->IsDead() && FVector::Dist(It->GetActorLocation(), Location) <= 150.f;
	}
	const AWDPlayerState* WDPlayerState = GetPlayerState<AWDPlayerState>();
	UE_LOGF(LogMultiFPS, Verbose, "%ls is stuck at %ls heading for %ls (goal %ls)%ls; %ls", WDPlayerState ? *WDPlayerState->GetPlayerName() : *GetName(),
		*Location.ToCompactString(), NextPoint.IsSet() ? *NextPoint->ToCompactString() : TEXT("?"), *MoveGoal.ToCompactString(),
		bPawnInTheWay ? TEXT(" behind someone") : TEXT(""), bFound ? TEXT("backing off") : TEXT("no spot to back off to"));
	if (NextPoint.IsSet() && !bPawnInTheWay)
	{
		const FVector Ahead = (NextPoint.GetValue() - Location).GetSafeNormal2D();
		AWDNavBlocker::Place(*GetWorld(), Location + Ahead * StuckBlockerRadius * 2.f, StuckBlockerRadius, StuckBlockerTime);
	}
	HaltMovement();
	if (bFound && MoveToLocation(Point.Location, 50.f, true, true, false, false) == EPathFollowingRequestResult::RequestSuccessful)
	{
		bMoving = true;
		MoveGoal = Point.Location;
		UnstickEndTime = Now + UnstickTime;
	}
}
