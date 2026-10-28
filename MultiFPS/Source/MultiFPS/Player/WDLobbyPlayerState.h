// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerState.h"
#include "WDLobbyPlayerState.generated.h"

/** A player in the lobby: whether they are ready for the match. Becomes an AWDPlayerState when the match begins. */
UCLASS()
class MULTIFPS_API AWDLobbyPlayerState : public APlayerState
{
	GENERATED_BODY()

public:
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void OnRep_PlayerName() override;

	bool IsReady() const { return bReady; }
	/** Server. */
	void SetReady(bool bInReady);

private:
	UFUNCTION()
	void OnRep_Ready();
	void NotifyLobby() const;

	UPROPERTY(ReplicatedUsing = OnRep_Ready)
	bool bReady = false;
};
