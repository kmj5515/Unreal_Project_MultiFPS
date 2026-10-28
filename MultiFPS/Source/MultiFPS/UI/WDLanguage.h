// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

/**
 * The language the game is shown in. Until a player picks one, the engine follows the system's; the pick is kept in
 * GameUserSettings.ini ([Internationalization] Culture), which the engine reads back at startup.
 * The translations are Content/Localization/Game (see Config/Localization/Game.ini).
 */
namespace WDLanguage
{
	/** The cultures the game has text for, e.g. "en", "ko", sorted. */
	MULTIFPS_API TArray<FString> GetAvailableLanguages();

	/** The culture the game is shown in now. */
	MULTIFPS_API FString GetCurrentLanguage();

	/** Culture's name in its own language, e.g. "한국어" for "ko", so players find theirs whatever is shown now. */
	MULTIFPS_API FText GetLanguageDisplayName(const FString& Culture);

	/**
	 * Shows the game in Culture from now on, also after a restart. False, changing nothing, unless the game has text for it.
	 * In the editor it sets the preview game language instead, which play sessions are shown in.
	 */
	MULTIFPS_API bool SetLanguage(const FString& Culture);
}
