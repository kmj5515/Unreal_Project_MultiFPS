// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameStateBase.h"
#include "WDLobbyGameState.generated.h"

DECLARE_MULTICAST_DELEGATE(FWDOnLobbyChanged);

/**
 * The lobby as every player sees it: who is in, who leads (picks the map and starts the match), the map picked
 * (an index into UWDMapSettings::MatchMaps) and whether the match is starting. OnLobbyChanged tells the lobby screen
 * whenever any of it, or a player's ready state, changes.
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

	/** True when every player but the leader is ready, the leader starting when they choose. */
	bool AreAllReady() const;

	/** Server. */
	void SetLeader(APlayerState* NewLeader);
	void SetSelectedMap(int32 Index);
	void SetStarting();

	/** For the lobby players' ready state, which they replicate themselves. */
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
	bool bStarting = false;
};
