// Copyright Epic Games, Inc. All Rights Reserved.

#include "Game/WDGameState.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Character/WDAgentDefinition.h"
#include "Game/WDAssetPreloadSubsystem.h"
#include "Game/WDBomb.h"
#include "GameFramework/PlayerStart.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Net/UnrealNetwork.h"
#include "Player/WDPlayerState.h"
#include "Weapon/WDWeaponCatalog.h"

const FName AWDGameState::AttackStartTag(TEXT("Attack"));
const FName AWDGameState::DefenseStartTag(TEXT("Defense"));

void AWDGameState::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(AWDGameState, TeamScores);
	DOREPLIFETIME(AWDGameState, ScoreToWin);
	DOREPLIFETIME(AWDGameState, RoundHistory);
	DOREPLIFETIME(AWDGameState, Round);
	DOREPLIFETIME(AWDGameState, PhaseEndTime);
	DOREPLIFETIME(AWDGameState, WinningTeam);
	DOREPLIFETIME(AWDGameState, WeaponCatalog);
	DOREPLIFETIME(AWDGameState, Agents);
	DOREPLIFETIME(AWDGameState, Bomb);
	DOREPLIFETIME(AWDGameState, MaxTeamImbalance);
	DOREPLIFETIME(AWDGameState, MaxTeamSize);
	DOREPLIFETIME(AWDGameState, bPractice);
	DOREPLIFETIME(AWDGameState, Highlights);
}

void AWDGameState::HandleMatchHasEnded()
{
	Super::HandleMatchHasEnded();

	// 매치 상태의 rep notify로 모든 머신에서 실행된다. 입력은 로컬이므로 여기서 로컬 플레이어를 멈춘다.
	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		APlayerController* PlayerController = It->Get();
		if (PlayerController && PlayerController->IsLocalController())
		{
			if (APawn* Pawn = PlayerController->GetPawn())
			{
				Pawn->DisableInput(PlayerController);
			}
		}
	}
}

void AWDGameState::OnRep_MatchState()
{
	Super::OnRep_MatchState();
	OnPhaseChanged.Broadcast(this);
}

void AWDGameState::AddPlayerState(APlayerState* PlayerState)
{
	Super::AddPlayerState(PlayerState);
	OnPlayersChanged.Broadcast(this);
}

void AWDGameState::RemovePlayerState(APlayerState* PlayerState)
{
	Super::RemovePlayerState(PlayerState);
	OnPlayersChanged.Broadcast(this);
}

int32 AWDGameState::GetLocalTeam() const
{
	const UWorld* World = GetWorld();
	const APlayerController* LocalController = World ? World->GetFirstPlayerController() : nullptr;
	const AWDPlayerState* LocalState = LocalController ? LocalController->GetPlayerState<AWDPlayerState>() : nullptr;
	return LocalState ? LocalState->GetTeamIndex() : INDEX_NONE;
}

void AWDGameState::NotifyLocalTeamChanged()
{
	OnLocalTeamChanged.Broadcast(this);
}

void AWDGameState::NotifyPlayerTeamChanged()
{
	OnPlayersChanged.Broadcast(this);
}

void AWDGameState::NotifyPlayerAgentChanged()
{
	OnAgentsChanged.Broadcast(this);
}

bool AWDGameState::CanChooseAgent(const AWDPlayerState* Player, const UWDAgentDefinition* Agent) const
{
	if (!Player || !Agent || !Agents.Contains(Agent))
	{
		return false;
	}

	// 플레이어의 팀원이 각 요원을 몇 명 플레이하는지
	TArray<int32> Picks;
	Picks.Init(0, Agents.Num());
	for (const APlayerState* Other : PlayerArray)
	{
		const AWDPlayerState* Teammate = Cast<AWDPlayerState>(Other);
		const bool bYields = Teammate && Teammate->IsABot() && !Player->IsABot();
		if (Teammate && Teammate != Player && Teammate->GetTeamIndex() == Player->GetTeamIndex() && !bYields)
		{
			const int32 Index = Agents.IndexOfByKey(Teammate->GetAgent());
			if (Index != INDEX_NONE)
			{
				++Picks[Index];
			}
		}
	}
	return Picks[Agents.IndexOfByKey(Agent)] <= FMath::Min(Picks);
}

TArray<AWDPlayerState*> AWDGameState::GetTeamRanking(int32 Team) const
{
	TArray<AWDPlayerState*> Ranking;
	for (APlayerState* PlayerState : PlayerArray)
	{
		AWDPlayerState* WDPlayerState = Cast<AWDPlayerState>(PlayerState);
		if (WDPlayerState && WDPlayerState->GetTeamIndex() == Team)
		{
			Ranking.Add(WDPlayerState);
		}
	}
	Ranking.Sort([](const AWDPlayerState& A, const AWDPlayerState& B)
	{
		if (A.GetCombatScore() != B.GetCombatScore())
		{
			return A.GetCombatScore() > B.GetCombatScore();
		}
		if (A.GetKills() != B.GetKills())
		{
			return A.GetKills() > B.GetKills();
		}
		return A.GetDeaths() < B.GetDeaths();
	});
	return Ranking;
}

AWDPlayerState* AWDGameState::GetMatchMvp(int32 FallbackTeam) const
{
	const int32 Team = WinningTeam != INDEX_NONE ? WinningTeam : FMath::Max(FallbackTeam, 0);
	const TArray<AWDPlayerState*> Ranking = GetTeamRanking(Team);
	return Ranking.IsEmpty() ? nullptr : Ranking[0];
}

const FWDHighlightClip* AWDGameState::FindHighlight(const AWDPlayerState* Player) const
{
	return Player ? Highlights.FindByPredicate([Player](const FWDHighlightClip& Clip) { return Clip.Player == Player && Clip.IsValid(); }) : nullptr;
}

void AWDGameState::SetHighlights(TArray<FWDHighlightClip> InHighlights)
{
	Highlights = MoveTemp(InHighlights);
	OnHighlightsChanged.Broadcast(this);
}

void AWDGameState::OnRep_Highlights()
{
	OnHighlightsChanged.Broadcast(this);
}

TArray<int32> AWDGameState::GetTeamPlayerCounts() const
{
	TArray<int32> Counts;
	Counts.SetNumZeroed(GetNumTeams());
	for (const APlayerState* Player : PlayerArray)
	{
		const AWDPlayerState* WDPlayer = Cast<AWDPlayerState>(Player);
		if (WDPlayer && !WDPlayer->IsABot() && !WDPlayer->IsOnlyASpectator() && Counts.IsValidIndex(WDPlayer->GetTeamIndex()))
		{
			++Counts[WDPlayer->GetTeamIndex()];
		}
	}
	return Counts;
}

EWDTeamChangeResult AWDGameState::CheckTeamChange(const AWDPlayerState* Player, int32 Team) const
{
	if (HasMatchEnded())
	{
		return EWDTeamChangeResult::MatchOver;
	}
	if (!Player || Player->IsABot() || Team < 0 || Team >= GetNumTeams())
	{
		return EWDTeamChangeResult::NoSuchTeam;
	}
	const int32 OldTeam = Player->GetTeamIndex();
	if (Team == OldTeam)
	{
		return EWDTeamChangeResult::SameTeam;
	}

	// 옮긴 뒤 팀 상태로 판단한다. 지금 고르지 않아도 고르게 만드는 이동은 허용된다
	TArray<int32> Counts = GetTeamPlayerCounts();
	if (Counts.IsValidIndex(OldTeam))
	{
		--Counts[OldTeam];
	}
	++Counts[Team];
	if (Counts[Team] > MaxTeamSize)
	{
		return EWDTeamChangeResult::TeamFull;
	}
	return Counts[Team] - FMath::Min(Counts) > MaxTeamImbalance ? EWDTeamChangeResult::Unbalanced : EWDTeamChangeResult::Changed;
}

FText AWDGameState::GetTeamName(int32 Team)
{
	// static FText는 문화권이 바뀌어도 표시할 때 문자열을 찾으므로 따라 바뀐다
	static const FText Names[] = { NSLOCTEXT("WDTeam", "Alpha", "Alpha"), NSLOCTEXT("WDTeam", "Bravo", "Bravo") };
	if (Team >= 0 && Team < UE_ARRAY_COUNT(Names))
	{
		return Names[Team];
	}
	return FText::Format(NSLOCTEXT("WDTeam", "Numbered", "Team {0}"), FText::AsNumber(Team + 1));
}

float AWDGameState::GetPhaseTimeRemaining() const
{
	return PhaseEndTime < 0.0 ? -1.f : FMath::Max(0.f, static_cast<float>(PhaseEndTime - GetServerWorldTimeSeconds()));
}

bool AWDGameState::GetSpawnArea(int32 Team, FBox& OutArea) const
{
	if (Team == INDEX_NONE)
	{
		return false;
	}

	const bool bAttack = IsAttacking(Team);
	FBox& Area = SpawnAreas[bAttack ? 0 : 1];
	if (!Area.IsValid)
	{
		// 스폰은 레벨의 일부라 모든 머신이 같은 것을 찾는다
		const FName Tag = bAttack ? AttackStartTag : DefenseStartTag;
		for (TActorIterator<APlayerStart> It(GetWorld()); It; ++It)
		{
			if (It->PlayerStartTag == Tag)
			{
				Area += It->GetActorLocation();
			}
		}
		if (!Area.IsValid)
		{
			return false;
		}
		Area = Area.ExpandBy(FVector(SpawnAreaMargin, SpawnAreaMargin, 0.f));
	}
	OutArea = Area;
	return true;
}

void AWDGameState::SetWeaponCatalog(UWDWeaponCatalog* Catalog)
{
	WeaponCatalog = Catalog;
	OnRep_WeaponCatalog();
}

void AWDGameState::SetAgents(TArray<TObjectPtr<const UWDAgentDefinition>> InAgents)
{
	Agents = MoveTemp(InAgents);
	OnRep_Agents();
}

void AWDGameState::OnRep_Agents()
{
	TArray<FSoftObjectPath> Paths;
	for (const UWDAgentDefinition* Agent : Agents)
	{
		UWDAssetPreloadSubsystem::AddAgentAssets(Agent, Paths);
	}
	UWDAssetPreloadSubsystem::Preload(this, MoveTemp(Paths));
	OnAgentsChanged.Broadcast(this);
}

void AWDGameState::ResetScores(int32 NumTeams, int32 InScoreToWin)
{
	TeamScores.Init(0, NumTeams);
	ScoreToWin = InScoreToWin;
	RoundHistory.Reset();
	OnRep_Scores();
	Round = FWDRoundInfo();
	SetWinningTeam(INDEX_NONE);
}

void AWDGameState::AddRoundRecord(const FWDRoundRecord& Record)
{
	RoundHistory.Add(Record);
	OnRep_Scores();
}

void AWDGameState::AddTeamScore(int32 Team, int32 Points)
{
	if (TeamScores.IsValidIndex(Team))
	{
		const int32 NewScore = FMath::Min(TeamScores[Team] + Points, ScoreToWin);
		if (NewScore != TeamScores[Team])
		{
			TeamScores[Team] = NewScore;
			OnRep_Scores();
		}
	}
}

void AWDGameState::SetScoreToWin(int32 InScoreToWin)
{
	if (ScoreToWin != InScoreToWin)
	{
		ScoreToWin = InScoreToWin;
		OnRep_Scores();
	}
}

void AWDGameState::SetRound(const FWDRoundInfo& NewRound, double InPhaseEndTime)
{
	Round = NewRound;
	PhaseEndTime = InPhaseEndTime;
	OnRep_Phase();
}

void AWDGameState::SetPhaseEndTime(double Time)
{
	PhaseEndTime = Time;
	OnRep_Phase();
}

void AWDGameState::SetWinningTeam(int32 Team)
{
	WinningTeam = Team;
	OnRep_Phase();
}

void AWDGameState::OnRep_Scores()
{
	OnScoresChanged.Broadcast(this);
}

void AWDGameState::OnRep_Phase()
{
	OnPhaseChanged.Broadcast(this);
}

void AWDGameState::OnRep_WeaponCatalog()
{
	if (WeaponCatalog)
	{
		TArray<FSoftObjectPath> Paths;
		for (const FWDWeaponShopItem& Item : WeaponCatalog->Items)
		{
			UWDAssetPreloadSubsystem::AddWeaponAssets(Item.WeaponClass, Paths);
		}
		for (const FWDArmorShopItem& Armor : WeaponCatalog->Armors)
		{
			Paths.Add(Armor.Icon.ToSoftObjectPath());
		}
		UWDAssetPreloadSubsystem::Preload(this, MoveTemp(Paths));
	}
	OnWeaponCatalogChanged.Broadcast(this);
}

void AWDGameState::SetBomb(AWDBomb* NewBomb)
{
	Bomb = NewBomb;
	OnRep_Bomb();
}

void AWDGameState::OnRep_Bomb()
{
	OnBombChanged.Broadcast(this);
}
