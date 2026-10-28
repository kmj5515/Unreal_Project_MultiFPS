// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerState.h"
#include "WDLobbyPlayerState.generated.h"

/**
 * A player in the lobby: their team and whether they are ready for the match. Becomes an AWDPlayerState when the
 * match begins, which keeps the team for the whole match; the team comes back with the player after it.
 */
UCLASS()
class MULTIFPS_API AWDLobbyPlayerState : public APlayerState
{
	GENERATED_BODY()

public:
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void OnRep_PlayerName() override;
	virtual void CopyProperties(APlayerState* PlayerState) override;

	bool IsReady() const { return bReady; }
	/** Server. */
	void SetReady(bool bInReady);

	/** The team they play the match on; INDEX_NONE until the lobby puts them on one. */
	int32 GetTeam() const { return Team; }
	/** Server. */
	void SetTeam(int32 InTeam);

private:
	UFUNCTION()
	void OnRep_Ready();
	void NotifyLobby() const;

	UPROPERTY(ReplicatedUsing = OnRep_Ready)
	bool bReady = false;

	UPROPERTY(ReplicatedUsing = OnRep_Ready)
	int32 Team = INDEX_NONE;
};
