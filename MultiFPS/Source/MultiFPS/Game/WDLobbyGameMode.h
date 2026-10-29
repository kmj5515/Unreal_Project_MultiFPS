// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "WDLobbyGameMode.generated.h"

class AWDLobbyGameState;

/**
 * The lobby players gather in before a match (UWDMapSettings::LobbyMap), hosted from the main menu or a dedicated
 * server's default map. Nobody has a pawn. Everyone here plays on one team (PlayersTeam), up to MaxTeamSize, against
 * a team of bots; bots also take their own team's empty places.
 * The first player to arrive leads: they pick the map and may start the match at any time. When a newcomer fills the
 * team the match starts by itself FullCountdown later, unless someone leaves first. Either way everyone goes there by
 * seamless travel through the transition map, playing by the rules MatchRules names (AWDGameMode::RulesPresets).
 * A match started here comes back here when it ends (AWDGameMode, the FromLobby option).
 */
UCLASS(Config = Game)
class MULTIFPS_API AWDLobbyGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	AWDLobbyGameMode();

	virtual void InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage) override;
	virtual void BeginPlay() override;
	virtual void GenericPlayerInitialization(AController* Controller) override;
	virtual void Logout(AController* Exiting) override;
	virtual bool PlayerCanRestart_Implementation(APlayerController* Player) override { return false; }

	/** Requests from AWDLobbyPlayerController, checked here: the leader's only. */
	void SelectMap(AController* Player, int32 Index);
	void StartMatch(AController* Player);

	/** The URL option a match started from the lobby carries, so it returns to the lobby after. */
	static const TCHAR* FromLobbyOption;

	/** The team everyone in the lobby plays on; the other is all bots. */
	static constexpr int32 PlayersTeam = 0;
	/** Players a team takes, which is as many as the lobby takes. */
	static constexpr int32 MaxTeamSize = 5;
	static constexpr int32 NumTeams = 2;

protected:
	/** The AWDGameMode::RulesPresets entry the match plays by. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Lobby")
	FName MatchRules = TEXT("Quick");

	/** Seconds from the team filling up to the match starting. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Lobby", meta = (ClampMin = "0", Units = "s"))
	float FullCountdown = 5.f;

private:
	AWDLobbyGameState* GetLobbyState() const;
	bool IsLeader(const AController* Player) const;
	/** Gives the lead to the earliest player still here when the leader is gone. */
	void UpdateLeader(const APlayerState* Leaving = nullptr);
	/** Players in the lobby, other than Except. */
	int32 CountPlayers(const APlayerState* Except = nullptr) const;
	/** Stops the countdown when Leaving's going leaves room on the team. */
	void CancelCountdownIfNotFull(const APlayerState* Leaving);
	/** Takes everyone to the selected map. */
	void TravelToMatch();

	FTimerHandle CountdownTimer;
};
