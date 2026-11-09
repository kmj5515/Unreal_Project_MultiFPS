// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "WDAgentSettings.generated.h"

class UWDAgentDefinition;

/**
 * 고를 수 있는 요원 명단. 프로젝트 세팅 > Game > MultiFPS Agents, DefaultGame.ini.
 * 매치(AWDGameMode → AWDGameState::GetAgents), 로비의 요원 고르기, 메뉴 무대가 같은 명단을 쓴다.
 */
UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "MultiFPS Agents"))
class MULTIFPS_API UWDAgentSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	UWDAgentSettings();

	virtual FName GetCategoryName() const override { return TEXT("Game"); }

	/** 화면에 이 순서로 놓인다. */
	UPROPERTY(Config, EditAnywhere, Category = "Agents")
	TArray<TSoftObjectPtr<UWDAgentDefinition>> Agents;

	/** 명단이 비었거나 고를 요원이 없을 때 받는 요원. */
	UPROPERTY(Config, EditAnywhere, Category = "Agents")
	TSoftObjectPtr<UWDAgentDefinition> DefaultAgent;

	/** 명단을 불러온다. 없는 에셋은 빼고 경고. */
	TArray<const UWDAgentDefinition*> LoadAgents() const;
};
