// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameStateBase.h"
#include "WDLobbyGameState.generated.h"

DECLARE_MULTICAST_DELEGATE(FWDOnLobbyChanged);

/**
 * The lobby as every player sees it: who is in, who leads (picks the map and starts the match), the map picked
 * (an index into UWDMapSettings::MatchMaps), when a full lobby's countdown ends and whether the match is starting.
 * OnLobbyChanged tells the lobby screen whenever any of it, or a player's team or name, changes.
 */
UCLASS()
class MULTIFPS_API AWDLobbyGameState : public AGameStateBase
{
	GENERATED_BODY()

public:
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void AddPlayerState(APlayerState* PlayerState) override;
	virtual void RemovePlayerState(APlayerState* PlayerState) override;

	APlayerState* GetLeader() const { return Leader; }
	int32 GetSelectedMap() const { return SelectedMap; }
	bool IsStarting() const { return bStarting; }

	/** Server world time (GetServerWorldTimeSeconds) the match starts by itself at; negative when not counting down. */
	double GetCountdownEndTime() const { return CountdownEndTime; }
	bool IsCountingDown() const { return CountdownEndTime >= 0.0; }

	/** Server. */
	void SetLeader(APlayerState* NewLeader);
	void SetSelectedMap(int32 Index);
	void SetStarting();
	/** Negative to stop counting down. */
	void SetCountdownEndTime(double EndTime);

	/** For the lobby players' teams and names, which they replicate themselves. */
	void NotifyLobbyChanged() { OnLobbyChanged.Broadcast(); }

	FWDOnLobbyChanged OnLobbyChanged;

private:
	UFUNCTION()
	void OnRep_Lobby() { NotifyLobbyChanged(); }

	UPROPERTY(ReplicatedUsing = OnRep_Lobby)
	TObjectPtr<APlayerState> Leader;

	UPROPERTY(ReplicatedUsing = OnRep_Lobby)
	int32 SelectedMap = 0;

	UPROPERTY(ReplicatedUsing = OnRep_Lobby)
	double CountdownEndTime = -1.0;

	UPROPERTY(ReplicatedUsing = OnRep_Lobby)
	bool bStarting = false;
};
