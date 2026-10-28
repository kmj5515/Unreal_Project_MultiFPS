// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "WDAudioSettings.generated.h"

class USoundClass;
class USoundMix;

/** A kind of sound the player sets the volume of on its own, such as effects or the interface. */
USTRUCT()
struct FWDVolumeCategory
{
	GENERATED_BODY()

	/** Key the player's volume is saved under in GameUserSettings.ini; keep it once players have saved it. */
	UPROPERTY(EditAnywhere, Category = "Volume")
	FName Name;

	/** Shown in the settings screen's sound page. */
	UPROPERTY(EditAnywhere, Category = "Volume")
	FText DisplayName;

	/** Sounds of this class and its child classes follow the volume. */
	UPROPERTY(EditAnywhere, Category = "Volume")
	TSoftObjectPtr<USoundClass> SoundClass;
};

/**
 * The volume categories the settings screen offers, under Project Settings > Game > MultiFPS Audio and saved to
 * DefaultGame.ini. Each is a sound class; UWDGameUserSettings sets the player's volume for it as a class override in
 * VolumeMix, kept pushed on every audio device. Sounds with no class of their own play in the engine's default
 * sound class (Audio > Default Sound Class), which should be one of these.
 */
UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "MultiFPS Audio"))
class MULTIFPS_API UWDAudioSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	virtual FName GetCategoryName() const override { return TEXT("Game"); }

	/** Carries the categories' volumes; its own adjusters are left empty. */
	UPROPERTY(Config, EditAnywhere, Category = "Volume")
	TSoftObjectPtr<USoundMix> VolumeMix;

	/** In the order the sound page lists them, under the master volume. */
	UPROPERTY(Config, EditAnywhere, Category = "Volume")
	TArray<FWDVolumeCategory> VolumeCategories;
};
