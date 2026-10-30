// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "WDInputSettings.generated.h"

class UWDCharacterInputConfig;
class UWDPlayerInputConfig;

/**
 * 프로젝트 전체 입력 설정: Project Settings > Game > MultiFPS Input에 있으며 DefaultInput.ini에 저장된다.
 * 클래스는 자기 InputConfig 프로퍼티로 설정을 덮어쓸 수 있다.
 */
UCLASS(Config = Input, DefaultConfig, meta = (DisplayName = "MultiFPS Input"))
class MULTIFPS_API UWDInputSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	virtual FName GetCategoryName() const override { return TEXT("Game"); }

	UPROPERTY(Config, EditAnywhere, Category = "Input")
	TSoftObjectPtr<UWDPlayerInputConfig> PlayerInput;

	UPROPERTY(Config, EditAnywhere, Category = "Input")
	TSoftObjectPtr<UWDCharacterInputConfig> CharacterInput;
};
