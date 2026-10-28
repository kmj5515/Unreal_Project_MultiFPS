// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "WDLobbyGameMode.generated.h"

class AWDLobbyGameState;

/**
 * The lobby players gather in before a match (UWDMapSettings::LobbyMap), hosted from the main menu or a dedicated
 * server's default map. Nobody has a pawn. The first player to arrive leads: they pick the map and start the match
 * once everyone else is ready, which takes everyone there by seamless travel through the transition map.
 * A match started here comes back here when it ends (AWDGameMode, the FromLobby option).
 *
 * Players join the smaller of two teams of MaxTeamSize and may switch while the other has room. The match keeps
 * these teams throughout, and bots take the empty places.
 */
UCLASS(Config = Game)
class MULTIFPS_API AWDLobbyGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	AWDLobbyGameMode();

	virtual void BeginPlay() override;
	virtual void GenericPlayerInitialization(AController* Controller) override;
	virtual void Logout(AController* Exiting) override;
	virtual bool PlayerCanRestart_Implementation(APlayerController* Player) override { return false; }

	/** Requests from AWDLobbyPlayerController, checked here. */
	void SetPlayerReady(AController* Player, bool bReady);
	/** Moves Player to the other team if it has room. */
	void SwitchTeam(AController* Player);
	void SelectMap(AController* Player, int32 Index);
	void StartMatch(AController* Player);

	/** The URL option a match started from the lobby carries, so it returns to the lobby after. */
	static const TCHAR* FromLobbyOption;

	/** Players a team takes. */
	static constexpr int32 MaxTeamSize = 5;
	static constexpr int32 NumTeams = 2;

private:
	AWDLobbyGameState* GetLobbyState() const;
	bool IsLeader(const AController* Player) const;
	/** Gives the lead to the earliest player still here when the leader is gone. */
	void UpdateLeader(const APlayerState* Leaving = nullptr);
	/** Players on Team, other than Except. */
	int32 CountTeam(int32 Team, const APlayerState* Except = nullptr) const;
};
