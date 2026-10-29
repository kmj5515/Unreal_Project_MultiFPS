// Copyright Epic Games, Inc. All Rights Reserved.

#include "Game/WDGameMode.h"
#include "AI/WDBotController.h"
#include "Character/WDAgentDefinition.h"
#include "Character/WDCharacter.h"
#include "Game/WDBomb.h"
#include "Game/WDBombSite.h"
#include "EngineUtils.h"
#include "Game/WDGameState.h"
#include "Game/WDLobbyGameMode.h"
#include "Game/WDMapSettings.h"
#include "Kismet/GameplayStatics.h"
#include "GameFramework/GameSession.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerStart.h"
#include "TimerManager.h"
#include "Player/WDPlayerController.h"
#include "Player/WDPlayerState.h"
#include "UI/WDHUD.h"
#include "MultiFPS.h"
#include "Weapon/WDEquipmentComponent.h"
#include "Weapon/WDProjectile.h"
#include "Weapon/WDLoadout.h"
#include "Weapon/WDWeaponCatalog.h"
#include "Weapon/WDShieldWall.h"
#include "Weapon/WDWeaponPickup.h"
#include "Weapon/WDWeapon.h"

const TCHAR* AWDGameMode::RulesOption = TEXT("Rules");

AWDGameMode::AWDGameMode()
{
	DefaultPawnClass = AWDCharacter::StaticClass();
	PlayerControllerClass = AWDPlayerController::StaticClass();
	PlayerStateClass = AWDPlayerState::StaticClass();
	GameStateClass = AWDGameState::StaticClass();
	HUDClass = AWDHUD::StaticClass();
	BotControllerClass = AWDBotController::StaticClass();
	bUseSeamlessTravel = true;
	DefaultLoadout = TSoftObjectPtr<UWDLoadout>(FSoftObjectPath(TEXT("/Game/Data/DA_Loadout_Default.DA_Loadout_Default")));
	WeaponCatalog = TSoftObjectPtr<UWDWeaponCatalog>(FSoftObjectPath(TEXT("/Game/Data/DA_WeaponCatalog.DA_WeaponCatalog")));
	for (const TCHAR* AgentName : { TEXT("Entry"), TEXT("Recon"), TEXT("Strategist"), TEXT("Guardian") })
	{
		Agents.Emplace(FSoftObjectPath(FString::Printf(TEXT("/Game/Data/Agents/DA_Agent_%s.DA_Agent_%s"), AgentName, AgentName)));
	}
	BombClass = AWDBomb::StaticClass();

	// A short match to try things out, and the full one
	FWDRoundRules Test;
	Test.RoundsToWin = 2;
	Test.RoundsPerHalf = 1;
	Test.bOvertime = false;
	Test.AgentSelectTime = 10.f;
	Test.BuyTime = 15.f;
	Test.RoundEndTime = 5.f;
	// Every round starts a half here; enough to buy a rifle each time
	Test.StartingMoney = 4000;
	RulesPresets.Add(TEXT("Test"), Test);
	RulesPresets.Add(TEXT("Full"), FWDRoundRules());

	// The lobby's match against bots: sides by coin toss, three rounds each, six in all
	FWDRoundRules Quick;
	Quick.RoundsToWin = 4;
	Quick.RoundsPerHalf = 3;
	Quick.MaxRounds = 6;
	Quick.bOvertime = false;
	Quick.bRandomFirstAttackers = true;
	RulesPresets.Add(TEXT("Quick"), Quick);
}

void AWDGameMode::SetPlayerDefaults(APawn* PlayerPawn)
{
	Super::SetPlayerDefaults(PlayerPawn);

	AWDCharacter* Character = Cast<AWDCharacter>(PlayerPawn);
	if (!Character)
	{
		return;
	}

	// The free weapons; the rest is bought in the buy phase
	const UWDLoadout* Loadout = DefaultLoadout.LoadSynchronous();
	if (!Loadout)
	{
		UE_LOGF(LogMultiFPS, Warning, "Default loadout %ls not found; %ls spawns unarmed", *DefaultLoadout.ToString(), *Character->GetName());
	}
	Character->GetEquipment()->GiveLoadout(Loadout);
	GiveAbilities(*Character);
	if (AWDPlayerState* WDPlayerState = Character->GetPlayerState<AWDPlayerState>())
	{
		WDPlayerState->SetAlive(true);
	}
}

void AWDGameMode::InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage)
{
	Super::InitGame(MapName, Options, ErrorMessage);

	bFromLobby = UGameplayStatics::HasOption(Options, AWDLobbyGameMode::FromLobbyOption);

	// Whatever the URL asks for, no more than the teams take; from the lobby, no more than the players' team
	if (GameSession)
	{
		GameSession->MaxPlayers = FMath::Min(GameSession->MaxPlayers, bFromLobby ? MaxTeamSize : MaxTeamSize * NumTeams);
	}

	const FString RulesName = UGameplayStatics::ParseOption(Options, RulesOption);
	const FName PresetName = RulesName.IsEmpty() ? DefaultRules : FName(*RulesName);
	if (const FWDRoundRules* Preset = RulesPresets.Find(PresetName))
	{
		Rules = *Preset;
	}
	else
	{
		UE_LOGF(LogMultiFPS, Warning, "No rules preset %ls; playing the full rules", *PresetName.ToString());
		Rules = FWDRoundRules();
	}
	UE_LOGF(LogMultiFPS, Log, "Rules %ls: first to %d rounds, sides swap after %d, overtime %ls, at most %d rounds", *PresetName.ToString(), Rules.RoundsToWin,
		Rules.RoundsPerHalf, Rules.bOvertime ? TEXT("on") : TEXT("off"), Rules.MaxRounds);
}

void AWDGameMode::InitGameState()
{
	Super::InitGameState();

	LoadWeaponCatalog();
	LoadAgents();
	if (AWDGameState* WDGameState = GetWDGameState())
	{
		WDGameState->SetMaxTeamImbalance(MaxTeamImbalance);
		WDGameState->SetMaxTeamSize(MaxTeamSize);
	}
}

void AWDGameMode::LoadWeaponCatalog()
{
	UWDWeaponCatalog* Catalog = WeaponCatalog.IsNull() ? nullptr : WeaponCatalog.LoadSynchronous();
	if (!Catalog)
	{
		UE_LOGF(LogMultiFPS, Warning, "Weapon catalog %ls not found; everyone spawns with the default loadout", *WeaponCatalog.ToString());
		return;
	}
	if (AWDGameState* WDGameState = GetWDGameState())
	{
		WDGameState->SetWeaponCatalog(Catalog);
	}
}

namespace
{
	/** Controller's soldier: the character it controls. */
	AWDCharacter* GetSoldierOf(const AController& Controller)
	{
		return Cast<AWDCharacter>(Controller.GetPawn());
	}
}

void AWDGameMode::HandleStartingNewPlayer_Implementation(APlayerController* NewPlayer)
{
	// Runs for fresh logins and for players arriving by seamless travel, unlike PostLogin.
	// Assign the team before the pawn spawns so it is valid from the first possession.
	if (AWDPlayerState* WDPlayerState = NewPlayer ? NewPlayer->GetPlayerState<AWDPlayerState>() : nullptr)
	{
		if (WDPlayerState->GetGenericTeamId() == FGenericTeamId::NoTeam)
		{
			const uint8 TeamIndex = ChooseTeamFor(WDPlayerState);
			WDPlayerState->SetGenericTeamId(FGenericTeamId(TeamIndex));
			UE_LOGF(LogMultiFPS, Log, "Assigned %ls to team %d", *WDPlayerState->GetPlayerName(), TeamIndex);
		}

		// Money is not carried over by seamless travel, so every match starts from here
		WDPlayerState->SetMoney(Rules.StartingMoney);
	}

	Super::HandleStartingNewPlayer_Implementation(NewPlayer);

	UpdateBots();
}

void AWDGameMode::Logout(AController* Exiting)
{
	if (const AWDPlayerState* ExitingState = Exiting ? Exiting->GetPlayerState<AWDPlayerState>() : nullptr)
	{
		NotifySpectatorsOfLoss(ExitingState);
	}

	if (AWDBotController* Bot = Cast<AWDBotController>(Exiting))
	{
		Bots.Remove(Bot);
		Super::Logout(Exiting);
		return;
	}

	Super::Logout(Exiting);
	UpdateBots(Exiting);

	// The leaver and their soldier count until they go, after this
	GetWorldTimerManager().SetTimerForNextTick(FTimerDelegate::CreateWeakLambda(this, [this]()
	{
		BalanceTeams();
		CheckElimination();
	}));
}

EWDTeamChangeResult AWDGameMode::RequestTeamChange(AController* Controller, int32 Team)
{
	const AWDGameState* WDGameState = GetWDGameState();
	AWDPlayerState* WDPlayerState = Controller ? Controller->GetPlayerState<AWDPlayerState>() : nullptr;
	if (!WDGameState || !WDPlayerState)
	{
		return EWDTeamChangeResult::NoSuchTeam;
	}

	EWDTeamChangeResult Result = bFromLobby ? EWDTeamChangeResult::Locked : WDGameState->CheckTeamChange(WDPlayerState, Team);
	const double Now = GetWorld()->GetTimeSeconds();
	if (Result == EWDTeamChangeResult::Changed && WDPlayerState->GetTeamChangeTime() >= 0.0 && Now - WDPlayerState->GetTeamChangeTime() < TeamChangeCooldown)
	{
		Result = EWDTeamChangeResult::TooSoon;
	}
	if (Result != EWDTeamChangeResult::Changed)
	{
		UE_LOGF(LogMultiFPS, Log, "%ls cannot move to team %d: %ls", *WDPlayerState->GetPlayerName(), Team, *UEnum::GetDisplayValueAsText(Result).ToString());
		return Result;
	}

	WDPlayerState->SetTeamChangeTime(Now);
	MoveToTeam(*Controller, Team, false);
	return Result;
}

void AWDGameMode::MoveToTeam(AController& Controller, int32 Team, bool bBalancing)
{
	AWDPlayerState* WDPlayerState = Controller.GetPlayerState<AWDPlayerState>();
	if (!WDPlayerState)
	{
		return;
	}
	const int32 OldTeam = WDPlayerState->GetTeamIndex();

	// A living soldier leaves without a death; a dead one stays a body until the round ends
	AWDCharacter* Soldier = GetSoldierOf(Controller);
	if (Soldier && !Soldier->IsDead())
	{
		Controller.UnPossess();
		Soldier->Destroy();
	}

	// Whoever watched them is on the old team
	NotifySpectatorsOfLoss(WDPlayerState);

	WDPlayerState->SetGenericTeamId(FGenericTeamId(static_cast<uint8>(Team)));

	if (AWDPlayerController* PlayerController = Cast<AWDPlayerController>(&Controller))
	{
		// A teammate of the old team
		if (PlayerController->GetSpectatedPlayer())
		{
			PlayerController->HandleSpectatedPlayerLost();
		}
		PlayerController->ClientTeamChangeResult(bBalancing ? EWDTeamChangeResult::Balanced : EWDTeamChangeResult::Changed, static_cast<uint8>(Team));
	}
	UE_LOGF(LogMultiFPS, Log, "%ls moved from team %d to team %d%ls", *WDPlayerState->GetPlayerName(), OldTeam, Team, bBalancing ? TEXT(" to even the teams") : TEXT(""));

	// In the buy phase they play this round on their new side
	APlayerController* PlayerController = Cast<APlayerController>(&Controller);
	if (!Controller.GetPawn() && (PlayerController ? PlayerCanRestart(PlayerController) : GetWDGameState() && GetWDGameState()->IsBuyPhase()))
	{
		RestartPlayer(&Controller);
	}

	UpdateBots();
	CheckElimination();
}

void AWDGameMode::BalanceTeams(const AController* Preferred)
{
	const AWDGameState* WDGameState = GetWDGameState();
	// The lobby's teams stay as they are; bots even them
	if (!WDGameState || HasMatchEnded() || bFromLobby)
	{
		return;
	}
	// One player a pass; every pass narrows the gap, so this ends
	while (true)
	{
		const TArray<int32> Counts = WDGameState->GetTeamPlayerCounts();
		if (Counts.Num() < 2)
		{
			return;
		}
		int32 Largest = 0;
		int32 Smallest = 0;
		for (int32 Team = 1; Team < Counts.Num(); ++Team)
		{
			Largest = Counts[Team] > Counts[Largest] ? Team : Largest;
			Smallest = Counts[Team] < Counts[Smallest] ? Team : Smallest;
		}
		if (Counts[Largest] - Counts[Smallest] <= MaxTeamImbalance)
		{
			return;
		}

		AController* Chosen = nullptr;
		int64 ChosenRank = -1;
		for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
		{
			APlayerController* Candidate = It->Get();
			const AWDPlayerState* CandidateState = Candidate ? Candidate->GetPlayerState<AWDPlayerState>() : nullptr;
			const AWDCharacter* Soldier = Candidate ? GetSoldierOf(*Candidate) : nullptr;
			if (!CandidateState || CandidateState->IsOnlyASpectator() || CandidateState->GetTeamIndex() != Largest || (Soldier && !Soldier->IsDead()))
			{
				continue;
			}
			const int64 Rank = (Candidate == Preferred ? (int64(1) << 40) : 0) + FMath::Max(CandidateState->GetStartTime(), 0);
			if (Rank > ChosenRank)
			{
				Chosen = Candidate;
				ChosenRank = Rank;
			}
		}
		if (!Chosen)
		{
			UE_LOGF(LogMultiFPS, Verbose, "Teams uneven (%d against %d); the next player of team %d to die moves", Counts[Largest], Counts[Smallest], Largest);
			return;
		}
		MoveToTeam(*Chosen, Smallest, true);
	}
}

void AWDGameMode::GetSeamlessTravelActorList(bool bToTransition, TArray<AActor*>& ActorList)
{
	Super::GetSeamlessTravelActorList(bToTransition, ActorList);

	// Bots are made fresh for every match, and their PlayerStates would arrive without a controller
	ActorList.RemoveAll([](const AActor* Actor)
	{
		const APlayerState* PlayerState = Cast<APlayerState>(Actor);
		return PlayerState && PlayerState->IsABot();
	});
}

bool AWDGameMode::ShouldSpawnAtStartSpot(AController* Player)
{
	// The default reuses the controller's first start spot, which would put every respawn in the same place
	return false;
}

AActor* AWDGameMode::ChoosePlayerStart_Implementation(AController* Player)
{
	const AWDPlayerState* WDPlayerState = Player ? Player->GetPlayerState<AWDPlayerState>() : nullptr;
	const int32 Team = WDPlayerState ? WDPlayerState->GetTeamIndex() : INDEX_NONE;
	if (Team == INDEX_NONE)
	{
		return Super::ChoosePlayerStart_Implementation(Player);
	}

	// Free when no living pawn stands on it
	const auto IsOccupied = [this](const APlayerStart* Start)
	{
		for (TActorIterator<APawn> PawnIt(GetWorld()); PawnIt; ++PawnIt)
		{
			const AWDCharacter* Character = Cast<AWDCharacter>(*PawnIt);
			if (!(Character && Character->IsDead()) && FVector::DistSquared(PawnIt->GetActorLocation(), Start->GetActorLocation()) < FMath::Square(SpawnClearRadius))
			{
				return true;
			}
		}
		return false;
	};

	const AWDGameState* WDGameState = GetWDGameState();
	const FName TeamTag = WDGameState && WDGameState->IsAttacking(Team) ? AWDGameState::AttackStartTag : AWDGameState::DefenseStartTag;
	TArray<APlayerStart*> TeamStarts;
	TArray<APlayerStart*> FreeStarts;
	for (TActorIterator<APlayerStart> It(GetWorld()); It; ++It)
	{
		APlayerStart* Start = *It;
		if (Start->PlayerStartTag != TeamTag)
		{
			continue;
		}
		TeamStarts.Add(Start);
		if (!IsOccupied(Start))
		{
			FreeStarts.Add(Start);
		}
	}

	const TArray<APlayerStart*>& Candidates = FreeStarts.IsEmpty() ? TeamStarts : FreeStarts;
	if (Candidates.IsEmpty())
	{
		UE_LOGF(LogMultiFPS, Warning, "No PlayerStart tagged %ls in %ls", *TeamTag.ToString(), *GetWorld()->GetMapName());
		return Super::ChoosePlayerStart_Implementation(Player);
	}
	return Candidates[FMath::RandRange(0, Candidates.Num() - 1)];
}

bool AWDGameMode::PlayerCanRestart_Implementation(APlayerController* Player)
{
	// Within a round only from its buy phase; StartRound spawns everyone else
	const AWDGameState* WDGameState = GetWDGameState();
	return Super::PlayerCanRestart_Implementation(Player) && !(IsMatchInProgress() && !(WDGameState && WDGameState->IsBuyPhase()));
}

bool AWDGameMode::ReadyToStartMatch_Implementation()
{
	if (bDelayedStart)
	{
		return false;
	}

	const double Now = GetWorld()->GetTimeSeconds();
	if (NumPlayers + NumBots < MinPlayersToStart)
	{
		WarmupEndTime = -1.0;
		if (AWDGameState* WDGameState = GetWDGameState())
		{
			WDGameState->SetPhaseEndTime(-1.0);
		}
		return false;
	}

	if (WarmupEndTime < 0.0)
	{
		WarmupEndTime = Now + WarmupTime;
		if (AWDGameState* WDGameState = GetWDGameState())
		{
			WDGameState->SetPhaseEndTime(WarmupEndTime);
		}
		UE_LOGF(LogMultiFPS, Log, "Warmup: match starts in %.0f s", WarmupTime);
	}
	return Now >= WarmupEndTime;
}

void AWDGameMode::HandleMatchIsWaitingToStart()
{
	// Super can already ask ReadyToStartMatch, which starts the warmup
	WarmupEndTime = -1.0;
	Super::HandleMatchIsWaitingToStart();

	if (AWDGameState* WDGameState = GetWDGameState())
	{
		WDGameState->ResetScores(NumTeams, Rules.RoundsToWin);
	}
	UpdateBots();
}

void AWDGameMode::HandleMatchHasStarted()
{
	// Everyone has arrived and nobody has a soldier yet, so anyone may move
	BalanceTeams();
	FirstAttackers = Rules.bRandomFirstAttackers ? FMath::RandRange(0, NumTeams - 1) : 0;
	if (AWDGameState* WDGameState = GetWDGameState())
	{
		WDGameState->ResetScores(NumTeams, Rules.RoundsToWin);
	}

	// Spawns nobody, as there is no round yet (PlayerCanRestart); the first round does. The game state learns the
	// match is in progress only after this returns, and buying checks it, so the round starts on the next tick.
	Super::HandleMatchHasStarted();
	GetWorldTimerManager().SetTimerForNextTick(this, &ThisClass::StartAgentSelect);
}

void AWDGameMode::HandleMatchHasEnded()
{
	Super::HandleMatchHasEnded();

	FTimerManager& TimerManager = GetWorldTimerManager();
	TimerManager.ClearTimer(RoundTimer);

	if (AWDGameState* WDGameState = GetWDGameState())
	{
		// Everyone on a team gets the result and its experience, bots aside
		const int32 WinningTeam = WDGameState->GetWinningTeam();
		for (APlayerState* Player : WDGameState->PlayerArray)
		{
			AWDPlayerState* WDPlayer = Cast<AWDPlayerState>(Player);
			if (!WDPlayer || WDPlayer->IsABot() || WDPlayer->GetTeamIndex() == INDEX_NONE)
			{
				continue;
			}
			FWDMatchProgress Result;
			Result.Result = WinningTeam == INDEX_NONE ? EWDMatchResult::Draw
				: WDPlayer->GetTeamIndex() == WinningTeam ? EWDMatchResult::Victory : EWDMatchResult::Defeat;
			Result.Experience = MatchExperience + (Result.Result == EWDMatchResult::Victory ? VictoryExperience : 0);
			WDPlayer->AddMatchProgress(Result);
			UE_LOGF(LogMultiFPS, Log, "%ls: %d experience this match, level %d", *WDPlayer->GetPlayerName(), WDPlayer->GetMatchProgress().Experience, WDPlayer->GetPlayerLevel());
		}

		WDGameState->SetPhaseEndTime(GetWorld()->GetTimeSeconds() + PostMatchDuration);
	}
	TimerManager.SetTimer(RestartTimer, this, &ThisClass::FinishMatch, FMath::Max(PostMatchDuration, KINDA_SMALL_NUMBER), false);
}

void AWDGameMode::FinishMatch()
{
	const FString Lobby = UWDMapSettings::GetMapName(GetDefault<UWDMapSettings>()->LobbyMap);
	if (bFromLobby && !Lobby.IsEmpty())
	{
		UE_LOGF(LogMultiFPS, Log, "Match over; back to the lobby");
		GetWorld()->ServerTravel(Lobby + TEXT("?listen"));
		return;
	}
	RestartGame();
}

void AWDGameMode::FinishMatch(int32 WinningTeam)
{
	if (!IsMatchInProgress())
	{
		return;
	}

	if (AWDGameState* WDGameState = GetWDGameState())
	{
		WDGameState->SetWinningTeam(WinningTeam);
	}
	UE_LOGF(LogMultiFPS, Log, "Match over: %ls", WinningTeam == INDEX_NONE ? TEXT("draw") : *(AWDGameState::GetTeamName(WinningTeam).ToString() + TEXT(" wins")));
	EndMatch();
}

int32 AWDGameMode::GetDefendingTeam() const
{
	const AWDGameState* WDGameState = GetWDGameState();
	return WDGameState ? GetOpponent(WDGameState->GetRound().AttackingTeam) : INDEX_NONE;
}

int32 AWDGameMode::GetAttackingTeam(int32 Number) const
{
	const int32 RegulationRounds = 2 * Rules.RoundsPerHalf;
	const int32 Swaps = Number <= RegulationRounds ? (Number - 1) / Rules.RoundsPerHalf : Number - RegulationRounds - 1;
	return (FirstAttackers + Swaps) % NumTeams;
}

void AWDGameMode::StartRound()
{
	AWDGameState* WDGameState = GetWDGameState();
	if (!WDGameState || !IsMatchInProgress())
	{
		return;
	}
	FTimerManager& TimerManager = GetWorldTimerManager();
	TimerManager.ClearTimer(RoundTimer);

	const FWDRoundInfo Previous = WDGameState->GetRound();
	FWDRoundInfo Next;
	Next.Phase = EWDRoundPhase::Buy;
	Next.Number = Previous.Number + 1;
	Next.AttackingTeam = GetAttackingTeam(Next.Number);
	Next.bOvertime = Rules.bOvertime && Next.Number > 2 * Rules.RoundsPerHalf;
	// Set first: the spawns below go by the new sides, and PlayerCanRestart by the buy phase
	const double Now = GetWorld()->GetTimeSeconds();
	WDGameState->SetRound(Next, Now + Rules.BuyTime);

	// Weapons carry over within a half; on a side swap everyone starts afresh, with the half's money
	const bool bFreshStart = Previous.Number == 0 || Next.AttackingTeam != Previous.AttackingTeam;
	if (bFreshStart)
	{
		for (int32& Streak : LossStreaks)
		{
			Streak = 0;
		}
	}

	TArray<AController*> Fighters;
	for (FConstControllerIterator It = GetWorld()->GetControllerIterator(); It; ++It)
	{
		AController* Controller = It->Get();
		const AWDPlayerState* WDPlayerState = Controller ? Controller->GetPlayerState<AWDPlayerState>() : nullptr;
		if (WDPlayerState && !WDPlayerState->IsOnlyASpectator() && WDPlayerState->GetTeamIndex() != INDEX_NONE)
		{
			Fighters.Add(Controller);
		}
	}

	if (AWDBomb* OldBomb = WDGameState->GetBomb())
	{
		WDGameState->SetBomb(nullptr);
		OldBomb->Destroy();
	}
	for (TActorIterator<AWDWeaponPickup> It(GetWorld()); It; ++It)
	{
		It->Destroy();
	}
	for (TActorIterator<AWDShieldWall> It(GetWorld()); It; ++It)
	{
		It->Destroy();
	}

	// The last round's bodies go, with any soldier that does not carry over
	for (AController* Controller : Fighters)
	{
		APawn* Pawn = Controller->GetPawn();
		const AWDCharacter* Soldier = Cast<AWDCharacter>(Pawn);
		if (Pawn && (bFreshStart || !Soldier || Soldier->IsDead()))
		{
			Controller->UnPossess();
			Pawn->Destroy();
		}
	}
	for (TActorIterator<AWDCharacter> It(GetWorld()); It; ++It)
	{
		if (It->IsDead() && !It->GetController())
		{
			It->Destroy();
		}
	}

	for (AController* Controller : Fighters)
	{
		if (AWDPlayerState* WDPlayerState = Controller->GetPlayerState<AWDPlayerState>())
		{
			WDPlayerState->ResetVitals();
			if (bFreshStart)
			{
				WDPlayerState->SetMoney(Next.bOvertime ? Rules.OvertimeMoney : Rules.StartingMoney);
				WDPlayerState->ResetAbilityCharges();
				WDPlayerState->SetArmor(0.f, 0.f);
			}
		}
		APawn* Survivor = Controller->GetPawn();
		if (!Survivor)
		{
			RestartPlayer(Controller);
			continue;
		}
		// Back to the side's spawn, facing the way it faces
		if (const AActor* Start = ChoosePlayerStart(Controller))
		{
			const FRotator Facing(0.f, Start->GetActorRotation().Yaw, 0.f);
			Survivor->TeleportTo(Start->GetActorLocation(), Facing, false, true);
			Controller->SetControlRotation(Facing);
			if (APlayerController* PlayerController = Cast<APlayerController>(Controller))
			{
				PlayerController->ClientSetRotation(Facing, true);
			}
		}
	}

	for (AController* Controller : Fighters)
	{
		if (AWDCharacter* Soldier = Cast<AWDCharacter>(Controller->GetPawn()))
		{
			GrantRoundAbilityCharges(*Soldier);
		}
		if (AWDBotController* Bot = Cast<AWDBotController>(Controller))
		{
			Bot->BuyWeapons();
		}
	}
	SpawnBomb();

	UE_LOGF(LogMultiFPS, Log, "Round %d%ls: %ls attacks", Next.Number, Next.bOvertime ? TEXT(" (overtime)") : TEXT(""),
		*AWDGameState::GetTeamName(Next.AttackingTeam).ToString());
	TimerManager.SetTimer(RoundTimer, this, &ThisClass::BeginCombat, FMath::Max(Rules.BuyTime, KINDA_SMALL_NUMBER), false);
}

void AWDGameMode::BeginCombat()
{
	AWDGameState* WDGameState = GetWDGameState();
	if (!WDGameState || !WDGameState->IsBuyPhase())
	{
		return;
	}
	// Bought weapons and armor can only be sold back while buying
	for (TActorIterator<AWDWeapon> It(GetWorld()); It; ++It)
	{
		It->SetPurchase(0, nullptr);
	}
	for (APlayerState* Player : GameState->PlayerArray)
	{
		if (AWDPlayerState* WDPlayer = Cast<AWDPlayerState>(Player))
		{
			WDPlayer->SetArmorPurchase(INDEX_NONE);
		}
	}

	FWDRoundInfo Next = WDGameState->GetRound();
	Next.Phase = EWDRoundPhase::Combat;
	WDGameState->SetRound(Next, GetWorld()->GetTimeSeconds() + Rules.RoundTime);
	GetWorldTimerManager().SetTimer(RoundTimer, this, &ThisClass::HandleRoundTimeUp, Rules.RoundTime, false);

	// A team may have emptied out while buying
	CheckElimination();
}

void AWDGameMode::HandleRoundTimeUp()
{
	if (GetWDGameState())
	{
		EndRound(GetDefendingTeam(), EWDRoundEndReason::TimeUp);
	}
}

void AWDGameMode::CheckElimination()
{
	const AWDGameState* WDGameState = GetWDGameState();
	if (!IsMatchInProgress() || !WDGameState || WDGameState->GetRound().Phase != EWDRoundPhase::Combat)
	{
		return;
	}

	int32 Members[NumTeams] = {};
	int32 Living[NumTeams] = {};
	for (FConstControllerIterator It = GetWorld()->GetControllerIterator(); It; ++It)
	{
		const AController* Controller = It->Get();
		const AWDPlayerState* WDPlayerState = Controller ? Controller->GetPlayerState<AWDPlayerState>() : nullptr;
		const int32 Team = WDPlayerState && !WDPlayerState->IsOnlyASpectator() ? WDPlayerState->GetTeamIndex() : INDEX_NONE;
		if (Team < 0 || Team >= NumTeams)
		{
			continue;
		}
		++Members[Team];
		const AWDCharacter* Soldier = GetSoldierOf(*Controller);
		if (Soldier && !Soldier->IsDead())
		{
			++Living[Team];
		}
	}

	// A team nobody plays on cannot lose by elimination; when both go down together the defenders hold.
	// After a plant the defenders still have to defuse, however many attackers are left.
	const int32 Defenders = GetDefendingTeam();
	const int32 Attackers = GetOpponent(Defenders);
	const bool bAttackersOut = Members[Attackers] > 0 && Living[Attackers] == 0 && !WDGameState->GetRound().bBombPlanted;
	const bool bDefendersOut = Members[Defenders] > 0 && Living[Defenders] == 0;
	if (bAttackersOut)
	{
		EndRound(Defenders, EWDRoundEndReason::Eliminated);
	}
	else if (bDefendersOut)
	{
		EndRound(Attackers, EWDRoundEndReason::Eliminated);
	}
}

void AWDGameMode::EndRound(int32 Winner, EWDRoundEndReason Reason)
{
	AWDGameState* WDGameState = GetWDGameState();
	if (!IsMatchInProgress() || !WDGameState || WDGameState->GetRound().Phase != EWDRoundPhase::Combat)
	{
		return;
	}

	if (AWDBomb* Bomb = WDGameState->GetBomb())
	{
		Bomb->Freeze();
	}
	WDGameState->AddRoundRecord({ Winner, Reason });
	WDGameState->AddTeamScore(Winner, 1);
	PayRoundIncome(Winner);
	// Both one round short: the match goes on until a team leads by two
	if (Rules.bOvertime)
	{
		const int32 Lower = FMath::Min(WDGameState->GetTeamScore(0), WDGameState->GetTeamScore(1));
		if (Lower >= Rules.RoundsToWin - 1)
		{
			WDGameState->SetScoreToWin(FMath::Max(WDGameState->GetScoreToWin(), Lower + 2));
		}
	}

	FWDRoundInfo Next = WDGameState->GetRound();
	Next.Phase = EWDRoundPhase::RoundEnd;
	Next.Winner = Winner;
	Next.EndReason = Reason;
	WDGameState->SetRound(Next, GetWorld()->GetTimeSeconds() + Rules.RoundEndTime);
	UE_LOGF(LogMultiFPS, Log, "Round %d to %ls (%ls): %d - %d", Next.Number, *AWDGameState::GetTeamName(Winner).ToString(),
		*UEnum::GetDisplayValueAsText(Reason).ToString(), WDGameState->GetTeamScore(0), WDGameState->GetTeamScore(1));

	GetWorldTimerManager().SetTimer(RoundTimer, this, &ThisClass::HandleRoundEndOver, FMath::Max(Rules.RoundEndTime, KINDA_SMALL_NUMBER), false);
}

void AWDGameMode::SpawnBomb()
{
	AWDGameState* WDGameState = GetWDGameState();
	if (!WDGameState || !BombClass || !AWDBombSite::HasAny(GetWorld()))
	{
		return;
	}

	TArray<AWDCharacter*> Candidates;
	for (TActorIterator<AWDCharacter> It(GetWorld()); It; ++It)
	{
		const AWDPlayerState* WDPlayerState = It->GetPlayerState<AWDPlayerState>();
		if (!It->IsDead() && WDPlayerState && WDGameState->IsAttacking(WDPlayerState->GetTeamIndex()))
		{
			Candidates.Add(*It);
		}
	}
	if (Candidates.IsEmpty())
	{
		return;
	}
	AWDCharacter* Carrier = Candidates[FMath::RandRange(0, Candidates.Num() - 1)];

	FActorSpawnParameters SpawnParams;
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AWDBomb* Bomb = GetWorld()->SpawnActor<AWDBomb>(BombClass, Carrier->GetActorTransform(), SpawnParams);
	if (!Bomb)
	{
		return;
	}
	WDGameState->SetBomb(Bomb);
	Bomb->GiveTo(*Carrier);
}

void AWDGameMode::HandleBombPlanted(AWDBomb& Bomb, AWDCharacter& Planter)
{
	AWDGameState* WDGameState = GetWDGameState();
	if (!IsMatchInProgress() || !WDGameState || WDGameState->GetRound().Phase != EWDRoundPhase::Combat)
	{
		return;
	}

	// The fuse takes over from the round time
	FWDRoundInfo Next = WDGameState->GetRound();
	Next.bBombPlanted = true;
	WDGameState->SetRound(Next, Bomb.GetDetonateTime());
	GetWorldTimerManager().ClearTimer(RoundTimer);

	for (APlayerState* Player : GameState->PlayerArray)
	{
		AWDPlayerState* WDPlayer = Cast<AWDPlayerState>(Player);
		if (WDPlayer && WDGameState->IsAttacking(WDPlayer->GetTeamIndex()))
		{
			RewardPlayer(WDPlayer, EWDRewardReason::BombPlanted);
		}
	}
	AWDPlayerState* PlanterState = Planter.GetPlayerState<AWDPlayerState>();
	AddUltimatePoints(PlanterState, UltimatePointsPerBombObjective);
	UE_LOGF(LogMultiFPS, Log, "Bomb planted by %ls", PlanterState ? *PlanterState->GetPlayerName() : *Planter.GetName());
}

void AWDGameMode::HandleBombDefused(AWDBomb& Bomb, AWDCharacter& Defuser)
{
	AddUltimatePoints(Defuser.GetPlayerState<AWDPlayerState>(), UltimatePointsPerBombObjective);
	if (GetWDGameState())
	{
		EndRound(GetDefendingTeam(), EWDRoundEndReason::Defused);
	}
}

void AWDGameMode::HandleBombDetonated(AWDBomb& Bomb)
{
	if (const AWDGameState* WDGameState = GetWDGameState())
	{
		EndRound(WDGameState->GetRound().AttackingTeam, EWDRoundEndReason::Detonated);
	}
}

void AWDGameMode::HandleRoundEndOver()
{
	const AWDGameState* WDGameState = GetWDGameState();
	if (!WDGameState)
	{
		return;
	}
	for (int32 Team = 0; Team < NumTeams; ++Team)
	{
		if (WDGameState->GetTeamScore(Team) >= WDGameState->GetScoreToWin())
		{
			FinishMatch(Team);
			return;
		}
	}
	if (Rules.MaxRounds > 0 && WDGameState->GetRound().Number >= Rules.MaxRounds)
	{
		const int32 Lead = WDGameState->GetTeamScore(0) - WDGameState->GetTeamScore(1);
		FinishMatch(Lead > 0 ? 0 : Lead < 0 ? 1 : INDEX_NONE);
		return;
	}
	StartRound();
}

AWDGameState* AWDGameMode::GetWDGameState() const
{
	return GetGameState<AWDGameState>();
}

void AWDGameMode::CharacterDied(AWDCharacter* Victim, AActor* DamageInstigator, AActor* DamageCauser)
{
	if (!Victim)
	{
		return;
	}

	if (AWDBomb* Bomb = GetWDGameState() ? GetWDGameState()->GetBomb() : nullptr)
	{
		Bomb->HandleCharacterDied(*Victim);
	}

	AWDPlayerState* VictimState = Victim->GetPlayerState<AWDPlayerState>();
	// The bomb's blast is nobody's kill
	const bool bBomb = Cast<AWDBomb>(DamageCauser) != nullptr;
	AWDPlayerState* KillerState = bBomb ? nullptr : Cast<AWDPlayerState>(DamageInstigator);
	if (!KillerState && !bBomb)
	{
		if (const APawn* KillerPawn = Cast<APawn>(DamageInstigator))
		{
			KillerState = KillerPawn->GetPlayerState<AWDPlayerState>();
		}
	}

	if (VictimState)
	{
		VictimState->AddDeath();
		VictimState->SetAlive(false);
		// Ability charges are kept for the next soldier; armor is lost with the body
		VictimState->SaveAbilityCharges(*Victim->GetEquipment());
		VictimState->SetArmorPurchase(INDEX_NONE);
		VictimState->SetArmor(0.f, 0.f);
	}
	// The best of the body's weapons is left for anyone to take
	if (!AWDWeaponPickup::Drop(*Victim, EWDWeaponSlot::Primary, false))
	{
		AWDWeaponPickup::Drop(*Victim, EWDWeaponSlot::Secondary, false);
	}

	const bool bHeadshot = !bBomb && Victim->WasLastHitHeadshot();
	// No credit for suicide or a teamkill
	const bool bCountsAsKill = KillerState && KillerState != VictimState
		&& (!VictimState || KillerState->GetGenericTeamId() != VictimState->GetGenericTeamId());
	if (bCountsAsKill)
	{
		KillerState->AddKill(bHeadshot);
		RewardPlayer(KillerState, EWDRewardReason::Kill);
		AddUltimatePoints(KillerState, UltimatePointsPerKill);
	}
	// An assist for every other enemy who hurt the victim
	for (const TWeakObjectPtr<AWDPlayerState>& Attacker : Victim->GetAttackers())
	{
		AWDPlayerState* AttackerState = Attacker.Get();
		if (AttackerState && AttackerState != KillerState && AttackerState != VictimState
			&& (!VictimState || AttackerState->GetGenericTeamId() != VictimState->GetGenericTeamId()))
		{
			AttackerState->AddAssist();
		}
	}
	AddUltimatePoints(VictimState, UltimatePointsPerDeath);

	UE_LOGF(LogMultiFPS, Log, "%ls killed by %ls%ls",
		VictimState ? *VictimState->GetPlayerName() : *Victim->GetName(),
		KillerState ? *KillerState->GetPlayerName() : TEXT("nothing"), bHeadshot ? TEXT(" (headshot)") : TEXT(""));

	FWDKillfeedEntry Entry;
	Entry.VictimName = VictimState ? VictimState->GetPlayerName() : Victim->GetName();
	Entry.VictimTeam = VictimState ? VictimState->GetTeamIndex() : INDEX_NONE;
	if (KillerState && KillerState != VictimState)
	{
		Entry.KillerName = KillerState->GetPlayerName();
		Entry.KillerTeam = KillerState->GetTeamIndex();
	}
	Entry.Cause = ClassifyDamageCauser(DamageCauser, Entry.WeaponName);
	Entry.bHeadshot = bHeadshot;
	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		if (AWDPlayerController* PlayerController = Cast<AWDPlayerController>(It->Get()))
		{
			PlayerController->ClientAddKillfeedEntry(Entry);
		}
	}

	if (VictimState)
	{
		NotifySpectatorsOfLoss(VictimState);
	}

	// The dead watch a living teammate until the round is over
	AController* Controller = Victim->GetController();
	if (AWDPlayerController* PlayerController = Cast<AWDPlayerController>(Controller))
	{
		PlayerController->BeginSpectating();
		// Uneven teams wait for a player of the largest one to die
		BalanceTeams(Controller);
	}

	CheckElimination();
}

void AWDGameMode::NotifySpectatorsOfLoss(const AWDPlayerState* LostPlayer)
{
	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		AWDPlayerController* Spectator = Cast<AWDPlayerController>(It->Get());
		if (Spectator && Spectator->GetSpectatedPlayer() == LostPlayer)
		{
			Spectator->HandleSpectatedPlayerLost();
		}
	}
}

EWDDeathCause AWDGameMode::ClassifyDamageCauser(const AActor* DamageCauser, FText& OutWeaponName)
{
	OutWeaponName = FText::GetEmpty();
	if (const AWDBomb* Bomb = Cast<AWDBomb>(DamageCauser))
	{
		OutWeaponName = Bomb->DisplayName;
		return EWDDeathCause::Weapon;
	}
	// Grenades are named after what threw them
	if (const AWDProjectile* Projectile = Cast<AWDProjectile>(DamageCauser))
	{
		const TSubclassOf<AWDWeapon> WeaponClass = Projectile->GetSourceWeaponClass();
		if (!WeaponClass)
		{
			return EWDDeathCause::Unknown;
		}
		OutWeaponName = GetDefault<AWDWeapon>(WeaponClass)->DisplayName;
		return EWDDeathCause::Weapon;
	}
	// Bullets and melee name the attacker's pawn as the causer; it still holds the weapon
	const AWDWeapon* Weapon = Cast<AWDWeapon>(DamageCauser);
	if (const AWDCharacter* Character = Cast<AWDCharacter>(DamageCauser))
	{
		Weapon = Character->GetEquipment() ? Character->GetEquipment()->GetCurrentWeapon() : nullptr;
	}
	if (Weapon)
	{
		OutWeaponName = Weapon->DisplayName;
		return EWDDeathCause::Weapon;
	}
	return EWDDeathCause::Unknown;
}
