// Copyright Epic Games, Inc. All Rights Reserved.

#include "AI/WDBotSquad.h"
#include "AI/WDBotController.h"
#include "AI/WDTacticalSpot.h"
#include "Character/WDCharacter.h"
#include "Comms/WDPingSubsystem.h"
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
#include "ProfilingDebugging/CsvProfiler.h"

// AWDBotController.cpp에 정의
CSV_DECLARE_CATEGORY_EXTERN(WDBots);

namespace WDBotSquad
{
	// cm. 자리에서 폭탄을 보는 눈높이와 폭탄의 겨눌 높이, 엄폐를 재는 가슴 높이 · 거리
	constexpr float EyeHeight = 150.f;
	constexpr float BombHeight = 20.f;
	constexpr float ChestHeight = 70.f;
	constexpr float CoverReach = 250.f;
	// 두 자리가 폭탄을 중심으로 이 각도(도) 이상 벌어지면 서로 다른 각으로 본다
	constexpr float SpreadAngle = 50.f;
	// cm. 찍은 자리를 내비메시로 내릴 때 찾는 범위. 바닥에서 조금 떠 있거나 벽에 붙은 정도는 받아 준다
	const FVector SpotProjectExtent(80.f, 80.f, 200.f);
}

void UWDBotSquad::Init(AWDGameMode& InGameMode, AWDGameState& InGameState, int32 InTeam)
{
	GameMode = &InGameMode;
	GameState = &InGameState;
	Team = InTeam;
	BombChangedHandle = InGameState.OnBombChanged.AddUObject(this, &ThisClass::HandleGameStateChanged);
	PhaseChangedHandle = InGameState.OnPhaseChanged.AddUObject(this, &ThisClass::HandleGameStateChanged);
	if (UWDPingSubsystem* Pings = GetWorld()->GetSubsystem<UWDPingSubsystem>())
	{
		PingHandle = Pings->OnPlayerPinged.AddUObject(this, &ThisClass::HandlePlayerPinged);
	}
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
	const UWorld* World = GetWorld();
	if (UWDPingSubsystem* Pings = World ? World->GetSubsystem<UWDPingSubsystem>() : nullptr)
	{
		Pings->OnPlayerPinged.Remove(PingHandle);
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
	// 페이크 간 봇이 죽었으면 그쪽에서 적과 마주친 것이다
	for (const TWeakObjectPtr<const AWDBotController>& Faker : Fakers)
	{
		const AWDCharacter* FakerCharacter = Faker.IsValid() ? Faker->GetBotCharacter() : nullptr;
		if (FakeContactTime < 0.0 && (!FakerCharacter || FakerCharacter->IsDead()))
		{
			FakeContactTime = GetWorld()->GetTimeSeconds();
		}
	}
	if (bLostKeyRole)
	{
		AssignedPlan = EWDSquadPlan::Unassigned;
		Reassign();
	}
}

void UWDBotSquad::HandleGameStateChanged(AWDGameState* ChangedGameState)
{
	if (ChangedGameState && ChangedGameState->GetRound().Phase != EWDRoundPhase::Combat)
	{
		ResetRound();
	}
	Reassign();
}

void UWDBotSquad::ResetRound()
{
	Sightings.Reset();
	HoldSites.Reset();
	bRotated = false;
	bRerouted = false;
	AttackStyle = EWDAttackStyle::Undecided;
	AttackSite.Reset();
	FakeSite.Reset();
	Fakers.Reset();
	bAttackGo = false;
	FakeContactTime = -1.0;
	GetWorld()->GetTimerManager().ClearTimer(StageTimer);
	GetWorld()->GetTimerManager().ClearTimer(PingTimer);
	PingFollows.Reset();
	CalledSite.Reset();
}

void UWDBotSquad::ChooseAttack(const AWDBomb& Bomb, const TArray<AWDBotController*>& Members)
{
	const UWorld* World = GetWorld();
	const TArray<AWDBombSite*> Sites = AWDBombSite::GetAll(World);
	const AWDCharacter* Carrier = Bomb.GetCarrier();
	AWDBotController* CarrierBot = Carrier ? Cast<AWDBotController>(Carrier->GetController()) : nullptr;
	AttackStyle = EWDAttackStyle::Rush;
	bAttackGo = true;
	// 사람이 든 폭탄은 사람이 이끈다. 전술 없는 난이도는 늘 바로 간다
	if (Sites.IsEmpty() || !CarrierBot || !HasTeamTactics())
	{
		return;
	}
	AWDBombSite* Site = Sites[FMath::RandRange(0, Sites.Num() - 1)];
	AttackSite = Site;
	CarrierBot->SetObjectiveSite(Site);

	// 진입 대기 자리가 없는 지점은 모였다 들어가지 않는다
	const bool bCanStage = !GetSpots(EWDTacticalSpotKind::Stage, Site).IsEmpty();
	const bool bCanFake = bCanStage && Sites.Num() > 1 && Members.Num() >= MinFakeTeam;
	const float RushWeight = AttackStyleWeights.IsValidIndex(0) ? AttackStyleWeights[0] : 1.f;
	const float ExecuteWeight = bCanStage && AttackStyleWeights.IsValidIndex(1) ? AttackStyleWeights[1] : 0.f;
	const float FakeWeight = bCanFake && AttackStyleWeights.IsValidIndex(2) ? AttackStyleWeights[2] : 0.f;
	const float Roll = FMath::FRand() * (RushWeight + ExecuteWeight + FakeWeight);
	AttackStyle = Roll < RushWeight ? EWDAttackStyle::Rush : Roll < RushWeight + ExecuteWeight ? EWDAttackStyle::Execute : EWDAttackStyle::Fake;
	if (AttackStyle == EWDAttackStyle::Fake)
	{
		TArray<AWDBombSite*> Others = Sites;
		Others.Remove(Site);
		FakeSite = Others[FMath::RandRange(0, Others.Num() - 1)];
	}
	bAttackGo = AttackStyle == EWDAttackStyle::Rush;
	UE_LOGF(LogMultiFPS, Log, "Squad %d attacks %ls: %ls%ls", Team, *Site->GetName(),
		AttackStyle == EWDAttackStyle::Rush ? TEXT("rush") : AttackStyle == EWDAttackStyle::Execute ? TEXT("execute") : TEXT("fake from "),
		FakeSite.IsValid() ? *FakeSite->GetName() : TEXT(""));
}

TArray<UWDBotSquad::FWDPlacedSpot> UWDBotSquad::GetSpots(EWDTacticalSpotKind Kind, const AWDBombSite* Site) const
{
	const UWorld* World = GetWorld();
	const UNavigationSystemV1* Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(World);
	TArray<TPair<float, FWDPlacedSpot>> Ranked;
	for (const AWDTacticalSpot* Spot : AWDTacticalSpot::GetAll(World, Kind, Site))
	{
		// 찍은 자리가 소품 안이나 턱 위면 경로가 없어 봇이 그 앞에서 계속 실패한다. 내비메시로 내려 쓰고, 못 내리면 빼고 알린다
		FNavLocation Projected;
		if (!Navigation || !Navigation->ProjectPointToNavigation(Spot->GetActorLocation(), Projected, WDBotSquad::SpotProjectExtent))
		{
			if (!WarnedSpots.Contains(Spot))
			{
				WarnedSpots.Add(Spot);
				UE_LOGF(LogMultiFPS, Warning, "Tactical spot %ls at %ls is off the navigation mesh; bots skip it (move it in the level)",
					*Spot->GetActorNameOrLabel(), *Spot->GetActorLocation().ToCompactString());
			}
			continue;
		}
		// 같은 우선순위는 라운드마다 섞어 사람이 자리를 외우기 어렵게
		FWDPlacedSpot Placed;
		Placed.Location = Projected.Location;
		Placed.Watch = Spot->GetWatchPoint();
		Placed.Priority = Spot->Priority;
		Ranked.Emplace(Spot->Priority + FMath::FRand() * 0.5f, Placed);
	}
	Ranked.Sort([](const TPair<float, FWDPlacedSpot>& A, const TPair<float, FWDPlacedSpot>& B) { return A.Key > B.Key; });
	TArray<FWDPlacedSpot> Spots;
	for (const TPair<float, FWDPlacedSpot>& Entry : Ranked)
	{
		Spots.Add(Entry.Value);
	}
	return Spots;
}

void UWDBotSquad::AssignStage(const TArray<AWDBotController*>& Members)
{
	UWorld* World = GetWorld();
	const AWDBombSite* Site = AttackSite.Get();
	const TArray<FWDPlacedSpot> Spots = Site ? GetSpots(EWDTacticalSpotKind::Stage, Site) : TArray<FWDPlacedSpot>();
	if (Spots.IsEmpty())
	{
		Go(TEXT("no place to gather"));
		return;
	}

	const AWDGameState* WDGameState = GameState.Get();
	const AWDBomb* Bomb = WDGameState ? WDGameState->GetBomb() : nullptr;
	const AWDCharacter* Carrier = Bomb ? Bomb->GetCarrier() : nullptr;
	TArray<AWDBotController*> Waiting = Members;

	// 페이크: 폭탄 든 봇 말고 그 지점에 가까운 봇들이 먼저 들어간다
	if (const AWDBombSite* Decoy = AttackStyle == EWDAttackStyle::Fake ? FakeSite.Get() : nullptr)
	{
		if (Fakers.IsEmpty())
		{
			TArray<AWDBotController*> Candidates = Members.FilterByPredicate([Carrier](const AWDBotController* Member) { return Member->GetBotCharacter() != Carrier; });
			for (int32 Count = 0; Count < FakeCount && !Candidates.IsEmpty(); ++Count)
			{
				AWDBotController* Faker = PopNearest(Candidates, Decoy->GetActorLocation());
				Candidates.Remove(Faker);
				Fakers.Add(Faker);
			}
		}
		for (AWDBotController* Member : Members)
		{
			if (Fakers.Contains(Member))
			{
				FWDBotOrder Feint;
				Feint.Role = EWDBotRole::Fake;
				Feint.Location = Decoy->GetActorLocation();
				Feint.Radius = CoverRadius;
				Orders.Add(Member, Feint);
				Waiting.Remove(Member);
				LogOrder(*Member, Feint, TEXT("fakes"));
			}
		}
	}

	// 폭탄 든 봇이 가장 앞선 자리. 자리보다 봇이 많으면 앞 자리 둘레에 선다
	Waiting.Sort([Carrier](const AWDBotController& A, const AWDBotController& B) { return A.GetBotCharacter() == Carrier && B.GetBotCharacter() != Carrier; });
	for (int32 Index = 0; Index < Waiting.Num(); ++Index)
	{
		const FWDPlacedSpot& Spot = Spots[Index % Spots.Num()];
		FWDBotOrder Gather;
		Gather.Role = EWDBotRole::Stage;
		Gather.Location = Spot.Location;
		Gather.Radius = Index < Spots.Num() ? 0.f : StageArriveDistance;
		Gather.WatchFrom = Spot.Watch;
		Orders.Add(Waiting[Index], Gather);
		LogOrder(*Waiting[Index], Gather, TEXT("gathers"));
	}

	StageStartTime = World->GetTimeSeconds();
	FirstArrivalTime = -1.0;
	AllArrivedTime = -1.0;
	World->GetTimerManager().SetTimer(StageTimer, this, &ThisClass::CheckStage, StageCheckInterval, true);
}

void UWDBotSquad::CheckStage()
{
	CSV_SCOPED_TIMING_STAT(WDBots, SquadStage);
	UWorld* World = GetWorld();
	const AWDGameState* WDGameState = GameState.Get();
	if (AssignedPlan != EWDSquadPlan::Stage || bAttackGo || !WDGameState)
	{
		World->GetTimerManager().ClearTimer(StageTimer);
		return;
	}
	const double Now = World->GetTimeSeconds();
	int32 Waiting = 0;
	int32 Arrived = 0;
	bool bFighting = false;
	for (const TPair<TWeakObjectPtr<const AWDBotController>, FWDBotOrder>& Entry : Orders)
	{
		const AWDBotController* Bot = Entry.Key.Get();
		const AWDCharacter* BotCharacter = Bot ? Bot->GetBotCharacter() : nullptr;
		if (Entry.Value.Role != EWDBotRole::Stage || !BotCharacter || BotCharacter->IsDead())
		{
			continue;
		}
		++Waiting;
		const bool bArrived = FVector::Dist2D(BotCharacter->GetActorLocation(), Entry.Value.Location) <= Entry.Value.Radius + StageArriveDistance;
		Arrived += bArrived ? 1 : 0;
		// 모이러 가는 길의 교전(소리를 듣고 나온 수비)은 그 봇만 싸운다. 모인 자리가 들켰을 때만 기다리지 않고 들어간다
		bFighting |= bArrived && Bot->HasTarget();
	}
	if (Arrived > 0 && FirstArrivalTime < 0.0)
	{
		FirstArrivalTime = Now;
	}
	if (Waiting > 0 && Arrived == Waiting && AllArrivedTime < 0.0)
	{
		AllArrivedTime = Now;
	}

	// 다 모였으면 잠깐 뒤, 아니면 첫 도착에서 StageWaitTime 뒤
	const double ReadyTime = AllArrivedTime >= 0.0 ? AllArrivedTime + StageSettleTime : FirstArrivalTime >= 0.0 ? FirstArrivalTime + StageWaitTime : -1.0;
	if (Waiting == 0)
	{
		Go(TEXT("nobody left waiting"));
	}
	else if (WDGameState->GetPhaseTimeRemaining() <= GoTimeLeft)
	{
		Go(TEXT("running out of time"));
	}
	else if (bFighting)
	{
		Go(TEXT("found while waiting"));
	}
	else if (Now - StageStartTime >= StageMaxTime)
	{
		Go(TEXT("could not gather"));
	}
	else if (ReadyTime >= 0.0 && Now >= ReadyTime)
	{
		if (AttackStyle != EWDAttackStyle::Fake)
		{
			Go(AllArrivedTime >= 0.0 ? TEXT("everyone is in place") : TEXT("waited long enough"));
		}
		else if (FakeContactTime >= 0.0 ? Now >= FakeContactTime + FakeFollowTime : Now >= ReadyTime + FakeWaitTime)
		{
			Go(FakeContactTime >= 0.0 ? TEXT("the fake drew them") : TEXT("the fake drew nobody"));
		}
	}
}

void UWDBotSquad::Go(const TCHAR* Reason)
{
	UWorld* World = GetWorld();
	World->GetTimerManager().ClearTimer(StageTimer);
	bAttackGo = true;
	UE_LOGF(LogMultiFPS, Log, "Squad %d: go into %ls, %ls (%.1f s after gathering started)", Team, AttackSite.IsValid() ? *AttackSite->GetName() : TEXT("?"),
		Reason, StageStartTime >= 0.0 ? World->GetTimeSeconds() - StageStartTime : 0.0);
	// 역할을 풀면 봇이 혼자 판단해 소지자의 지점으로 간다(페이크도 합류). 지점에 가까워지면 연막 · 섬광을 쓴다
	AssignedPlan = EWDSquadPlan::Unassigned;
	Reassign();
}

void UWDBotSquad::ReportEnemy(const AWDBotController& Reporter, const AWDCharacter& Enemy, const FVector& Location, bool bSeen)
{
	CSV_SCOPED_TIMING_STAT(WDBots, SquadReport);
	const AWDGameState* WDGameState = GameState.Get();
	if (!WDGameState || WDGameState->GetRound().Phase != EWDRoundPhase::Combat || !HasTeamTactics())
	{
		return;
	}
	if (FakeContactTime < 0.0 && Fakers.Contains(&Reporter))
	{
		FakeContactTime = GetWorld()->GetTimeSeconds();
		UE_LOGF(LogMultiFPS, Log, "Squad %d: the fake made contact", Team);
	}
	NoteEnemy(&Reporter, Enemy, Location, bSeen);
}

void UWDBotSquad::NoteEnemy(const AWDBotController* Reporter, const AWDCharacter& Enemy, const FVector& Location, bool bSeen)
{
	const AWDGameState* WDGameState = GameState.Get();
	const double Now = GetWorld()->GetTimeSeconds();
	FWDSighting& Sighting = Sightings.FindOrAdd(&Enemy);
	Sighting.Location = Location;
	Sighting.Time = Now;
	// 본 것만 알린다. 들은 것은 들은 봇도 위치가 부정확하다. 사람 핑은 멀리서 찍으므로 더 넓게
	if (bSeen && Now - Sighting.SharedTime >= ShareInterval)
	{
		Sighting.SharedTime = Now;
		ShareSighting(Reporter, Location, Reporter ? ShareRadius : PingShareRadius);
	}

	if (const AWDBombSite* Site = WDGameState ? FindSiteNear(Location) : nullptr)
	{
		if (WDGameState->IsAttacking(Team))
		{
			ConsiderReroute(*Site);
		}
		else
		{
			ConsiderRotation(*Site, Location);
		}
	}
}

void UWDBotSquad::ShareSighting(const AWDBotController* Reporter, const FVector& Location, float Radius)
{
	for (AWDBotController* Member : GetLivingMembers())
	{
		if (Member != Reporter && FVector::Dist(Member->GetBotCharacter()->GetActorLocation(), Location) <= Radius)
		{
			Member->ReceiveCallout(Location);
		}
	}
}

AWDBombSite* UWDBotSquad::FindSiteNear(const FVector& Location) const
{
	AWDBombSite* Nearest = nullptr;
	double NearestDistance = SiteContactRadius;
	for (AWDBombSite* Site : AWDBombSite::GetAll(GetWorld()))
	{
		const double Distance = FVector::Dist2D(Site->GetActorLocation(), Location);
		if (Distance <= NearestDistance)
		{
			NearestDistance = Distance;
			Nearest = Site;
		}
	}
	return Nearest;
}

int32 UWDBotSquad::CountEnemiesNear(const AWDBombSite& Site) const
{
	const double Now = GetWorld()->GetTimeSeconds();
	int32 Count = 0;
	for (const TPair<TWeakObjectPtr<const AWDCharacter>, FWDSighting>& Entry : Sightings)
	{
		const AWDCharacter* Enemy = Entry.Key.Get();
		Count += Enemy && !Enemy->IsDead() && Now - Entry.Value.Time <= ContactMemory && FindSiteNear(Entry.Value.Location) == &Site ? 1 : 0;
	}
	return Count;
}

void UWDBotSquad::ConsiderRotation(const AWDBombSite& Site, const FVector& Contact)
{
	if (AssignedPlan != EWDSquadPlan::Hold || bRotated)
	{
		return;
	}
	const int32 EnemyCount = CountEnemiesNear(Site);
	if (EnemyCount < RotateEnemyCount)
	{
		return;
	}
	bRotated = true;
	const UWorld* World = GetWorld();
	const TArray<AWDBombSite*> Sites = AWDBombSite::GetAll(World);
	const int32 SiteIndex = Sites.IndexOfByKey(&Site);

	// 아직 아무도 서지 않은 그 지점 수비 자리
	TArray<FWDPlacedSpot> FreeSpots = GetSpots(EWDTacticalSpotKind::Defend, &Site);
	FreeSpots.RemoveAll([this](const FWDPlacedSpot& Spot)
	{
		for (const TPair<TWeakObjectPtr<const AWDBotController>, FWDBotOrder>& Entry : Orders)
		{
			if (FVector::DistSquared(Entry.Value.Location, Spot.Location) < 1.f)
			{
				return true;
			}
		}
		return false;
	});

	// 다른 지점마다 한 명은 남는다(그쪽이 페이크일 수 있음)
	TSet<int32> AnchoredSites;
	int32 Rotating = 0;
	for (AWDBotController* Member : GetLivingMembers())
	{
		const int32* HeldSite = HoldSites.Find(Member);
		if (!HeldSite || *HeldSite == SiteIndex)
		{
			continue;
		}
		if (!AnchoredSites.Contains(*HeldSite))
		{
			AnchoredSites.Add(*HeldSite);
			continue;
		}
		FWDBotOrder Support;
		Support.Role = EWDBotRole::Hold;
		if (!FreeSpots.IsEmpty())
		{
			Support.Location = FreeSpots[0].Location;
			Support.WatchFrom = FreeSpots[0].Watch;
			FreeSpots.RemoveAt(0);
		}
		else
		{
			// 자리가 없으면 지점 둘레에서 적이 보인 쪽에 대해 엄폐되는 곳
			Support.Location = Site.GetActorLocation();
			Support.Radius = CoverRadius;
			Support.WatchFrom = Contact;
		}
		Orders.Add(Member, Support);
		HoldSites.Add(Member, SiteIndex);
		LogOrder(*Member, Support, TEXT("rotates to support"));
		++Rotating;
	}
	UE_LOGF(LogMultiFPS, Log, "Squad %d: %d enemies seen at %ls; %d rotate there", Team, EnemyCount, *Site.GetName(), Rotating);
}

void UWDBotSquad::ConsiderReroute(const AWDBombSite& Site)
{
	const AWDGameState* WDGameState = GameState.Get();
	const AWDBomb* Bomb = WDGameState ? WDGameState->GetBomb() : nullptr;
	const AWDCharacter* Carrier = Bomb && Bomb->GetState() == EWDBombState::Carried ? Bomb->GetCarrier() : nullptr;
	AWDBotController* CarrierBot = Carrier ? Cast<AWDBotController>(Carrier->GetController()) : nullptr;
	// 사람이 든 폭탄은 사람이 정한다
	if (bRerouted || !CarrierBot || CarrierBot->GetObjectiveSite() != &Site
		|| FVector::Dist2D(Carrier->GetActorLocation(), Site.GetActorLocation()) < RerouteMinDistance)
	{
		return;
	}
	const int32 EnemyCount = CountEnemiesNear(Site);
	if (EnemyCount < RerouteEnemyCount)
	{
		return;
	}
	AWDBombSite* Best = nullptr;
	int32 BestCount = EnemyCount;
	for (AWDBombSite* Other : AWDBombSite::GetAll(GetWorld()))
	{
		const int32 OtherCount = Other != &Site ? CountEnemiesNear(*Other) : BestCount;
		if (OtherCount < BestCount)
		{
			BestCount = OtherCount;
			Best = Other;
		}
	}
	if (!Best)
	{
		return;
	}
	bRerouted = true;
	CarrierBot->SetObjectiveSite(Best);
	// 모이던 중이면 새 지점의 대기 자리로 다시 모인다. 페이크 지점이 거기였으면 서로 바꾼다
	if (FakeSite == Best)
	{
		FakeSite = AttackSite;
	}
	AttackSite = Best;
	if (AssignedPlan == EWDSquadPlan::Stage)
	{
		AssignedPlan = EWDSquadPlan::Unassigned;
		Reassign();
	}
	UE_LOGF(LogMultiFPS, Log, "Squad %d: %d defenders seen at %ls; carrier switches to %ls", Team, EnemyCount, *Site.GetName(), *Best->GetName());
}

bool UWDBotSquad::HasTeamTactics() const
{
	const AWDGameMode* Mode = GameMode.Get();
	return !Mode || Mode->GetBotSkillLevel().bTeamTactics;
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
	CSV_SCOPED_TIMING_STAT(WDBots, SquadReassign);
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
	EWDSquadPlan Plan = EWDSquadPlan::None;
	if (BombState != 0xFF)
	{
		const bool bAttacking = WDGameState->IsAttacking(Team);
		if (Bomb->GetState() == EWDBombState::Planted)
		{
			Plan = bAttacking ? EWDSquadPlan::PostPlant : EWDSquadPlan::Retake;
		}
		else if (bAttacking && Bomb->GetState() == EWDBombState::Dropped)
		{
			Plan = EWDSquadPlan::Fetch;
		}
		else if (bAttacking)
		{
			if (AttackStyle == EWDAttackStyle::Undecided)
			{
				ChooseAttack(*Bomb, GetLivingMembers());
			}
			const AWDCharacter* Carrier = Bomb->GetCarrier();
			const bool bHumanCarrier = Carrier && !Cast<AWDBotController>(Carrier->GetController());
			Plan = bHumanCarrier ? EWDSquadPlan::EscortHuman : bAttackGo ? EWDSquadPlan::None : EWDSquadPlan::Stage;
		}
		else
		{
			Plan = EWDSquadPlan::Hold;
		}
	}
	if (Plan == AssignedPlan)
	{
		return;
	}
	AssignedPlan = Plan;
	Orders.Reset();
	// 새 계획이 핑을 따르던 역할도 덮는다
	PingFollows.Reset();
	GetWorld()->GetTimerManager().ClearTimer(PingTimer);

	TArray<AWDBotController*> Members = GetLivingMembers();
	if (Members.IsEmpty())
	{
		return;
	}
	switch (Plan)
	{
	case EWDSquadPlan::Fetch:
		if (DropTime < 0.0)
		{
			DropTime = GetWorld()->GetTimeSeconds();
		}
		AssignDropped(*Bomb, Members);
		break;
	case EWDSquadPlan::Hold:
		AssignHold(Members);
		break;
	case EWDSquadPlan::Stage:
		AssignStage(Members);
		break;
	case EWDSquadPlan::PostPlant:
	{
		// 설치 순간 한 프레임에 몰리는 계산이라 걸린 시간을 남긴다
		const double StartSeconds = FPlatformTime::Seconds();
		AssignPostPlant(*Bomb, Members);
		UE_LOGF(LogMultiFPS, Log, "Squad %d: post-plant spots chosen in %.2f ms", Team, (FPlatformTime::Seconds() - StartSeconds) * 1000.0);
		break;
	}
	case EWDSquadPlan::Retake:
		AssignRetake(*Bomb, Members);
		break;
	case EWDSquadPlan::EscortHuman:
		AssignEscortHuman(*Bomb->GetCarrier(), Members);
		break;
	default:
		break;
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

void UWDBotSquad::AssignHold(const TArray<AWDBotController*>& Members)
{
	const UWorld* World = GetWorld();
	const TArray<AWDBombSite*> Sites = AWDBombSite::GetAll(World);
	if (Sites.IsEmpty())
	{
		return;
	}
	// 지점마다 찍어 둔 수비 자리를 우선순위 순으로
	TArray<TArray<FWDPlacedSpot>> SiteSpots;
	for (const AWDBombSite* Site : Sites)
	{
		SiteSpots.Add(GetSpots(EWDTacticalSpotKind::Defend, Site));
	}

	// 지점은 봇이 혼자 판단할 때와 같은 순서로 나눈다. 자리가 모자란 봇은 역할 없이 그 지점 주변에서 엄폐할 곳을 고른다(GetPost)
	for (AWDBotController* Member : Members)
	{
		const int32 SiteIndex = Member->GetTeamOrder() % Sites.Num();
		HoldSites.Add(Member, SiteIndex);
		TArray<FWDPlacedSpot>& Spots = SiteSpots[SiteIndex];
		if (Spots.IsEmpty())
		{
			continue;
		}
		const FWDPlacedSpot Spot = Spots[0];
		Spots.RemoveAt(0);
		FWDBotOrder Hold;
		Hold.Role = EWDBotRole::Hold;
		Hold.Location = Spot.Location;
		Hold.WatchFrom = Spot.Watch;
		Orders.Add(Member, Hold);
		LogOrder(*Member, Hold, TEXT("holds"));
	}
}

void UWDBotSquad::AssignPostPlant(const AWDBomb& Bomb, const TArray<AWDBotController*>& Members)
{
	const UWorld* World = GetWorld();
	const UNavigationSystemV1* Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(World);
	const FVector BombLocation = Bomb.GetActorLocation();
	const FVector BombAim = BombLocation + FVector(0.f, 0.f, WDBotSquad::BombHeight);
	const TArray<FVector> Approaches = FindApproaches(BombLocation, AWDGameState::DefenseStartTag);

	FCollisionQueryParams Params(SCENE_QUERY_STAT(BotPostPlant), false, &Bomb);
	for (const AWDBotController* Member : Members)
	{
		Params.AddIgnoredActor(Member->GetPawn());
	}
	const FCollisionObjectQueryParams Geometry(FCollisionObjectQueryParams::InitType::AllStaticObjects);
	auto SeesBomb = [&](const FVector& Floor)
	{
		FHitResult Hit;
		return !World->LineTraceSingleByObjectType(Hit, Floor + FVector(0.f, 0.f, WDBotSquad::EyeHeight), BombAim, Geometry, Params);
	};
	auto AngleAroundBomb = [&BombLocation](const FVector& Floor)
	{
		const FVector Offset = Floor - BombLocation;
		return static_cast<float>(FMath::RadiansToDegrees(FMath::Atan2(Offset.Y, Offset.X)));
	};

	struct FCandidate
	{
		FVector Location;
		float Angle = 0.f;
		/** 찍어 둔 자리는 그 화살표 쪽을 겨눈다. 없으면 맡은 입구. */
		TOptional<FVector> Watch;
		/** 찍어 둔 자리는 자동으로 찾은 어떤 자리보다 앞선다. */
		float Bonus = 0.f;
	};
	TArray<FCandidate> Candidates;

	// 찍어 둔 자리. 폭탄이 안 보이는 자리(입구만 지키는 자리)도 쓰지만 보이는 자리를 먼저
	if (const AWDBombSite* Site = AWDBombSite::FindAt(World, BombLocation))
	{
		for (const FWDPlacedSpot& Spot : GetSpots(EWDTacticalSpotKind::PostPlant, Site))
		{
			Candidates.Add({ Spot.Location, AngleAroundBomb(Spot.Location), Spot.Watch, 3.f + Spot.Priority * 0.5f + (SeesBomb(Spot.Location) ? 1.f : 0.f) });
		}
	}
	const int32 PlacedCount = Candidates.Num();

	// 모자랄 때만 내비메시에서 폭탄이 보이는(해체하는 적을 쏠 수 있는) 지점을 찾는다
	if (PlacedCount < Members.Num() && Navigation && !Approaches.IsEmpty())
	{
		for (int32 Sample = 0; Sample < PostPlantSamples; ++Sample)
		{
			FNavLocation Point;
			if (Navigation->GetRandomPointInNavigableRadius(BombLocation, PostPlantRadius, Point)
				&& FVector::Dist2D(Point.Location, BombLocation) >= PostPlantMinDistance && SeesBomb(Point.Location))
			{
				Candidates.Add({ Point.Location, AngleAroundBomb(Point.Location) });
			}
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
	for (int32 Index = 0; !Others.IsEmpty() && !Candidates.IsEmpty(); ++Index)
	{
		const FVector* Approach = Approaches.IsEmpty() ? nullptr : &Approaches[Index % Approaches.Num()];
		int32 Best = INDEX_NONE;
		float BestScore = -1.f;
		for (int32 CandidateIndex = 0; CandidateIndex < Candidates.Num(); ++CandidateIndex)
		{
			const FCandidate& Candidate = Candidates[CandidateIndex];
			float MinAngle = 180.f;
			for (const float Taken : TakenAngles)
			{
				MinAngle = FMath::Min(MinAngle, FMath::Abs(FMath::FindDeltaAngleDegrees(Taken, Candidate.Angle)));
			}
			// 각도가 벌어진 것이 가장 중요하고, 그다음이 엄폐, 입구에서 너무 가깝지 않은 것. 찍어 둔 자리의 엄폐는 디자이너가 정했다
			float Score = FMath::Min(MinAngle, WDBotSquad::SpreadAngle) / WDBotSquad::SpreadAngle * 2.f + Candidate.Bonus;
			if (!Candidate.Watch.IsSet() && Approach)
			{
				const FVector Chest = Candidate.Location + FVector(0.f, 0.f, WDBotSquad::ChestHeight);
				FHitResult Hit;
				const bool bCovered = World->LineTraceSingleByObjectType(Hit, Chest, Chest + (*Approach - Candidate.Location).GetSafeNormal2D() * WDBotSquad::CoverReach, Geometry, Params);
				Score += (bCovered ? 1.f : 0.f) + FMath::Clamp(FVector::Dist2D(Candidate.Location, *Approach) / ApproachDistance, 0.f, 1.f) * 0.5f;
			}
			if (Score > BestScore)
			{
				BestScore = Score;
				Best = CandidateIndex;
			}
		}
		// 그 자리에 가까운 봇이 간다
		const FCandidate Chosen = Candidates[Best];
		Candidates.RemoveAtSwap(Best);
		TakenAngles.Add(Chosen.Angle);
		AWDBotController* Bot = PopNearest(Others, Chosen.Location);
		Others.Remove(Bot);

		FWDBotOrder Hold;
		Hold.Role = EWDBotRole::PostPlant;
		Hold.Location = Chosen.Location;
		if (Chosen.Watch.IsSet())
		{
			Hold.WatchFrom = Chosen.Watch;
		}
		else if (Approach)
		{
			Hold.WatchFrom = *Approach;
		}
		Orders.Add(Bot, Hold);
		LogOrder(*Bot, Hold, Chosen.Watch.IsSet() ? TEXT("holds placed post-plant") : TEXT("holds post-plant"));
	}
	UE_LOGF(LogMultiFPS, Log, "Squad %d: %d placed post-plant spots on this site", Team, PlacedCount);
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
