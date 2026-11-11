// Copyright Epic Games, Inc. All Rights Reserved.

#include "AI/WDBotSquad.h"
#include "AI/WDBotController.h"
#include "Character/WDCharacter.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Game/WDBomb.h"
#include "Game/WDBombSite.h"
#include "Game/WDGameMode.h"
#include "Game/WDGameState.h"
#include "GameFramework/PlayerStart.h"
#include "NavigationPath.h"
#include "NavigationSystem.h"
#include "Player/WDPlayerState.h"
#include "MultiFPS.h"

namespace WDBotSquad
{
	// cm. 자리에서 폭탄을 보는 눈높이와 폭탄의 겨눌 높이, 엄폐를 재는 가슴 높이 · 거리
	constexpr float EyeHeight = 150.f;
	constexpr float BombHeight = 20.f;
	constexpr float ChestHeight = 70.f;
	constexpr float CoverReach = 250.f;
	// 두 자리가 폭탄을 중심으로 이 각도(도) 이상 벌어지면 서로 다른 각으로 본다
	constexpr float SpreadAngle = 50.f;
}

void UWDBotSquad::Init(AWDGameMode& InGameMode, AWDGameState& InGameState, int32 InTeam)
{
	GameMode = &InGameMode;
	GameState = &InGameState;
	Team = InTeam;
	BombChangedHandle = InGameState.OnBombChanged.AddUObject(this, &ThisClass::HandleGameStateChanged);
	PhaseChangedHandle = InGameState.OnPhaseChanged.AddUObject(this, &ThisClass::HandleGameStateChanged);
	// 라운드 도중 처음 만들어졌으면 지금 상태로 바로 나눈다
	Reassign();
}

void UWDBotSquad::BeginDestroy()
{
	if (AWDGameState* OldGameState = GameState.Get())
	{
		OldGameState->OnBombChanged.Remove(BombChangedHandle);
		OldGameState->OnPhaseChanged.Remove(PhaseChangedHandle);
	}
	Super::BeginDestroy();
}

const FWDBotOrder* UWDBotSquad::GetOrder(const AWDBotController& Bot) const
{
	return Orders.Find(&Bot);
}

void UWDBotSquad::HandleMemberDied()
{
	// 역할을 가진 봇이 죽었으면 그 역할만 다른 봇에게. 설치 뒤 자리는 그대로 둔다(남은 봇은 자기 자리를 지킴)
	bool bLostKeyRole = false;
	for (const TPair<TWeakObjectPtr<const AWDBotController>, FWDBotOrder>& Entry : Orders)
	{
		const AWDBotController* Bot = Entry.Key.Get();
		const AWDCharacter* BotCharacter = Bot ? Bot->GetBotCharacter() : nullptr;
		bLostKeyRole |= (Entry.Value.Role == EWDBotRole::Retriever || Entry.Value.Role == EWDBotRole::Defuser) && (!BotCharacter || BotCharacter->IsDead());
	}
	if (bLostKeyRole)
	{
		AssignedBombState = 0xFF;
		Reassign();
	}
}

void UWDBotSquad::HandleGameStateChanged(AWDGameState* ChangedGameState)
{
	Reassign();
}

TArray<AWDBotController*> UWDBotSquad::GetLivingMembers() const
{
	TArray<AWDBotController*> Members;
	if (const AWDGameMode* Mode = GameMode.Get())
	{
		for (AWDBotController* Bot : Mode->GetBots())
		{
			const AWDPlayerState* BotState = Bot ? Bot->GetPlayerState<AWDPlayerState>() : nullptr;
			const AWDCharacter* BotCharacter = Bot ? Bot->GetBotCharacter() : nullptr;
			if (BotState && BotState->GetTeamIndex() == Team && BotCharacter && !BotCharacter->IsDead())
			{
				Members.Add(Bot);
			}
		}
	}
	return Members;
}

void UWDBotSquad::Reassign()
{
	const AWDGameState* WDGameState = GameState.Get();
	const AWDBomb* Bomb = WDGameState ? WDGameState->GetBomb() : nullptr;
	const bool bCombat = WDGameState && WDGameState->IsMatchInProgress() && WDGameState->GetRound().Phase == EWDRoundPhase::Combat;
	const uint8 BombState = Bomb && bCombat ? static_cast<uint8>(Bomb->GetState()) : 0xFF;

	// 폭탄을 주운 순간: 걸린 시간을 남긴다(봇 판단 확인용)
	if (DropTime >= 0.0 && BombState != static_cast<uint8>(EWDBombState::Dropped))
	{
		if (BombState == static_cast<uint8>(EWDBombState::Carried) && Bomb->GetCarrier())
		{
			const AWDPlayerState* CarrierState = Bomb->GetCarrier()->GetWDPlayerState();
			UE_LOGF(LogMultiFPS, Log, "Squad %d: bomb picked up by %ls %.1f s after the drop", Team,
				CarrierState ? *CarrierState->GetPlayerName() : TEXT("?"), GetWorld()->GetTimeSeconds() - DropTime);
		}
		DropTime = -1.0;
	}
	if (BombState == AssignedBombState)
	{
		return;
	}
	AssignedBombState = BombState;
	Orders.Reset();
	if (BombState == 0xFF)
	{
		return;
	}

	const bool bAttacking = WDGameState->IsAttacking(Team);
	TArray<AWDBotController*> Members = GetLivingMembers();
	if (Members.IsEmpty())
	{
		return;
	}
	if (Bomb->GetState() == EWDBombState::Dropped && bAttacking)
	{
		if (DropTime < 0.0)
		{
			DropTime = GetWorld()->GetTimeSeconds();
		}
		AssignDropped(*Bomb, Members);
	}
	else if (Bomb->GetState() == EWDBombState::Planted)
	{
		if (bAttacking)
		{
			AssignPostPlant(*Bomb, Members);
		}
		else
		{
			AssignRetake(*Bomb, Members);
		}
	}
}

AWDBotController* UWDBotSquad::PopNearest(TArray<AWDBotController*>& Members, const FVector& Location)
{
	int32 Best = INDEX_NONE;
	double BestDistance = TNumericLimits<double>::Max();
	for (int32 Index = 0; Index < Members.Num(); ++Index)
	{
		const double Distance = FVector::DistSquared(Members[Index]->GetBotCharacter()->GetActorLocation(), Location);
		if (Distance < BestDistance)
		{
			BestDistance = Distance;
			Best = Index;
		}
	}
	return Best == INDEX_NONE ? nullptr : Members[Best];
}

void UWDBotSquad::AssignDropped(const AWDBomb& Bomb, const TArray<AWDBotController*>& Members)
{
	TArray<AWDBotController*> Others = Members;
	const FVector BombLocation = Bomb.GetActorLocation();
	AWDBotController* Retriever = PopNearest(Others, BombLocation);
	Others.Remove(Retriever);

	FWDBotOrder Fetch;
	Fetch.Role = EWDBotRole::Retriever;
	Fetch.Location = BombLocation;
	Orders.Add(Retriever, Fetch);
	LogOrder(*Retriever, Fetch, TEXT("retrieves the dropped bomb"));

	// 나머지는 폭탄 주변에서 수비가 올 쪽을 본다
	const TArray<FVector> Approaches = FindApproaches(BombLocation, AWDGameState::DefenseStartTag);
	for (int32 Index = 0; Index < Others.Num(); ++Index)
	{
		FWDBotOrder Cover;
		Cover.Role = EWDBotRole::Escort;
		Cover.Location = BombLocation;
		Cover.Radius = CoverRadius;
		if (!Approaches.IsEmpty())
		{
			Cover.WatchFrom = Approaches[Index % Approaches.Num()];
		}
		Orders.Add(Others[Index], Cover);
	}
}

void UWDBotSquad::AssignRetake(const AWDBomb& Bomb, const TArray<AWDBotController*>& Members)
{
	TArray<AWDBotController*> Others = Members;
	const FVector BombLocation = Bomb.GetActorLocation();
	AWDBotController* Defuser = PopNearest(Others, BombLocation);
	Others.Remove(Defuser);

	FWDBotOrder Defuse;
	Defuse.Role = EWDBotRole::Defuser;
	Defuse.Location = BombLocation;
	Orders.Add(Defuser, Defuse);
	LogOrder(*Defuser, Defuse, TEXT("defuses"));

	// 엄호는 폭탄 근처에서 폭탄 쪽(그 주변을 지키는 공격)을 본다
	for (AWDBotController* Other : Others)
	{
		FWDBotOrder Cover;
		Cover.Role = EWDBotRole::DefuseCover;
		Cover.Location = BombLocation;
		Cover.Radius = CoverRadius;
		Cover.WatchFrom = BombLocation;
		Orders.Add(Other, Cover);
	}
}

void UWDBotSquad::AssignPostPlant(const AWDBomb& Bomb, const TArray<AWDBotController*>& Members)
{
	const UWorld* World = GetWorld();
	const UNavigationSystemV1* Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(World);
	const FVector BombLocation = Bomb.GetActorLocation();
	const FVector BombAim = BombLocation + FVector(0.f, 0.f, WDBotSquad::BombHeight);
	TArray<FVector> Approaches = FindApproaches(BombLocation, AWDGameState::DefenseStartTag);
	if (!Navigation || Approaches.IsEmpty())
	{
		return;
	}

	FCollisionQueryParams Params(SCENE_QUERY_STAT(BotPostPlant), false, &Bomb);
	for (const AWDBotController* Member : Members)
	{
		Params.AddIgnoredActor(Member->GetPawn());
	}
	const FCollisionObjectQueryParams Geometry(FCollisionObjectQueryParams::InitType::AllStaticObjects);

	// 후보: 폭탄이 보이는(해체하는 적을 쏠 수 있는) 내비 지점
	struct FCandidate
	{
		FVector Location;
		float Angle;
	};
	TArray<FCandidate> Candidates;
	for (int32 Sample = 0; Sample < PostPlantSamples; ++Sample)
	{
		FNavLocation Point;
		if (!Navigation->GetRandomPointInNavigableRadius(BombLocation, PostPlantRadius, Point)
			|| FVector::Dist2D(Point.Location, BombLocation) < PostPlantMinDistance)
		{
			continue;
		}
		FHitResult Hit;
		if (!World->LineTraceSingleByObjectType(Hit, Point.Location + FVector(0.f, 0.f, WDBotSquad::EyeHeight), BombAim, Geometry, Params))
		{
			const FVector Offset = Point.Location - BombLocation;
			Candidates.Add({ Point.Location, static_cast<float>(FMath::RadiansToDegrees(FMath::Atan2(Offset.Y, Offset.X))) });
		}
	}
	if (Candidates.IsEmpty())
	{
		UE_LOGF(LogMultiFPS, Log, "Squad %d: no spot sees the planted bomb; guarding around it", Team);
		return;
	}

	// 봇마다 입구 하나를 맡겨 돌아가며 나누고, 그 입구에서 가려지면서 이미 고른 자리와 다른 각도인 자리를 고른다
	TArray<float> TakenAngles;
	TArray<AWDBotController*> Others = Members;
	for (int32 Index = 0; !Others.IsEmpty(); ++Index)
	{
		const FVector& Watch = Approaches[Index % Approaches.Num()];
		int32 Best = INDEX_NONE;
		float BestScore = -1.f;
		for (int32 CandidateIndex = 0; CandidateIndex < Candidates.Num(); ++CandidateIndex)
		{
			const FCandidate& Candidate = Candidates[CandidateIndex];
			const FVector Chest = Candidate.Location + FVector(0.f, 0.f, WDBotSquad::ChestHeight);
			FHitResult Hit;
			const bool bCovered = World->LineTraceSingleByObjectType(Hit, Chest, Chest + (Watch - Candidate.Location).GetSafeNormal2D() * WDBotSquad::CoverReach, Geometry, Params);
			float MinAngle = 180.f;
			for (const float Taken : TakenAngles)
			{
				MinAngle = FMath::Min(MinAngle, FMath::Abs(FMath::FindDeltaAngleDegrees(Taken, Candidate.Angle)));
			}
			// 각도가 벌어진 것이 가장 중요하고, 그다음이 엄폐, 입구에서 너무 가깝지 않은 것
			const float Score = FMath::Min(MinAngle, WDBotSquad::SpreadAngle) / WDBotSquad::SpreadAngle * 2.f + (bCovered ? 1.f : 0.f)
				+ FMath::Clamp(FVector::Dist2D(Candidate.Location, Watch) / ApproachDistance, 0.f, 1.f) * 0.5f;
			if (Score > BestScore)
			{
				BestScore = Score;
				Best = CandidateIndex;
			}
		}
		// 각자 맡은 입구에 가까운 봇이 그 자리로
		const FCandidate Chosen = Candidates[Best];
		Candidates.RemoveAtSwap(Best);
		TakenAngles.Add(Chosen.Angle);
		AWDBotController* Bot = PopNearest(Others, Chosen.Location);
		Others.Remove(Bot);

		FWDBotOrder Hold;
		Hold.Role = EWDBotRole::PostPlant;
		Hold.Location = Chosen.Location;
		Hold.WatchFrom = Watch;
		Orders.Add(Bot, Hold);
		LogOrder(*Bot, Hold, TEXT("holds post-plant"));
		if (Candidates.IsEmpty())
		{
			break;
		}
	}
}

TArray<FVector> UWDBotSquad::FindApproaches(const FVector& BombLocation, FName EnemyStartTag) const
{
	UWorld* World = GetWorld();
	// 출발점: 적 스폰들의 중심과, 폭탄이 없는 다른 지점들(그쪽을 지키던 적이 돌아온다)
	TArray<FVector> Sources;
	FVector StartSum = FVector::ZeroVector;
	int32 StartCount = 0;
	for (TActorIterator<APlayerStart> It(World); It; ++It)
	{
		if (It->PlayerStartTag == EnemyStartTag)
		{
			StartSum += It->GetActorLocation();
			++StartCount;
		}
	}
	if (StartCount > 0)
	{
		Sources.Add(StartSum / StartCount);
	}
	for (const AWDBombSite* Site : AWDBombSite::GetAll(World))
	{
		if (!Site->Contains(BombLocation))
		{
			Sources.Add(Site->GetActorLocation());
		}
	}

	// 폭탄에서 출발점 쪽으로 경로를 낸다. 내비메시는 봇 주변에만 있어 먼 출발점까지는 끊기지만(부분 경로) 폭탄 근처 방향은 맞다
	TArray<FVector> Approaches;
	for (const FVector& Source : Sources)
	{
		FVector Entry = BombLocation + (Source - BombLocation).GetSafeNormal2D() * ApproachDistance;
		const UNavigationPath* Path = UNavigationSystemV1::FindPathToLocationSynchronously(World, BombLocation, Source);
		if (Path && Path->IsValid() && Path->PathPoints.Num() > 1)
		{
			float Walked = 0.f;
			for (int32 Index = 1; Index < Path->PathPoints.Num(); ++Index)
			{
				const FVector& From = Path->PathPoints[Index - 1];
				const FVector& To = Path->PathPoints[Index];
				const float Step = FVector::Dist(From, To);
				Entry = To;
				if (Walked + Step >= ApproachDistance)
				{
					Entry = From + (To - From) * ((ApproachDistance - Walked) / FMath::Max(Step, 1.f));
					break;
				}
				Walked += Step;
			}
		}
		// 두 출발점이 같은 입구로 들어오면 하나만
		if (!Approaches.ContainsByPredicate([&Entry](const FVector& Other) { return FVector::Dist2D(Other, Entry) < 400.f; }))
		{
			Approaches.Add(Entry);
		}
	}
	return Approaches;
}

void UWDBotSquad::LogOrder(const AWDBotController& Bot, const FWDBotOrder& Order, const TCHAR* What) const
{
	const AWDPlayerState* BotState = Bot.GetPlayerState<AWDPlayerState>();
	const AWDCharacter* BotCharacter = Bot.GetBotCharacter();
	UE_LOGF(LogMultiFPS, Log, "Squad %d: %ls %ls at %ls (%.0f m away)%ls", Team, BotState ? *BotState->GetPlayerName() : *Bot.GetName(), What,
		*Order.Location.ToCompactString(), BotCharacter ? FVector::Dist(BotCharacter->GetActorLocation(), Order.Location) / 100.f : 0.f,
		Order.WatchFrom.IsSet() ? *FString::Printf(TEXT(", watching %ls"), *Order.WatchFrom->ToCompactString()) : TEXT(""));
}
