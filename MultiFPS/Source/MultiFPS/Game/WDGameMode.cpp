// Copyright Epic Games, Inc. All Rights Reserved.

#include "Game/WDGameMode.h"
#include "AI/WDBotController.h"
#include "Character/WDCharacter.h"
#include "Components/CapsuleComponent.h"
#include "EngineUtils.h"
#include "Game/WDControlZone.h"
#include "Game/WDGameState.h"
#include "Game/WDLobbyGameMode.h"
#include "Game/WDMapSettings.h"
#include "Kismet/GameplayStatics.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerStart.h"
#include "TimerManager.h"
#include "Player/WDPlayerController.h"
#include "Player/WDPlayerState.h"
#include "Squad/WDSquadComponent.h"
#include "UI/WDHUD.h"
#include "Vehicle/WDVehiclePad.h"
#include "Vehicle/WDVehiclePawn.h"
#include "Vehicle/WDVehicleSeatComponent.h"
#include "Vehicle/WDVehicleHealthComponent.h"
#include "MultiFPS.h"
#include "Weapon/WDEquipmentComponent.h"
#include "Weapon/WDProjectile.h"
#include "Weapon/WDLoadout.h"
#include "Weapon/WDWeaponCatalog.h"
#include "Weapon/WDWeapon.h"

namespace WDGameMode
{
	/** Seconds between attempts to respawn a vehicle whose spot is blocked. */
	constexpr float VehicleRespawnRetryDelay = 3.f;
}

AWDGameMode::AWDGameMode()
{
	DefaultPawnClass = AWDCharacter::StaticClass();
	PlayerControllerClass = AWDPlayerController::StaticClass();
	PlayerStateClass = AWDPlayerState::StaticClass();
	GameStateClass = AWDGameState::StaticClass();
	HUDClass = AWDHUD::StaticClass();
	BotControllerClass = AWDBotController::StaticClass();
	bUseSeamlessTravel = true;
	VehicleCatalog = TSoftObjectPtr<UWDVehicleCatalog>(FSoftObjectPath(TEXT("/Game/Data/DA_VehicleCatalog.DA_VehicleCatalog")));
	DefaultLoadout = TSoftObjectPtr<UWDLoadout>(FSoftObjectPath(TEXT("/Game/Data/DA_Loadout_Default.DA_Loadout_Default")));
	WeaponCatalog = TSoftObjectPtr<UWDWeaponCatalog>(FSoftObjectPath(TEXT("/Game/Data/DA_WeaponCatalog.DA_WeaponCatalog")));
}

void AWDGameMode::SetPlayerDefaults(APawn* PlayerPawn)
{
	Super::SetPlayerDefaults(PlayerPawn);

	AWDCharacter* Character = Cast<AWDCharacter>(PlayerPawn);
	if (!Character)
	{
		return;
	}

	// The player's pick, paid for now; what they carried before died with them
	AWDPlayerState* WDPlayerState = Character->GetPlayerState<AWDPlayerState>();
	const AWDGameState* WDGameState = GetWDGameState();
	const UWDWeaponCatalog* Catalog = WDGameState ? WDGameState->GetWeaponCatalog() : nullptr;
	AWDPlayerController* PlayerController = Cast<AWDPlayerController>(Character->GetController());
	if (WDPlayerState && Catalog && !WDPlayerState->GetLoadoutSelection().IsEmpty())
	{
		const TArray<TSubclassOf<AWDWeapon>>& Selection = WDPlayerState->GetLoadoutSelection();
		const int32 Price = Catalog->GetLoadoutPrice(Selection);
		// A pick the catalog no longer allows, as after a change to it, gets the default loadout unannounced
		if (Price != INDEX_NONE && Catalog->AreUnlocked(Selection, WDPlayerState->GetPlayerLevel()))
		{
			if (WDPlayerState->TrySpendMoney(Price))
			{
				Character->GetEquipment()->GiveWeapons(Selection);
				if (PlayerController && Price > 0)
				{
					PlayerController->ClientLoadoutCharged(Price, false);
				}
				return;
			}
			if (PlayerController)
			{
				PlayerController->ClientLoadoutCharged(Price, true);
			}
		}
	}

	const UWDLoadout* Loadout = DefaultLoadout.LoadSynchronous();
	if (!Loadout)
	{
		UE_LOGF(LogMultiFPS, Warning, "Default loadout %ls not found; %ls spawns unarmed", *DefaultLoadout.ToString(), *Character->GetName());
	}
	Character->GetEquipment()->GiveLoadout(Loadout);
}

void AWDGameMode::InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage)
{
	Super::InitGame(MapName, Options, ErrorMessage);

	bFromLobby = UGameplayStatics::HasOption(Options, AWDLobbyGameMode::FromLobbyOption);
}

void AWDGameMode::InitGameState()
{
	Super::InitGameState();

	LoadWeaponCatalog();
	if (AWDGameState* WDGameState = GetWDGameState())
	{
		WDGameState->SetTeamStartTagPrefix(TeamStartTagPrefix);
		WDGameState->SetMaxTeamImbalance(MaxTeamImbalance);
	}

	if (VehicleCatalog.IsNull())
	{
		return;
	}
	UWDVehicleCatalog* Catalog = VehicleCatalog.LoadSynchronous();
	if (!Catalog)
	{
		UE_LOGF(LogMultiFPS, Warning, "Vehicle catalog %ls not found; the shop sells nothing", *VehicleCatalog.ToString());
		return;
	}
	if (AWDGameState* WDGameState = GetWDGameState())
	{
		WDGameState->SetVehicleCatalog(Catalog);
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
	/** Controller's soldier: the character it controls, or the one driving the vehicle it controls. */
	AWDCharacter* GetSoldierOf(const AController& Controller)
	{
		APawn* Pawn = Controller.GetPawn();
		if (AWDCharacter* Soldier = Cast<AWDCharacter>(Pawn))
		{
			return Soldier;
		}
		const UWDVehicleSeatComponent* Seats = Pawn ? Pawn->FindComponentByClass<UWDVehicleSeatComponent>() : nullptr;
		return Seats ? Seats->GetDriver() : nullptr;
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
		WDPlayerState->SetMoney(StartingMoney);
	}

	Super::HandleStartingNewPlayer_Implementation(NewPlayer);

	UpdateBots();
}

void AWDGameMode::Logout(AController* Exiting)
{
	if (FTimerHandle* RespawnTimer = RespawnTimers.Find(Exiting))
	{
		GetWorldTimerManager().ClearTimer(*RespawnTimer);
		RespawnTimers.Remove(Exiting);
	}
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

	// The leaver counts until their PlayerState goes, after this
	GetWorldTimerManager().SetTimerForNextTick(FTimerDelegate::CreateWeakLambda(this, [this]()
	{
		BalanceTeams();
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

	EWDTeamChangeResult Result = WDGameState->CheckTeamChange(WDPlayerState, Team);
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

	// A soldier that is up leaves without a death, and the player may deploy at once; a dead one stays a corpse
	AWDCharacter* Soldier = GetSoldierOf(Controller);
	if (Soldier && !Soldier->IsDead())
	{
		if (UWDVehicleSeatComponent* Seats = Soldier->GetVehicleSeats())
		{
			Seats->ExitSeat(Soldier);
		}
		Controller.UnPossess();
		Soldier->Destroy();
		WDPlayerState->SetRespawnTime(GetWorld()->GetTimeSeconds());
	}

	// Whoever watched them is on the old team
	NotifySpectatorsOfLoss(WDPlayerState);

	WDPlayerState->SetGenericTeamId(FGenericTeamId(static_cast<uint8>(Team)));
	// The old team's spawn points and squadmates
	WDPlayerState->SetSelectedSpawn(nullptr);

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

	UpdateBots();
}

void AWDGameMode::BalanceTeams(const AController* Preferred)
{
	const AWDGameState* WDGameState = GetWDGameState();
	if (!WDGameState || HasMatchEnded())
	{
		return;
	}
	const UWDSquadComponent* Squads = UWDSquadComponent::Get(this);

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
			const FWDSquad* Squad = Squads ? Squads->FindSquadOf(CandidateState) : nullptr;
			const bool bLeads = Squad && Squad->GetLeader() == CandidateState;
			const int64 Rank = (Candidate == Preferred ? (int64(1) << 40) : 0) + (bLeads ? 0 : (int64(1) << 32)) + FMath::Max(CandidateState->GetStartTime(), 0);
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

	// The spawn the player picked on the map, while it is still theirs and clear
	const AWDGameState* WDGameState = GetWDGameState();
	APlayerStart* Selected = WDPlayerState->GetSelectedSpawn();
	if (Selected && WDGameState && WDGameState->IsTeamStart(Selected, Team) && !IsOccupied(Selected))
	{
		return Selected;
	}

	const FName TeamTag(*FString::Printf(TEXT("%s%d"), *TeamStartTagPrefix, Team));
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
		return Super::ChoosePlayerStart_Implementation(Player);
	}
	return Candidates[FMath::RandRange(0, Candidates.Num() - 1)];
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
		WDGameState->ResetScores(NumTeams, ScoreToWin);
	}
	UpdateBots();
}

void AWDGameMode::HandleMatchHasStarted()
{
	// Everyone has arrived and nobody has a soldier yet, so anyone may move
	BalanceTeams();

	// Spawns every player; bots are not player controllers, so they come after
	Super::HandleMatchHasStarted();

	for (AWDBotController* Bot : Bots)
	{
		if (Bot && !Bot->GetPawn())
		{
			RestartPlayer(Bot);
		}
	}

	AWDGameState* WDGameState = GetWDGameState();
	if (!WDGameState)
	{
		return;
	}
	WDGameState->ResetScores(NumTeams, ScoreToWin);

	Zones.Reset();
	for (TActorIterator<AWDControlZone> It(GetWorld()); It; ++It)
	{
		Zones.Add(*It);
		It->SetActive(false);
	}

	const double Now = GetWorld()->GetTimeSeconds();
	FTimerManager& TimerManager = GetWorldTimerManager();
	if (TimeLimit > 0.f)
	{
		TimerManager.SetTimer(TimeLimitTimer, this, &ThisClass::OnTimeLimitReached, TimeLimit, false);
		WDGameState->SetPhaseEndTime(Now + TimeLimit);
	}
	else
	{
		WDGameState->SetPhaseEndTime(-1.0);
	}

	if (Zones.IsEmpty())
	{
		UE_LOGF(LogMultiFPS, Warning, "No control zones in %ls; nobody can score", *GetWorld()->GetMapName());
		return;
	}
	MoveZone();
	TimerManager.SetTimer(ScoreTimer, this, &ThisClass::ScoreZone, ScoreInterval, true);
	if (ZoneMoveInterval > 0.f && Zones.Num() > 1)
	{
		TimerManager.SetTimer(ZoneMoveTimer, this, &ThisClass::MoveZone, ZoneMoveInterval, true);
	}
}

void AWDGameMode::HandleMatchHasEnded()
{
	Super::HandleMatchHasEnded();

	FTimerManager& TimerManager = GetWorldTimerManager();
	TimerManager.ClearTimer(ScoreTimer);
	TimerManager.ClearTimer(ZoneMoveTimer);
	TimerManager.ClearTimer(TimeLimitTimer);
	// Nobody respawns into a finished match, and the next one places its own vehicles
	for (TPair<TObjectKey<AController>, FTimerHandle>& RespawnTimer : RespawnTimers)
	{
		TimerManager.ClearTimer(RespawnTimer.Value);
	}
	RespawnTimers.Reset();
	for (FTimerHandle& VehicleTimer : VehicleRespawnTimers)
	{
		TimerManager.ClearTimer(VehicleTimer);
	}
	VehicleRespawnTimers.Reset();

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
		if (AWDControlZone* Zone = WDGameState->GetActiveZone())
		{
			Zone->SetActive(false);
		}
		WDGameState->SetActiveZone(nullptr, -1.0);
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

void AWDGameMode::ScoreZone()
{
	AWDGameState* WDGameState = GetWDGameState();
	AWDControlZone* Zone = WDGameState ? WDGameState->GetActiveZone() : nullptr;
	if (!Zone || !IsMatchInProgress())
	{
		return;
	}

	// Count controllers rather than characters: a player driving is represented by the vehicle
	TArray<int32> Counts;
	Counts.SetNumZeroed(NumTeams);
	TArray<AWDPlayerState*> Occupants;
	for (FConstControllerIterator It = GetWorld()->GetControllerIterator(); It; ++It)
	{
		const AController* Controller = It->Get();
		AWDPlayerState* WDPlayerState = Controller ? Controller->GetPlayerState<AWDPlayerState>() : nullptr;
		const APawn* Pawn = Controller ? Controller->GetPawn() : nullptr;
		if (!WDPlayerState || !Pawn || !Counts.IsValidIndex(WDPlayerState->GetTeamIndex()))
		{
			continue;
		}
		const AWDCharacter* Character = Cast<AWDCharacter>(Pawn);
		if ((Character && !Character->IsUp()) || !Zone->IsInside(Pawn->GetActorLocation()))
		{
			continue;
		}
		++Counts[WDPlayerState->GetTeamIndex()];
		Occupants.Add(WDPlayerState);
	}
	Zone->SetTeamOccupants(Counts);

	bool bContested;
	const int32 HoldingTeam = Zone->GetLeadingTeam(bContested);
	if (HoldingTeam == INDEX_NONE)
	{
		return;
	}

	for (AWDPlayerState* Occupant : Occupants)
	{
		if (Occupant->GetTeamIndex() == HoldingTeam)
		{
			RewardPlayer(Occupant, EWDRewardReason::ZoneHold);
		}
	}

	WDGameState->AddTeamScore(HoldingTeam, 1);
	UE_LOGF(LogMultiFPS, Verbose, "Team %d holds zone %ls: %d", HoldingTeam, *Zone->ZoneName.ToString(), WDGameState->GetTeamScore(HoldingTeam));
	if (WDGameState->GetTeamScore(HoldingTeam) >= WDGameState->GetScoreToWin())
	{
		FinishMatch(HoldingTeam);
	}
}

void AWDGameMode::MoveZone()
{
	AWDGameState* WDGameState = GetWDGameState();
	if (!WDGameState || Zones.IsEmpty())
	{
		return;
	}

	AWDControlZone* OldZone = WDGameState->GetActiveZone();
	TArray<AWDControlZone*> Candidates;
	for (AWDControlZone* Zone : Zones)
	{
		if (Zone && (Zone != OldZone || Zones.Num() == 1))
		{
			Candidates.Add(Zone);
		}
	}
	if (Candidates.IsEmpty())
	{
		return;
	}

	AWDControlZone* NewZone = Candidates[FMath::RandRange(0, Candidates.Num() - 1)];
	if (OldZone && OldZone != NewZone)
	{
		OldZone->SetActive(false);
	}
	NewZone->SetActive(true);

	const bool bMoves = ZoneMoveInterval > 0.f && Zones.Num() > 1;
	WDGameState->SetActiveZone(NewZone, bMoves ? GetWorld()->GetTimeSeconds() + ZoneMoveInterval : -1.0);
	UE_LOGF(LogMultiFPS, Log, "Control zone %ls is active", *NewZone->ZoneName.ToString());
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

void AWDGameMode::OnTimeLimitReached()
{
	const AWDGameState* WDGameState = GetWDGameState();
	int32 BestTeam = INDEX_NONE;
	int32 BestScore = -1;
	bool bTied = false;
	for (int32 Team = 0; WDGameState && Team < WDGameState->GetNumTeams(); ++Team)
	{
		const int32 Score = WDGameState->GetTeamScore(Team);
		if (Score > BestScore)
		{
			BestTeam = Team;
			BestScore = Score;
			bTied = false;
		}
		else if (Score == BestScore)
		{
			bTied = true;
		}
	}
	FinishMatch(bTied ? INDEX_NONE : BestTeam);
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

	AWDPlayerState* VictimState = Victim->GetPlayerState<AWDPlayerState>();
	AWDPlayerState* KillerState = Cast<AWDPlayerState>(DamageInstigator);
	if (!KillerState)
	{
		if (const APawn* KillerPawn = Cast<APawn>(DamageInstigator))
		{
			KillerState = KillerPawn->GetPlayerState<AWDPlayerState>();
		}
	}

	if (VictimState)
	{
		VictimState->AddDeath();
	}

	// No credit for suicide or a teamkill
	const bool bCountsAsKill = KillerState && KillerState != VictimState
		&& (!VictimState || KillerState->GetGenericTeamId() != VictimState->GetGenericTeamId());
	if (bCountsAsKill)
	{
		KillerState->AddKill();
		RewardPlayer(KillerState, EWDRewardReason::Kill);
	}

	UE_LOGF(LogMultiFPS, Log, "%ls killed by %ls",
		VictimState ? *VictimState->GetPlayerName() : *Victim->GetName(),
		KillerState ? *KillerState->GetPlayerName() : TEXT("nothing"));

	FWDKillfeedEntry Entry;
	Entry.VictimName = VictimState ? VictimState->GetPlayerName() : Victim->GetName();
	Entry.VictimTeam = VictimState ? VictimState->GetTeamIndex() : INDEX_NONE;
	if (KillerState && KillerState != VictimState)
	{
		Entry.KillerName = KillerState->GetPlayerName();
		Entry.KillerTeam = KillerState->GetTeamIndex();
	}
	Entry.Cause = ClassifyDamageCauser(DamageCauser, Entry.WeaponName);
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

	AController* Controller = Victim->GetController();
	if (!Controller)
	{
		return;
	}

	// The map counts down to it
	if (VictimState)
	{
		VictimState->SetRespawnTime(GetWorld()->GetTimeSeconds() + FMath::Max(RespawnDelay, KINDA_SMALL_NUMBER));
	}

	// Players deploy when they choose to; bots go as soon as they can
	if (!Controller->IsPlayerController())
	{
		ScheduleRespawn(Controller, RespawnDelay);
		return;
	}

	// Uneven teams wait for a player of the largest one to die
	BalanceTeams(Controller);
}

bool AWDGameMode::RequestDeploy(AController* Controller)
{
	const AWDCharacter* Character = Controller ? Cast<AWDCharacter>(Controller->GetPawn()) : nullptr;
	if (!IsMatchInProgress() || !Controller || (Controller->GetPawn() && !(Character && Character->IsDead())))
	{
		return false;
	}

	const AWDPlayerState* WDPlayerState = Controller->GetPlayerState<AWDPlayerState>();
	const double RespawnTime = WDPlayerState ? WDPlayerState->GetRespawnTime() : -1.0;
	const float Delay = static_cast<float>(RespawnTime - GetWorld()->GetTimeSeconds());
	UE_LOGF(LogMultiFPS, Verbose, "%ls deploys in %.1f s", WDPlayerState ? *WDPlayerState->GetPlayerName() : *Controller->GetName(), FMath::Max(Delay, 0.f));
	ScheduleRespawn(Controller, Delay);
	return true;
}

void AWDGameMode::ScheduleRespawn(AController* Controller, float Delay)
{
	// Setting an active handle again replaces its timer, so there is never more than one per controller
	FTimerHandle& RespawnTimer = RespawnTimers.FindOrAdd(Controller);
	GetWorldTimerManager().SetTimer(RespawnTimer, FTimerDelegate::CreateWeakLambda(this, [this, WeakController = TWeakObjectPtr<AController>(Controller)]()
	{
		if (AController* RespawningController = WeakController.Get())
		{
			RespawnPlayer(RespawningController);
		}
	}), FMath::Max(Delay, KINDA_SMALL_NUMBER), false);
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

void AWDGameMode::RespawnPlayer(AController* Controller)
{
	RespawnTimers.Remove(Controller);

	// PlayerCanRestart checks the match for players; bots need it checked here
	APlayerController* PlayerController = Cast<APlayerController>(Controller);
	if (!IsMatchInProgress() || (PlayerController && !PlayerCanRestart(PlayerController)))
	{
		return;
	}

	// Already back, e.g. respawned by something else
	const AWDCharacter* CurrentCharacter = Cast<AWDCharacter>(Controller->GetPawn());
	if (Controller->GetPawn() && !(CurrentCharacter && CurrentCharacter->IsDead()))
	{
		return;
	}

	// RestartPlayer reuses a possessed pawn, so let go of the corpse first
	if (APawn* Corpse = Controller->GetPawn())
	{
		Controller->UnPossess();
		Corpse->SetLifeSpan(CorpseLifeSpan > 0.f ? CorpseLifeSpan : KINDA_SMALL_NUMBER);
	}

	if (AWDPlayerState* WDPlayerState = Controller->GetPlayerState<AWDPlayerState>())
	{
		WDPlayerState->ResetVitals();
		WDPlayerState->SetRespawnTime(-1.0);
	}

	FTransform ForwardSpawn;
	if (FindForwardSpawn(*Controller, ForwardSpawn))
	{
		RestartPlayerAtTransform(Controller, ForwardSpawn);
	}
	else
	{
		RestartPlayer(Controller);
	}
}

bool AWDGameMode::FindForwardSpawn(AController& Controller, FTransform& OutTransform)
{
	const AWDPlayerState* WDPlayerState = Controller.GetPlayerState<AWDPlayerState>();
	if (!WDPlayerState)
	{
		return false;
	}
	if (WDPlayerState->GetSelectedSquadmate() && FindSquadSpawn(Controller, OutTransform))
	{
		UE_LOGF(LogMultiFPS, Log, "%ls spawns beside a squadmate at %ls", *GetNameSafe(&Controller), *OutTransform.GetLocation().ToString());
		return true;
	}
	if (WDPlayerState->IsZoneSpawnSelected() && FindZoneSpawn(Controller, OutTransform))
	{
		UE_LOGF(LogMultiFPS, Log, "%ls spawns by the zone at %ls", *GetNameSafe(&Controller), *OutTransform.GetLocation().ToString());
		return true;
	}
	return false;
}

bool AWDGameMode::FindSquadSpawn(AController& Controller, FTransform& OutTransform)
{
	const AWDPlayerState* WDPlayerState = Controller.GetPlayerState<AWDPlayerState>();
	const AWDPlayerState* Squadmate = WDPlayerState ? WDPlayerState->GetSelectedSquadmate() : nullptr;
	const UWDSquadComponent* Squads = UWDSquadComponent::Get(this);
	if (!Squadmate || !Squads || !Squads->AreSquadmates(WDPlayerState, Squadmate))
	{
		return false;
	}

	// On foot and up; in a vehicle the pawn is the vehicle
	const AWDCharacter* Character = Cast<AWDCharacter>(Squadmate->GetPawn());
	if (!Character || !Character->IsUp())
	{
		UE_LOGF(LogMultiFPS, Log, "No squad spawn beside %ls: down, dead or in a vehicle", *Squadmate->GetPlayerName());
		return false;
	}
	const FVector Location = Character->GetActorLocation();

	// Not in the middle of a fight
	float EnemyDistance = 0.f;
	if (const AWDPlayerState* Enemy = FindNearestEnemy(Location, Squadmate->GetTeamIndex(), EnemyDistance); Enemy && EnemyDistance < SquadSpawnEnemyRadius)
	{
		UE_LOGF(LogMultiFPS, Log, "No squad spawn beside %ls: %ls is %.0f m away", *Squadmate->GetPlayerName(), *Enemy->GetPlayerName(), EnemyDistance / 100.0);
		return false;
	}

	// A clear spot beside them that they can see: behind first, then the sides, then in front, on the ground there
	// rather than on a ledge far below
	const float StandHeight = Character->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	const FCollisionQueryParams SightParams(SCENE_QUERY_STAT(WDSquadSpawnSight), false, Character);
	const FRotator Facing(0.f, Character->GetActorRotation().Yaw, 0.f);
	for (const float Angle : { 180.f, 135.f, -135.f, 90.f, -90.f, 45.f, -45.f, 0.f })
	{
		const FVector Direction = (Facing + FRotator(0.f, Angle, 0.f)).Vector();
		const FVector Beside = Location + Direction * SquadSpawnDistance;
		FVector Spot;
		if (!GetWorld()->LineTraceTestByChannel(Location, Beside, ECC_Pawn, SightParams)
			&& FindStandingSpot(Controller, Beside, StandHeight, StandHeight * 2.f, Character, Spot))
		{
			OutTransform = FTransform(Facing, Spot);
			return true;
		}
	}
	UE_LOGF(LogMultiFPS, Log, "No squad spawn beside %ls: no clear spot", *Squadmate->GetPlayerName());
	return false;
}

bool AWDGameMode::FindZoneSpawn(AController& Controller, FTransform& OutTransform)
{
	const AWDPlayerState* WDPlayerState = Controller.GetPlayerState<AWDPlayerState>();
	const AWDGameState* WDGameState = GetWDGameState();
	const AWDControlZone* SpawnZone = WDGameState ? WDGameState->GetActiveZone() : nullptr;
	const int32 Team = WDPlayerState ? WDPlayerState->GetTeamIndex() : INDEX_NONE;
	if (!WDPlayerState || !WDPlayerState->IsZoneSpawnSelected() || !SpawnZone)
	{
		return false;
	}
	if (!SpawnZone->IsSpawnableFor(Team))
	{
		UE_LOGF(LogMultiFPS, Log, "No zone spawn for %ls: the team does not hold zone %ls", *WDPlayerState->GetPlayerName(), *SpawnZone->ZoneName.ToString());
		return false;
	}

	// Around the zone, as far from the enemy as can be; the ground there may be well above or below the zone's
	const FVector ZoneCenter = SpawnZone->GetActorLocation();
	const float RingDistance = SpawnZone->Radius + ZoneSpawnDistance;
	const float FirstYaw = FMath::FRandRange(0.f, 360.f);
	const AWDPlayerState* ClosestEnemy = nullptr;
	float ClosestEnemyDistance = 0.f;
	float BestEnemyDistance = -1.f;
	for (int32 Index = 0; Index < ZoneSpawnDirections; ++Index)
	{
		const float Yaw = FirstYaw + 360.f * Index / ZoneSpawnDirections;
		const FVector Around = ZoneCenter + FRotator(0.f, Yaw, 0.f).Vector() * RingDistance;
		FVector Spot;
		if (!FindStandingSpot(Controller, Around, SpawnZone->HalfHeight * 2.f, SpawnZone->HalfHeight * 2.f, nullptr, Spot))
		{
			continue;
		}

		float EnemyDistance = TNumericLimits<float>::Max();
		if (const AWDPlayerState* Enemy = FindNearestEnemy(Spot, Team, EnemyDistance); Enemy && EnemyDistance < ZoneSpawnEnemyRadius)
		{
			if (!ClosestEnemy || EnemyDistance < ClosestEnemyDistance)
			{
				ClosestEnemy = Enemy;
				ClosestEnemyDistance = EnemyDistance;
			}
			continue;
		}
		if (EnemyDistance > BestEnemyDistance)
		{
			BestEnemyDistance = EnemyDistance;
			OutTransform = FTransform(FRotator(0.f, (ZoneCenter - Spot).Rotation().Yaw, 0.f), Spot);
		}
	}
	if (BestEnemyDistance < 0.f)
	{
		if (ClosestEnemy)
		{
			UE_LOGF(LogMultiFPS, Log, "No zone spawn around %ls: enemies by every clear spot, %ls %.0f m away", *SpawnZone->ZoneName.ToString(),
				*ClosestEnemy->GetPlayerName(), ClosestEnemyDistance / 100.0);
		}
		else
		{
			UE_LOGF(LogMultiFPS, Log, "No zone spawn around %ls: no clear spot", *SpawnZone->ZoneName.ToString());
		}
		return false;
	}
	return true;
}

bool AWDGameMode::FindStandingSpot(AController& Controller, const FVector& Location, float SearchUp, float SearchDown, const AActor* Ignored, FVector& OutSpot)
{
	const UClass* PawnClass = GetDefaultPawnClassForController(&Controller);
	const ACharacter* DefaultCharacter = PawnClass ? Cast<ACharacter>(PawnClass->GetDefaultObject()) : nullptr;
	const UCapsuleComponent* DefaultCapsule = DefaultCharacter ? DefaultCharacter->GetCapsuleComponent() : nullptr;
	const float CapsuleRadius = DefaultCapsule ? DefaultCapsule->GetScaledCapsuleRadius() : 35.f;
	const float CapsuleHalfHeight = DefaultCapsule ? DefaultCapsule->GetScaledCapsuleHalfHeight() : 90.f;
	const FCollisionQueryParams Params(SCENE_QUERY_STAT(WDStandingSpot), false, Ignored);

	FHitResult Ground;
	if (!GetWorld()->LineTraceSingleByChannel(Ground, Location + FVector(0.f, 0.f, SearchUp), Location - FVector(0.f, 0.f, SearchDown), ECC_Visibility, Params))
	{
		return false;
	}
	const FVector Spot = Ground.ImpactPoint + FVector(0.f, 0.f, CapsuleHalfHeight + 2.f);
	if (GetWorld()->OverlapBlockingTestByChannel(Spot, FQuat::Identity, ECC_Pawn, FCollisionShape::MakeCapsule(CapsuleRadius, CapsuleHalfHeight), Params))
	{
		return false;
	}
	OutSpot = Spot;
	return true;
}

const AWDPlayerState* AWDGameMode::FindNearestEnemy(const FVector& Location, int32 Team, float& OutDistance) const
{
	const AWDGameState* WDGameState = GetWDGameState();
	if (!WDGameState)
	{
		return nullptr;
	}

	const AWDPlayerState* Nearest = nullptr;
	float NearestDistanceSquared = TNumericLimits<float>::Max();
	for (const APlayerState* Other : WDGameState->PlayerArray)
	{
		const AWDPlayerState* OtherState = Cast<AWDPlayerState>(Other);
		const APawn* EnemyPawn = OtherState ? OtherState->GetPawn() : nullptr;
		const AWDCharacter* EnemyCharacter = Cast<AWDCharacter>(EnemyPawn);
		if (!EnemyPawn || OtherState->GetTeamIndex() == Team || (EnemyCharacter && EnemyCharacter->IsDead()))
		{
			continue;
		}
		const float DistanceSquared = FVector::DistSquared(EnemyPawn->GetActorLocation(), Location);
		if (DistanceSquared < NearestDistanceSquared)
		{
			Nearest = OtherState;
			NearestDistanceSquared = DistanceSquared;
		}
	}
	if (Nearest)
	{
		OutDistance = FMath::Sqrt(NearestDistanceSquared);
	}
	return Nearest;
}

void AWDGameMode::CharacterRevived(AWDCharacter* Revived, AWDCharacter* Reviver)
{
	AWDPlayerState* ReviverState = Reviver ? Reviver->GetPlayerState<AWDPlayerState>() : nullptr;
	const AWDPlayerState* RevivedState = Revived ? Revived->GetPlayerState<AWDPlayerState>() : nullptr;
	if (ReviverState && RevivedState && ReviverState != RevivedState)
	{
		RewardPlayer(ReviverState, EWDRewardReason::Revive);
	}
}

void AWDGameMode::PassengerDelivered(AWDCharacter* Passenger, AWDCharacter* Driver, float Distance)
{
	if (!Passenger || !Driver || !Passenger->IsUp() || Distance < TransportMinDistance)
	{
		return;
	}

	AWDPlayerState* DriverState = Driver->GetWDPlayerState();
	const AWDPlayerState* PassengerState = Passenger->GetWDPlayerState();
	if (DriverState && PassengerState && DriverState != PassengerState
		&& DriverState->GetGenericTeamId() != FGenericTeamId::NoTeam && DriverState->GetGenericTeamId() == PassengerState->GetGenericTeamId())
	{
		UE_LOGF(LogMultiFPS, Log, "%ls carried %ls %.0f m", *DriverState->GetPlayerName(), *PassengerState->GetPlayerName(), Distance / 100.f);
		RewardPlayer(DriverState, EWDRewardReason::Transport);
	}
}

void AWDGameMode::RewardPlayer(AWDPlayerState* Player, EWDRewardReason Reason)
{
	if (!Player)
	{
		return;
	}

	// Counted and worth experience past the money cap too
	const FWDMatchProgress Progress = GetRewardProgress(Reason);
	Player->AddMatchProgress(Progress);

	const int32 OldMoney = Player->GetMoney();
	Player->SetMoney(FMath::Max(OldMoney, FMath::Min(OldMoney + GetReward(Reason), MaxMoney)));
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
	case EWDRewardReason::Revive:
		return ReviveReward;
	case EWDRewardReason::ZoneHold:
		return ZoneHoldReward;
	case EWDRewardReason::VehicleDestroy:
		return VehicleDestroyReward;
	case EWDRewardReason::Transport:
		return TransportReward;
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
	case EWDRewardReason::Revive:
		Progress.Experience = ReviveExperience;
		Progress.Revives = 1;
		break;
	case EWDRewardReason::ZoneHold:
		Progress.Experience = ZoneHoldExperience;
		Progress.ZoneTime = ScoreInterval;
		break;
	case EWDRewardReason::VehicleDestroy:
		Progress.Experience = VehicleDestroyExperience;
		Progress.VehiclesDestroyed = 1;
		break;
	case EWDRewardReason::Transport:
		Progress.Experience = TransportExperience;
		Progress.Transports = 1;
		break;
	}
	return Progress;
}

uint8 AWDGameMode::ChooseTeamFor(const AWDPlayerState* PlayerState) const
{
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
		const int32 Wanted = bAnyPlayer ? FMath::Max(0, BotFillTeamSize - PlayerCounts[Team]) : 0;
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
	BotState->SetMoney(StartingMoney);
	BotState->SetGenericTeamId(FGenericTeamId(Team));
	UE_LOGF(LogMultiFPS, Log, "Added %ls to team %d", *BotState->GetPlayerName(), Team);

	if (IsMatchInProgress())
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

	// A driving bot possesses its vehicle; the vehicle stays and the soldier goes
	Bot->LeaveVehicle();
	if (APawn* BotPawn = Bot->GetPawn())
	{
		Bot->UnPossess();
		BotPawn->Destroy();
	}
	// Logs the bot out, which takes it out of its squad and the game state
	Bot->Destroy();
}

void AWDGameMode::VehicleDestroyed(AActor* Vehicle, const FTransform& Home, AActor* DamageInstigator, FGenericTeamId VehicleTeam)
{
	if (!Vehicle)
	{
		return;
	}

	AWDPlayerState* Destroyer = Cast<AWDPlayerState>(DamageInstigator);
	if (Destroyer && Destroyer->GetGenericTeamId() != FGenericTeamId::NoTeam && VehicleTeam != FGenericTeamId::NoTeam
		&& Destroyer->GetGenericTeamId() != VehicleTeam)
	{
		RewardPlayer(Destroyer, EWDRewardReason::VehicleDestroy);
	}

	// Bought vehicles are gone for good; the team buys another
	if (PurchasedVehicles.Contains(Vehicle))
	{
		ReleasePurchasedVehicle(Vehicle);
		return;
	}

	// The wreck may be gone by then, so hold on to the class and the team it belonged to
	const AWDVehiclePawn* VehiclePawn = Cast<AWDVehiclePawn>(Vehicle);
	const FGenericTeamId HomeTeam = VehiclePawn ? VehiclePawn->GetOwningTeam() : FGenericTeamId::NoTeam;
	ScheduleVehicleRespawn(Vehicle, Vehicle->GetClass(), Home, HomeTeam, 1, VehicleRespawnDelay);
}

void AWDGameMode::ScheduleVehicleRespawn(TWeakObjectPtr<AActor> Wreck, TSubclassOf<AActor> VehicleClass, const FTransform& Home, FGenericTeamId Team, int32 Attempt, float Delay)
{
	FTimerManager& TimerManager = GetWorldTimerManager();
	VehicleRespawnTimers.RemoveAll([&TimerManager](const FTimerHandle& Handle) { return !TimerManager.TimerExists(Handle); });

	FTimerHandle& RespawnTimer = VehicleRespawnTimers.AddDefaulted_GetRef();
	TimerManager.SetTimer(RespawnTimer, FTimerDelegate::CreateUObject(this, &ThisClass::RespawnVehicle, Wreck, VehicleClass, Home, Team, Attempt),
		FMath::Max(Delay, KINDA_SMALL_NUMBER), false);
}

EWDVehiclePurchaseResult AWDGameMode::PurchaseVehicle(AWDPlayerState* Buyer, int32 ItemIndex)
{
	AWDGameState* WDGameState = GetWDGameState();
	const UWDVehicleCatalog* Catalog = WDGameState ? WDGameState->GetVehicleCatalog() : nullptr;
	const FWDVehicleShopItem* Item = Catalog ? Catalog->GetItem(ItemIndex) : nullptr;
	const int32 Team = Buyer ? Buyer->GetTeamIndex() : INDEX_NONE;
	if (!IsMatchInProgress() || !Item || !Item->VehicleClass || Team == INDEX_NONE)
	{
		return EWDVehiclePurchaseResult::Unavailable;
	}

	if (Buyer->GetMoney() < Item->Price)
	{
		return EWDVehiclePurchaseResult::NotEnoughMoney;
	}

	FWDVehicleStock Stock = WDGameState->GetVehicleStock(Team, ItemIndex);
	if (Item->MaxPerTeam > 0 && Stock.ActiveCount >= Item->MaxPerTeam)
	{
		return EWDVehiclePurchaseResult::TeamLimitReached;
	}

	const double Now = GetWorld()->GetTimeSeconds();
	if (Now < Stock.AvailableTime)
	{
		return EWDVehiclePurchaseResult::CoolingDown;
	}

	// Purchases are rare, so looking the pads up each time is cheaper than keeping a list current
	AWDVehiclePawn* Vehicle = nullptr;
	for (TActorIterator<AWDVehiclePad> It(GetWorld()); It && !Vehicle; ++It)
	{
		if (It->Accepts(Team, Item->PadType))
		{
			Vehicle = It->SpawnVehicle(Item->VehicleClass);
		}
	}
	if (!Vehicle)
	{
		return EWDVehiclePurchaseResult::NoFreePad;
	}

	verify(Buyer->TrySpendMoney(Item->Price));
	Vehicle->SetOwningTeam(FGenericTeamId(static_cast<uint8>(Team)));
	Vehicle->SetAbandonLifeSpan(AbandonedVehicleLifeSpan);

	PurchasedVehicles.Add(Vehicle, {static_cast<uint8>(Team), ItemIndex});
	Vehicle->OnDestroyed.AddDynamic(this, &ThisClass::HandlePurchasedVehicleDestroyed);

	++Stock.ActiveCount;
	Stock.AvailableTime = Now + Item->Cooldown;
	WDGameState->SetVehicleStock(Stock);

	UE_LOGF(LogMultiFPS, Log, "%ls bought %ls for team %d", *Buyer->GetPlayerName(), *Vehicle->GetName(), Team);
	return EWDVehiclePurchaseResult::Purchased;
}

void AWDGameMode::ReleasePurchasedVehicle(AActor* Vehicle)
{
	FPurchasedVehicle Purchase;
	if (!PurchasedVehicles.RemoveAndCopyValue(Vehicle, Purchase))
	{
		return;
	}
	Vehicle->OnDestroyed.RemoveDynamic(this, &ThisClass::HandlePurchasedVehicleDestroyed);

	if (AWDGameState* WDGameState = GetWDGameState())
	{
		FWDVehicleStock Stock = WDGameState->GetVehicleStock(Purchase.Team, Purchase.ItemIndex);
		Stock.ActiveCount = FMath::Max(0, Stock.ActiveCount - 1);
		WDGameState->SetVehicleStock(Stock);
	}
}

void AWDGameMode::HandlePurchasedVehicleDestroyed(AActor* Vehicle)
{
	ReleasePurchasedVehicle(Vehicle);
}

void AWDGameMode::RespawnVehicle(TWeakObjectPtr<AActor> Wreck, TSubclassOf<AActor> VehicleClass, FTransform Home, FGenericTeamId Team, int32 Attempt)
{
	if (AActor* OldWreck = Wreck.Get())
	{
		OldWreck->Destroy();
	}

	// Spawning into something launches both, so wait for the spot to clear instead
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButDontSpawnIfColliding;
	if (AActor* NewVehicle = GetWorld()->SpawnActor<AActor>(VehicleClass, Home, Params))
	{
		if (AWDVehiclePawn* NewVehiclePawn = Cast<AWDVehiclePawn>(NewVehicle))
		{
			NewVehiclePawn->SetOwningTeam(Team);
		}
		UE_LOGF(LogMultiFPS, Log, "Respawned vehicle %ls", *NewVehicle->GetName());
		return;
	}

	if (Attempt >= MaxVehicleRespawnAttempts)
	{
		UE_LOGF(LogMultiFPS, Warning, "Spawn point of %ls stayed blocked for %d tries; giving it up", *GetNameSafe(VehicleClass), Attempt);
		return;
	}
	UE_LOGF(LogMultiFPS, Log, "Spawn point of %ls is blocked; trying again", *GetNameSafe(VehicleClass));
	ScheduleVehicleRespawn(nullptr, VehicleClass, Home, Team, Attempt + 1, WDGameMode::VehicleRespawnRetryDelay);
}

EWDDeathCause AWDGameMode::ClassifyDamageCauser(const AActor* DamageCauser, FText& OutWeaponName)
{
	OutWeaponName = FText::GetEmpty();
	// Grenades and rockets are named after what launched them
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
	if (DamageCauser && DamageCauser->FindComponentByClass<UWDVehicleHealthComponent>())
	{
		return EWDDeathCause::VehicleExplosion;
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
