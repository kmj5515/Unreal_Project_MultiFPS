// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "WDProgressionTypes.generated.h"

/** 한 플레이어에게 매치가 어떻게 끝났는지. */
UENUM()
enum class EWDMatchResult : uint8
{
	/** 아직 뛰는 중이거나 끝나기 전에 나갔다. */
	None,
	Victory,
	Defeat,
	Draw
};

/** 서버가 센, 현재 매치에서 플레이어가 번 것. 심리스 트래블로 이어지지 않는다. */
USTRUCT()
struct FWDMatchProgress
{
	GENERATED_BODY()

	UPROPERTY()
	int32 Experience = 0;


	/** 매치가 끝날 때 한 번 정해진다. */
	UPROPERTY()
	EWDMatchResult Result = EWDMatchResult::None;

	/** Other의 횟수를 더한다. 결과가 있으면 그것을 가져온다. */
	void Add(const FWDMatchProgress& Other);
};

/**
 * 매치를 넘는 플레이어의 진행도: 이름, 총 경험치, 기록. 플레이어 컴퓨터에 저장된다
 * (UWDProfileSubsystem). 서버가 매치마다 세고 그 머신이 합산한다.
 */
USTRUCT()
struct FWDPlayerProfile
{
	GENERATED_BODY()

	/** 다른 플레이어에게 보이는 이름. 비어 있으면 엔진 기본 이름. */
	UPROPERTY()
	FString DisplayName;

	UPROPERTY()
	int32 Experience = 0;

	/** 끝까지 한 매치 수. */
	UPROPERTY()
	int32 Matches = 0;

	UPROPERTY()
	int32 Victories = 0;

	UPROPERTY()
	int32 Defeats = 0;

	UPROPERTY()
	int32 Draws = 0;

	UPROPERTY()
	int32 Kills = 0;

	UPROPERTY()
	int32 Deaths = 0;

};

/**
 * 경험치가 레벨로 바뀌는 방식. 프로젝트 설정 > 게임 > MultiFPS Progression에서 정하며 DefaultGame.ini에 저장된다.
 * 레벨 1은 필요 경험치가 없고 레벨 2는 FirstLevelExperience, 이후 레벨마다 LevelExperienceStep씩 더 필요하다.
 * 무엇이 경험치를 주는지는 게임 모드에서 돈 보상 옆에 설정한다.
 */
UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "MultiFPS Progression"))
class MULTIFPS_API UWDProgressionSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	virtual FName GetCategoryName() const override { return TEXT("Game"); }

	UPROPERTY(Config, EditAnywhere, Category = "Levels", meta = (ClampMin = "1"))
	int32 MaxLevel = 50;

	/** 레벨 1에서 2까지의 경험치. */
	UPROPERTY(Config, EditAnywhere, Category = "Levels", meta = (ClampMin = "1"))
	int32 FirstLevelExperience = 1000;

	/** 이후 레벨마다 이전 레벨보다 더 필요한 경험치. */
	UPROPERTY(Config, EditAnywhere, Category = "Levels", meta = (ClampMin = "0"))
	int32 LevelExperienceStep = 250;
};

namespace WDProgression
{
	constexpr int32 MaxNameLength = 20;

	/** Experience가 도달하는 레벨. 1부터 MaxLevel. */
	MULTIFPS_API int32 GetLevel(int32 Experience);

	/** Level에 필요한 총 경험치. 레벨 1은 0. */
	MULTIFPS_API int32 GetLevelExperience(int32 Level);

	MULTIFPS_API int32 GetMaxLevel();

	/** 이름을 다듬은 것. 제어 문자를 없애고 MaxNameLength로 자른다. */
	MULTIFPS_API FString SanitizeName(const FString& Name);
}
