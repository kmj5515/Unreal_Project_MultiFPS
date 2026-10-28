// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/WDLanguage.h"
#include "Internationalization/Culture.h"
#include "Internationalization/TextLocalizationManager.h"
#include "Kismet/KismetInternationalizationLibrary.h"
#include "MultiFPS.h"

namespace WDLanguage
{
	TArray<FString> GetAvailableLanguages()
	{
		TArray<FString> Cultures = FTextLocalizationManager::Get().GetLocalizedCultureNames(ELocalizationLoadFlags::Game);
		Cultures.Sort();
		return Cultures;
	}

	FString GetCurrentLanguage()
	{
#if WITH_EDITOR
		if (GIsEditor && FTextLocalizationManager::Get().IsGameLocalizationPreviewEnabled())
		{
			return FTextLocalizationManager::Get().GetConfiguredGameLocalizationPreviewLanguage();
		}
#endif
		return FInternationalization::Get().GetCurrentLanguage()->GetName();
	}

	FText GetLanguageDisplayName(const FString& Culture)
	{
		const FCulturePtr Found = FInternationalization::Get().GetCulture(Culture);
		return FText::AsCultureInvariant(Found.IsValid() ? Found->GetNativeName() : Culture);
	}

	bool SetLanguage(const FString& Culture)
	{
		if (!GetAvailableLanguages().Contains(Culture))
		{
			UE_LOG(LogMultiFPS, Warning, TEXT("The game has no text in %s"), *Culture);
			return false;
		}

#if WITH_EDITOR
		if (GIsEditor)
		{
			// The editor shows play sessions in its preview game language, leaving its own UI language alone
			FTextLocalizationManager::Get().ConfigureGameLocalizationPreviewLanguage(Culture);
			FTextLocalizationManager::Get().EnableGameLocalizationPreview(Culture);
			UE_LOG(LogMultiFPS, Log, TEXT("Preview language set to %s"), *Culture);
			return true;
		}
#endif
		// Saving it as the game's culture setting is what makes it stick
		UKismetInternationalizationLibrary::SetCurrentCulture(Culture, /*SaveToConfig*/ true);
		UE_LOG(LogMultiFPS, Log, TEXT("Language set to %s"), *Culture);
		return true;
	}
}
