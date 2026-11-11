// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "WDLobbyPlayerController.generated.h"

class UWDAgentDefinition;

/** 로비의 플레이어. 로비 화면의 요청을 AWDLobbyGameMode에 넘기고 결정은 게임 모드가 한다. */
UCLASS()
class MULTIFPS_API AWDLobbyPlayerController : public APlayerController
{
	GENERATED_BODY()

public:
	/** 리더 전용. */
	UFUNCTION(Server, Reliable)
	void ServerSelectMap(int32 Index);

	/** 리더 전용. EWDBotSkill 순서. */
	UFUNCTION(Server, Reliable)
	void ServerSelectBotSkill(int32 Index);

	/** 리더 전용. 빈자리는 봇이 채운다. */
	UFUNCTION(Server, Reliable)
	void ServerStartMatch();

	/** Normal 로비 전용. 빈자리가 있는 팀으로 옮긴다. */
	UFUNCTION(Server, Reliable)
	void ServerChangeTeam(int32 Team);

	/** Normal 로비, 리더 전용. Team의 봇을 Delta만큼 넣거나 뺀다. */
	UFUNCTION(Server, Reliable)
	void ServerChangeBots(int32 Team, int32 Delta);

	/** 팀이 정해진 플레이어. 팀원과 겹치면 무시. */
	UFUNCTION(Server, Reliable)
	void ServerChooseAgent(const UWDAgentDefinition* Agent);

	/** 이 플레이어의 프로필 이름(UWDProfileSubsystem). 비어 있으면 무시한다. */
	UFUNCTION(Server, Reliable)
	void ServerSetPlayerName(const FString& Name);

protected:
	virtual void BeginPlay() override;
	virtual void OnRep_PlayerState() override;

private:
	/** 로컬: PlayerState가 생기면 프로필 이름을 서버에 보낸다. */
	void SendProfileName();
	bool bSentProfileName = false;
};
