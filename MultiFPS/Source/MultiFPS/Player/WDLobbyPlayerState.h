// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerState.h"
#include "WDLobbyPlayerState.generated.h"

/**
 * 로비의 플레이어와 그가 뛸 팀(AWDLobbyGameMode::PlayersTeam). 매치가 시작되면 AWDPlayerState가 되어
 * 매치 내내 팀을 유지하고, 매치가 끝나면 팀이 플레이어와 함께 돌아온다.
 */
UCLASS()
class MULTIFPS_API AWDLobbyPlayerState : public APlayerState
{
	GENERATED_BODY()

public:
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void OnRep_PlayerName() override;
	virtual void CopyProperties(APlayerState* PlayerState) override;

	/** 매치에서 뛸 팀. 로비에서 정하기 전에는 INDEX_NONE. */
	int32 GetTeam() const { return Team; }
	/** 서버. */
	void SetTeam(int32 InTeam);

private:
	UFUNCTION()
	void OnRep_Team();
	void NotifyLobby() const;

	UPROPERTY(ReplicatedUsing = OnRep_Team)
	int32 Team = INDEX_NONE;
};
