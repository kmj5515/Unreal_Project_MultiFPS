// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "WDProgressionTypes.generated.h"

/** How a match ended for one player. */
UENUM()
enum class EWDMatchResult : uint8
{
	/** Still playing, or left before the end. */
	None,
	Victory,
	Defeat,
	Draw
};

/** What a player earned in the current match, counted by the server. Not carried over by seamless travel. */
USTRUCT()
struct FWDMatchProgress
{
	GENERATED_BODY()

	UPROPERTY()
	int32 Experience = 0;

	UPROPERTY()
	int32 Revives = 0;

	UPROPERTY()
	int32 VehiclesDestroyed = 0;

	/** Teammates carried far enough to count (AWDGameMode::TransportMinDistance). */
	UPROPERTY()
	int32 Transports = 0;

	/** Seconds spent in the active zone while the player's team held it. */
	UPROPERTY()
	float ZoneTime = 0.f;

	/** Set once, when the match ends. */
	UPROPERTY()
	EWDMatchResult Result = EWDMatchResult::None;

	/** Adds Other's counts; takes its result when it has one. */
	void Add(const FWDMatchProgress& Other);
};

/**
 * A player's progress across matches: their name, total experience and record. Kept on the player's machine
 * (UWDProfileSubsystem); the server counts each match and the machine adds it up.
 */
USTRUCT()
struct FWDPlayerProfile
{
	GENERATED_BODY()

	/** Shown to other players; empty for the engine's default name. */
	UPROPERTY()
	FString DisplayName;

	UPROPERTY()
	int32 Experience = 0;

	/** Matches played to the end. */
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

	UPROPERTY()
	int32 Revives = 0;

	UPROPERTY()
	int32 VehiclesDestroyed = 0;

	UPROPERTY()
	int32 Transports = 0;

	UPROPERTY()
	float ZoneTime = 0.f;
};

/**
 * How experience turns into levels, under Project Settings > Game > MultiFPS Progression and saved to DefaultGame.ini.
 * Level 1 needs nothing and level 2 FirstLevelExperience; each level after takes LevelExperienceStep more than the one before.
 * What earns experience is set on the game mode, next to the money rewards.
 */
UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "MultiFPS Progression"))
class MULTIFPS_API UWDProgressionSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	virtual FName GetCategoryName() const override { return TEXT("Game"); }

	UPROPERTY(Config, EditAnywhere, Category = "Levels", meta = (ClampMin = "1"))
	int32 MaxLevel = 50;

	/** Experience from level 1 to 2. */
	UPROPERTY(Config, EditAnywhere, Category = "Levels", meta = (ClampMin = "1"))
	int32 FirstLevelExperience = 1000;

	/** How much more each level after needs than the one before. */
	UPROPERTY(Config, EditAnywhere, Category = "Levels", meta = (ClampMin = "0"))
	int32 LevelExperienceStep = 250;
};

namespace WDProgression
{
	constexpr int32 MaxNameLength = 20;

	/** The level Experience reaches, 1 to MaxLevel. */
	MULTIFPS_API int32 GetLevel(int32 Experience);

	/** Total experience Level needs; 0 for level 1. */
	MULTIFPS_API int32 GetLevelExperience(int32 Level);

	MULTIFPS_API int32 GetMaxLevel();

	/** Name trimmed, without control characters and cut to MaxNameLength. */
	MULTIFPS_API FString SanitizeName(const FString& Name);
}
