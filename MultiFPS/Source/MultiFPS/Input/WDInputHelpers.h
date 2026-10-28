// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "UObject/SoftObjectPtr.h"

class AController;
class APlayerController;
class ULocalPlayer;
class UInputAction;
class UInputMappingContext;

namespace WDInput
{
	/** Logs that User has no input config: neither its override nor the project default (UWDInputSettings) loads. */
	MULTIFPS_API void ReportMissingConfig(const UObject& User, const FSoftObjectPath& Path);

	/** Loads Override, or the project Default when Override is unset. Null, with an error logged, when that fails. */
	template<typename TConfig>
	TConfig* LoadConfig(const TSoftObjectPtr<TConfig>& Override, const TSoftObjectPtr<TConfig>& Default, const UObject& User)
	{
		const TSoftObjectPtr<TConfig>& Chosen = Override.IsNull() ? Default : Override;
		TConfig* Config = Chosen.LoadSynchronous();
		if (!Config)
		{
			ReportMissingConfig(User, Chosen.ToSoftObjectPath());
		}
		return Config;
	}

	/** Removes Context from the old controller's local player and adds it to the new one's. Either may be null or remote. */
	MULTIFPS_API void MoveMappingContext(const UInputMappingContext* Context, int32 Priority, const AController* OldController, const AController* NewController);

	/** The mapping contexts of every input config in UWDInputSettings, on foot first; loaded if they are not. */
	MULTIFPS_API TArray<const UInputMappingContext*> GetProjectContexts();

	/**
	 * Registers the project's mapping contexts with LocalPlayer's Enhanced Input user settings, so the keys the player
	 * has rebound apply to them and the settings screen lists them, whether or not they are in use now.
	 */
	MULTIFPS_API void RegisterPlayerMappableKeys(ULocalPlayer* LocalPlayer);

	/** The first key Controller's player has mapped to Action as players see it, e.g. "F"; Fallback until input is set up. */
	MULTIFPS_API FText GetMappedKeyName(const APlayerController* Controller, const UInputAction* Action, const FText& Fallback);
}
