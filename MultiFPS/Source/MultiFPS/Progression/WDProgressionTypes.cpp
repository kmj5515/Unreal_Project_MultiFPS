// Copyright Epic Games, Inc. All Rights Reserved.

#include "Progression/WDProgressionTypes.h"

void FWDMatchProgress::Add(const FWDMatchProgress& Other)
{
	Experience += Other.Experience;
	Revives += Other.Revives;
	VehiclesDestroyed += Other.VehiclesDestroyed;
	Transports += Other.Transports;
	ZoneTime += Other.ZoneTime;
	if (Other.Result != EWDMatchResult::None)
	{
		Result = Other.Result;
	}
}

namespace WDProgression
{
	int32 GetMaxLevel()
	{
		return FMath::Max(GetDefault<UWDProgressionSettings>()->MaxLevel, 1);
	}

	int32 GetLevelExperience(int32 Level)
	{
		const UWDProgressionSettings* Settings = GetDefault<UWDProgressionSettings>();
		// Sum of First + Step * (k - 1) for k = 1 .. Level - 1
		const int64 Steps = FMath::Clamp(Level, 1, GetMaxLevel()) - 1;
		const int64 Total = Steps * Settings->FirstLevelExperience + Settings->LevelExperienceStep * Steps * (Steps - 1) / 2;
		return static_cast<int32>(FMath::Min<int64>(Total, MAX_int32));
	}

	int32 GetLevel(int32 Experience)
	{
		int32 Level = 1;
		const int32 MaxLevel = GetMaxLevel();
		while (Level < MaxLevel && Experience >= GetLevelExperience(Level + 1))
		{
			++Level;
		}
		return Level;
	}

	FString SanitizeName(const FString& Name)
	{
		FString Clean;
		for (const TCHAR Character : Name)
		{
			if (!FChar::IsControl(Character))
			{
				Clean.AppendChar(Character);
			}
		}
		Clean.TrimStartAndEndInline();
		return Clean.Left(MaxNameLength);
	}
}
