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

void AWDGameMode::GiveAbilities(AWDCharacter& Character)
{
	AWDPlayerState* WDPlayerState = Character.GetPlayerState<AWDPlayerState>();
	if (!WDPlayerState)
	{
		return;
	}
	if (!WDPlayerState->GetAgent())
	{
		// Joined after the agent select
		const UWDAgentDefinition* Agent = PickAgentFor(*WDPlayerState);
		if (!Agent)
		{
			UE_LOGF(LogMultiFPS, Warning, "No agent for %ls, nor default agent %ls; no abilities", *Character.GetName(), *DefaultAgent.ToString());
			return;
		}
		WDPlayerState->SetAgent(Agent);
	}

	for (const FWDAgentAbility& Ability : WDPlayerState->GetAgent()->Abilities)
	{
		if (AWDWeapon* Weapon = Character.GetEquipment()->GiveWeapon(Ability.WeaponClass, false))
		{
			Weapon->SetRecharge(Ability.RechargeTime, Ability.ChargesPerRound);
			Weapon->SetAmmo(WDPlayerState->GetSavedAbilityCharges(Weapon->Slot));
		}
	}
	ChargeUltimate(*WDPlayerState);
}

void AWDGameMode::AddUltimatePoints(AWDPlayerState* Player, int32 Points)
{
	const UWDAgentDefinition* Agent = Player ? Player->GetAgent() : nullptr;
	const int32 Cost = Agent ? Agent->GetUltimateCost() : 0;
	if (Points <= 0 || Cost <= 0)
	{
		return;
	}
	Player->SetUltimatePoints(FMath::Min(Player->GetUltimatePoints() + Points, Cost));
	ChargeUltimate(*Player);
}

void AWDGameMode::ChargeUltimate(AWDPlayerState& Player)
{
	const UWDAgentDefinition* Agent = Player.GetAgent();
	const AWDCharacter* Character = Player.GetPawn<AWDCharacter>();
	if (!Agent || !Character || Character->IsDead() || Agent->GetUltimateCost() <= 0 || Player.GetUltimatePoints() < Agent->GetUltimateCost())
	{
		return;
	}
	AWDWeapon* Ultimate = Character->GetEquipment()->GetWeapon(EWDWeaponSlot::Ultimate);
	if (Ultimate && Ultimate->GetAmmo() == 0)
	{
		Ultimate->SetAmmo(1);
	}
}

void AWDGameMode::GrantRoundAbilityCharges(AWDCharacter& Character)
{
	const AWDPlayerState* WDPlayerState = Character.GetPlayerState<AWDPlayerState>();
	const UWDAgentDefinition* Agent = WDPlayerState ? WDPlayerState->GetAgent() : nullptr;
	if (!Agent || Character.IsDead())
	{
		return;
	}
	for (const FWDAgentAbility& Ability : Agent->Abilities)
	{
		AWDWeapon* Weapon = Ability.WeaponClass ? Character.GetEquipment()->GetWeapon(GetDefault<AWDWeapon>(Ability.WeaponClass)->Slot) : nullptr;
		if (Weapon && Weapon->GetAmmo() < Ability.ChargesPerRound)
		{
			Weapon->SetAmmo(Ability.ChargesPerRound);
		}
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

void AWDGameMode::LoadAgents()
{
	TArray<TObjectPtr<const UWDAgentDefinition>> Loaded;
	for (const TSoftObjectPtr<UWDAgentDefinition>& Agent : Agents)
	{
		if (const UWDAgentDefinition* Definition = Agent.LoadSynchronous())
		{
			Loaded.AddUnique(Definition);
		}
		else
		{
			UE_LOGF(LogMultiFPS, Warning, "Agent %ls not found", *Agent.ToString());
		}
	}
	if (AWDGameState* WDGameState = GetWDGameState())
	{
		WDGameState->SetAgents(MoveTemp(Loaded));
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

void AWDGameMode::StartAgentSelect()
{
	AWDGameState* WDGameState = GetWDGameState();
	if (!WDGameState || !IsMatchInProgress())
	{
		return;
	}
	if (Rules.AgentSelectTime <= 0.f || WDGameState->GetAgents().Num() < 2)
	{
		EndAgentSelect();
		return;
	}

	FWDRoundInfo Select;
	Select.Phase = EWDRoundPhase::AgentSelect;
	Select.AttackingTeam = GetAttackingTeam(1);
	WDGameState->SetRound(Select, GetWorld()->GetTimeSeconds() + Rules.AgentSelectTime);
	GetWorldTimerManager().SetTimer(RoundTimer, this, &ThisClass::EndAgentSelect, Rules.AgentSelectTime, false);
}

void AWDGameMode::EndAgentSelect()
{
	AssignAgents();
	StartRound();
}

bool AWDGameMode::ChooseAgent(AWDPlayerState& Player, const UWDAgentDefinition* Agent)
{
	const AWDGameState* WDGameState = GetWDGameState();
	if (!WDGameState || !WDGameState->IsAgentSelectPhase() || !WDGameState->CanChooseAgent(&Player, Agent))
	{
		return false;
	}
	Player.SetAgent(Agent);
	return true;
}

void AWDGameMode::ChangeAgent(AWDPlayerState& Player, const UWDAgentDefinition* Agent)
{
	if (!Agent || Player.GetAgent() == Agent)
	{
		return;
	}
	Player.SetAgent(Agent);
	Player.SetUltimatePoints(0);

	AWDCharacter* Soldier = Cast<AWDCharacter>(Player.GetPawn());
	if (Soldier && !Soldier->IsDead())
	{
		for (int32 Slot = static_cast<int32>(EWDWeaponSlot::Ability1); Slot < static_cast<int32>(EWDWeaponSlot::MAX); ++Slot)
		{
			Soldier->GetEquipment()->RemoveWeapon(static_cast<EWDWeaponSlot>(Slot));
		}
		GiveAbilities(*Soldier);
	}
}

void AWDGameMode::AssignAgents()
{
	const AWDGameState* WDGameState = GetWDGameState();
	if (!WDGameState)
	{
		return;
	}
	// One at a time, so each pick counts for the next teammate's
	for (APlayerState* Other : WDGameState->PlayerArray)
	{
		AWDPlayerState* WDPlayerState = Cast<AWDPlayerState>(Other);
		if (WDPlayerState && !WDPlayerState->GetAgent() && WDPlayerState->GetTeamIndex() != INDEX_NONE)
		{
			WDPlayerState->SetAgent(PickAgentFor(*WDPlayerState));
		}
	}
}

const UWDAgentDefinition* AWDGameMode::PickAgentFor(const AWDPlayerState& Player) const
{
	const AWDGameState* WDGameState = GetWDGameState();
	TArray<const UWDAgentDefinition*, TInlineAllocator<8>> Free;
	if (WDGameState)
	{
		for (const UWDAgentDefinition* Agent : WDGameState->GetAgents())
		{
			if (WDGameState->CanChooseAgent(&Player, Agent))
			{
				Free.Add(Agent);
			}
		}
	}
	return Free.IsEmpty() ? DefaultAgent.LoadSynchronous() : Free[FMath::RandHelper(Free.Num())];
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
	if (const AWDGameState* WDGameState = GetWDGameState())
	{
		EndRound((WDGameState->GetRound().AttackingTeam + 1) % NumTeams, EWDRoundEndReason::TimeUp);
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
	const int32 Defenders = (WDGameState->GetRound().AttackingTeam + 1) % NumTeams;
	const bool bAttackersOut = Members[1 - Defenders] > 0 && Living[1 - Defenders] == 0 && !WDGameState->GetRound().bBombPlanted;
	const bool bDefendersOut = Members[Defenders] > 0 && Living[Defenders] == 0;
	if (bAttackersOut)
	{
		EndRound(Defenders, EWDRoundEndReason::Eliminated);
	}
	else if (bDefendersOut)
	{
		EndRound(1 - Defenders, EWDRoundEndReason::Eliminated);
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

void AWDGameMode::PayRoundIncome(int32 Winner)
{
	for (int32 Team = 0; Team < NumTeams; ++Team)
	{
		LossStreaks[Team] = Team == Winner ? 0 : LossStreaks[Team] + 1;
	}
	for (APlayerState* Player : GameState->PlayerArray)
	{
		AWDPlayerState* WDPlayer = Cast<AWDPlayerState>(Player);
		const int32 Team = WDPlayer ? WDPlayer->GetTeamIndex() : INDEX_NONE;
		if (Team < 0 || Team >= NumTeams)
		{
			continue;
		}
		if (Team == Winner)
		{
			PayPlayer(WDPlayer, EWDRewardReason::RoundWon, RoundWinReward);
		}
		else
		{
			const int32 Bonuses = FMath::Clamp(LossStreaks[Team] - 1, 0, MaxLossStreakBonuses);
			PayPlayer(WDPlayer, EWDRewardReason::RoundLost, RoundLossReward + Bonuses * LossStreakBonus);
		}
	}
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
	if (const AWDGameState* WDGameState = GetWDGameState())
	{
		EndRound((WDGameState->GetRound().AttackingTeam + 1) % NumTeams, EWDRoundEndReason::Defused);
	}
}

void AWDGameMode::HandleBombDetonated(AWDBomb& Bomb)
{
	if (const AWDGameState* WDGameState = GetWDGameState())
	{
		EndRound(WDGameState->GetRound().AttackingTeam, EWDRoundEndReason::Detonated);
	}
}

EWDBuyResult AWDGameMode::BuyWeapon(AWDCharacter& Character, TSubclassOf<AWDWeapon> WeaponClass)
{
	const AWDGameState* WDGameState = GetWDGameState();
	AWDPlayerState* Buyer = Character.GetPlayerState<AWDPlayerState>();
	if (!WDGameState || !WDGameState->IsBuyPhase())
	{
		return EWDBuyResult::NotBuyPhase;
	}
	if (!Buyer || Character.IsDead())
	{
		return EWDBuyResult::NotAlive;
	}
	const UWDWeaponCatalog* Catalog = WDGameState->GetWeaponCatalog();
	const FWDWeaponShopItem* Item = Catalog && WeaponClass ? Catalog->FindItem(WeaponClass) : nullptr;
	if (!Item)
	{
		return EWDBuyResult::NotForSale;
	}

	UWDEquipmentComponent* Equipment = Character.GetEquipment();
	const AWDWeapon* Carried = Equipment->GetWeapon(GetDefault<AWDWeapon>(WeaponClass)->Slot);
	if (Carried && Carried->GetClass() == WeaponClass)
	{
		return EWDBuyResult::AlreadyOwned;
	}
	// A weapon bought this buy phase is paid back, and what it replaced stays the one a sale gives back
	const int32 Refund = Carried ? Carried->GetRefundPrice() : 0;
	const TSubclassOf<AWDWeapon> Replaced = !Carried ? nullptr : Refund > 0 ? Carried->GetReplacedClass() : TSubclassOf<AWDWeapon>(Carried->GetClass());
	if (Buyer->GetMoney() + Refund < Item->Price)
	{
		return EWDBuyResult::NotEnoughMoney;
	}

	Buyer->SetMoney(Buyer->GetMoney() + Refund - Item->Price);
	if (AWDWeapon* Weapon = Equipment->GiveWeapon(WeaponClass))
	{
		Weapon->SetPurchase(Item->Price, Replaced);
	}
	return EWDBuyResult::Bought;
}

EWDBuyResult AWDGameMode::SellWeapon(AWDCharacter& Character, EWDWeaponSlot Slot)
{
	const AWDGameState* WDGameState = GetWDGameState();
	AWDPlayerState* Seller = Character.GetPlayerState<AWDPlayerState>();
	if (!WDGameState || !WDGameState->IsBuyPhase())
	{
		return EWDBuyResult::NotBuyPhase;
	}
	if (!Seller || Character.IsDead())
	{
		return EWDBuyResult::NotAlive;
	}

	UWDEquipmentComponent* Equipment = Character.GetEquipment();
	const AWDWeapon* Weapon = Equipment->GetWeapon(Slot);
	const int32 Refund = Weapon ? Weapon->GetRefundPrice() : 0;
	if (Refund <= 0)
	{
		return EWDBuyResult::NothingToSell;
	}
	const TSubclassOf<AWDWeapon> Replaced = Weapon->GetReplacedClass();
	Seller->SetMoney(Seller->GetMoney() + Refund);
	if (Replaced)
	{
		Equipment->GiveWeapon(Replaced);
	}
	else
	{
		Equipment->RemoveWeapon(Slot);
	}
	return EWDBuyResult::Sold;
}

EWDBuyResult AWDGameMode::BuyArmor(AWDCharacter& Character, int32 Index)
{
	const AWDGameState* WDGameState = GetWDGameState();
	AWDPlayerState* Buyer = Character.GetPlayerState<AWDPlayerState>();
	if (!WDGameState || !WDGameState->IsBuyPhase())
	{
		return EWDBuyResult::NotBuyPhase;
	}
	if (!Buyer || Character.IsDead())
	{
		return EWDBuyResult::NotAlive;
	}
	const UWDWeaponCatalog* Catalog = WDGameState->GetWeaponCatalog();
	if (!Catalog || !Catalog->Armors.IsValidIndex(Index))
	{
		return EWDBuyResult::NotForSale;
	}
	const FWDArmorShopItem& Item = Catalog->Armors[Index];

	// Armor bought this buy phase is paid back, and the armor before it stays the one a sale gives back
	if (Buyer->GetPurchasedArmorIndex() != INDEX_NONE)
	{
		const int32 Purchased = Buyer->GetPurchasedArmorIndex();
		const int32 Refund = Catalog->Armors.IsValidIndex(Purchased) ? Catalog->Armors[Purchased].Price : 0;
		if (Purchased == Index)
		{
			return EWDBuyResult::AlreadyOwned;
		}
		if (Buyer->GetMoney() + Refund < Item.Price)
		{
			return EWDBuyResult::NotEnoughMoney;
		}
		Buyer->SetMoney(Buyer->GetMoney() + Refund);
		Buyer->UndoArmorPurchase();
	}
	if (Buyer->GetArmor() >= Item.Armor)
	{
		return EWDBuyResult::AlreadyOwned;
	}
	if (Buyer->GetMoney() < Item.Price)
	{
		return EWDBuyResult::NotEnoughMoney;
	}

	Buyer->SetMoney(Buyer->GetMoney() - Item.Price);
	Buyer->SetArmorPurchase(Index, Buyer->GetArmor(), Buyer->GetMaxArmor());
	Buyer->SetArmor(Item.Armor, Item.Armor);
	return EWDBuyResult::Bought;
}

EWDBuyResult AWDGameMode::SellArmor(AWDCharacter& Character)
{
	const AWDGameState* WDGameState = GetWDGameState();
	AWDPlayerState* Seller = Character.GetPlayerState<AWDPlayerState>();
	if (!WDGameState || !WDGameState->IsBuyPhase())
	{
		return EWDBuyResult::NotBuyPhase;
	}
	if (!Seller || Character.IsDead())
	{
		return EWDBuyResult::NotAlive;
	}
	const UWDWeaponCatalog* Catalog = WDGameState->GetWeaponCatalog();
	const int32 Purchased = Seller->GetPurchasedArmorIndex();
	if (!Catalog || !Catalog->Armors.IsValidIndex(Purchased))
	{
		return EWDBuyResult::NothingToSell;
	}
	Seller->SetMoney(Seller->GetMoney() + Catalog->Armors[Purchased].Price);
	Seller->UndoArmorPurchase();
	return EWDBuyResult::Sold;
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

void AWDGameMode::VoteSurrender(AController* Controller)
{
	AWDPlayerState* Voter = Controller ? Controller->GetPlayerState<AWDPlayerState>() : nullptr;
	const AWDGameState* WDGameState = GetWDGameState();
	const int32 Team = Voter ? Voter->GetTeamIndex() : INDEX_NONE;
	if (!WDGameState || !IsMatchInProgress() || Team < 0 || Team >= NumTeams)
	{
		return;
	}

	FSurrenderVote& Vote = SurrenderVotes[Team];
	Vote.Voters.RemoveAll([](const TWeakObjectPtr<AWDPlayerState>& Other) { return !Other.IsValid(); });
	Vote.Voters.AddUnique(Voter);
	if (!GetWorldTimerManager().IsTimerActive(Vote.Timer))
	{
		GetWorldTimerManager().SetTimer(Vote.Timer, FTimerDelegate::CreateUObject(this, &ThisClass::EndSurrenderVote, Team), SurrenderVoteTime, false);
	}

	// Every player on the team, bots aside
	TArray<AWDPlayerController*> Teammates;
	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		AWDPlayerController* Teammate = Cast<AWDPlayerController>(It->Get());
		const AWDPlayerState* TeammateState = Teammate ? Teammate->GetPlayerState<AWDPlayerState>() : nullptr;
		if (TeammateState && TeammateState->GetTeamIndex() == Team && !TeammateState->IsABot())
		{
			Teammates.Add(Teammate);
		}
	}
	const int32 Needed = Teammates.Num();
	const int32 Votes = Vote.Voters.Num();
	UE_LOGF(LogMultiFPS, Log, "%ls votes to surrender: %d of %d", *Voter->GetPlayerName(), Votes, Needed);
	for (AWDPlayerController* Teammate : Teammates)
	{
		Teammate->ClientSurrenderVote(static_cast<uint8>(Votes), static_cast<uint8>(Needed));
	}

	if (Votes >= Needed)
	{
		GetWorldTimerManager().ClearTimer(Vote.Timer);
		Vote.Voters.Reset();
		UE_LOGF(LogMultiFPS, Log, "%ls surrenders", *AWDGameState::GetTeamName(Team).ToString());
		FinishMatch(1 - Team);
	}
}

void AWDGameMode::EndSurrenderVote(int32 Team)
{
	SurrenderVotes[Team].Voters.Reset();
	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		AWDPlayerController* Teammate = Cast<AWDPlayerController>(It->Get());
		const AWDPlayerState* TeammateState = Teammate ? Teammate->GetPlayerState<AWDPlayerState>() : nullptr;
		if (TeammateState && TeammateState->GetTeamIndex() == Team)
		{
			Teammate->ClientSurrenderVote(0, 0);
		}
	}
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

void AWDGameMode::RewardPlayer(AWDPlayerState* Player, EWDRewardReason Reason)
{
	PayPlayer(Player, Reason, GetReward(Reason));
}

void AWDGameMode::PayPlayer(AWDPlayerState* Player, EWDRewardReason Reason, int32 Amount)
{
	if (!Player)
	{
		return;
	}

	// Counted and worth experience past the money cap too
	const FWDMatchProgress Progress = GetRewardProgress(Reason);
	Player->AddMatchProgress(Progress);

	const int32 OldMoney = Player->GetMoney();
	Player->SetMoney(FMath::Max(OldMoney, FMath::Min(OldMoney + Amount, MaxMoney)));
	const int32 Earned = Player->GetMoney() - OldMoney;
	if (Earned <= 0 && Progress.Experience <= 0)
	{
		return;
	}

	if (AWDPlayerController* PlayerController = Cast<AWDPlayerController>(Player->GetOwningController()))
	{
		PlayerController->ClientReceivedReward(Reason, Earned, Progress.Experience);
	}
}

int32 AWDGameMode::GetReward(EWDRewardReason Reason) const
{
	switch (Reason)
	{
	case EWDRewardReason::Kill:
		return KillReward;
	case EWDRewardReason::RoundWon:
		return RoundWinReward;
	case EWDRewardReason::RoundLost:
		return RoundLossReward;
	case EWDRewardReason::BombPlanted:
		return BombPlantReward;
	}
	return 0;
}

FWDMatchProgress AWDGameMode::GetRewardProgress(EWDRewardReason Reason) const
{
	FWDMatchProgress Progress;
	switch (Reason)
	{
	case EWDRewardReason::Kill:
		// Kills are counted on the player state
		Progress.Experience = KillExperience;
		break;
	default:
		break;
	}
	return Progress;
}

uint8 AWDGameMode::ChooseTeamFor(const AWDPlayerState* PlayerState) const
{
	// Joining a match from the lobby means joining its players against the bots
	if (bFromLobby)
	{
		return static_cast<uint8>(AWDLobbyGameMode::PlayersTeam);
	}

	TArray<int32> TeamCounts;
	TeamCounts.SetNumZeroed(NumTeams);

	for (const APlayerState* Other : GameState->PlayerArray)
	{
		const AWDPlayerState* OtherWD = Cast<AWDPlayerState>(Other);
		if (!OtherWD || OtherWD == PlayerState || OtherWD->IsABot())
		{
			continue;
		}

		const int32 OtherTeam = OtherWD->GetTeamIndex();
		if (TeamCounts.IsValidIndex(OtherTeam))
		{
			++TeamCounts[OtherTeam];
		}
	}

	int32 BestTeam = 0;
	for (int32 Team = 1; Team < NumTeams; ++Team)
	{
		if (TeamCounts[Team] < TeamCounts[BestTeam])
		{
			BestTeam = Team;
		}
	}
	return static_cast<uint8>(BestTeam);
}

void AWDGameMode::UpdateBots(const AController* Leaving)
{
	if (HasMatchEnded() || !GameState)
	{
		return;
	}

	const APlayerState* LeavingState = Leaving ? Leaving->PlayerState.Get() : nullptr;
	TArray<int32> PlayerCounts;
	PlayerCounts.SetNumZeroed(NumTeams);
	bool bAnyPlayer = false;
	for (const APlayerState* Other : GameState->PlayerArray)
	{
		const AWDPlayerState* OtherWD = Cast<AWDPlayerState>(Other);
		if (!OtherWD || OtherWD->IsABot() || OtherWD == LeavingState || OtherWD->IsOnlyASpectator())
		{
			continue;
		}
		bAnyPlayer = true;
		if (PlayerCounts.IsValidIndex(OtherWD->GetTeamIndex()))
		{
			++PlayerCounts[OtherWD->GetTeamIndex()];
		}
	}

	TArray<TArray<AWDBotController*>> TeamBots;
	TeamBots.SetNum(NumTeams);
	TArray<AWDBotController*> Strays;
	for (AWDBotController* Bot : Bots)
	{
		const AWDPlayerState* BotState = Bot ? Bot->GetPlayerState<AWDPlayerState>() : nullptr;
		const int32 Team = BotState ? BotState->GetTeamIndex() : INDEX_NONE;
		if (TeamBots.IsValidIndex(Team))
		{
			TeamBots[Team].Add(Bot);
		}
		else
		{
			Strays.Add(Bot);
		}
	}
	for (AWDBotController* Stray : Strays)
	{
		RemoveBot(Stray);
	}

	// Bots keep players company; with nobody playing they would only hold the match open
	for (int32 Team = 0; Team < NumTeams; ++Team)
	{
		const int32 Wanted = bAnyPlayer ? FMath::Max(0, FMath::Min(BotFillTeamSize, MaxTeamSize) - PlayerCounts[Team]) : 0;
		TArray<AWDBotController*>& Current = TeamBots[Team];
		while (Current.Num() > Wanted)
		{
			RemoveBot(Current.Pop());
		}
		for (int32 Missing = Wanted - Current.Num(); Missing > 0; --Missing)
		{
			AddBot(static_cast<uint8>(Team));
		}
	}

	// A bot that left may have been its team's last one alive
	CheckElimination();
}

void AWDGameMode::AddBot(uint8 Team)
{
	FActorSpawnParameters SpawnParams;
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	SpawnParams.ObjectFlags |= RF_Transient;
	UClass* ControllerClass = BotControllerClass ? BotControllerClass.Get() : AWDBotController::StaticClass();
	AWDBotController* Bot = GetWorld()->SpawnActor<AWDBotController>(ControllerClass, SpawnParams);
	AWDPlayerState* BotState = Bot ? Bot->GetPlayerState<AWDPlayerState>() : nullptr;
	if (!BotState)
	{
		UE_LOGF(LogMultiFPS, Warning, "Could not add a bot to team %d", Team);
		if (Bot)
		{
			Bot->Destroy();
		}
		return;
	}
	Bots.Add(Bot);

	ChangeName(Bot, FString::Printf(TEXT("Bot %d"), NextBotNumber++), false);
	BotState->SetMoney(Rules.StartingMoney);
	BotState->SetGenericTeamId(FGenericTeamId(Team));
	UE_LOGF(LogMultiFPS, Log, "Added %ls to team %d", *BotState->GetPlayerName(), Team);

	// Like a player, it joins in a buy phase or waits for the next round
	if (const AWDGameState* WDGameState = GetWDGameState(); WDGameState && WDGameState->IsBuyPhase())
	{
		RestartPlayer(Bot);
	}
}

void AWDGameMode::RemoveBot(AWDBotController* Bot)
{
	if (!Bot)
	{
		return;
	}
	Bots.Remove(Bot);

	if (APawn* BotPawn = Bot->GetPawn())
	{
		Bot->UnPossess();
		BotPawn->Destroy();
	}
	// Logs the bot out, which takes it out of the game state
	Bot->Destroy();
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
