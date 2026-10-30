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
			// 에디터는 플레이 세션을 프리뷰 게임 언어로 표시하며 자체 UI 언어는 건드리지 않는다
			FTextLocalizationManager::Get().ConfigureGameLocalizationPreviewLanguage(Culture);
			FTextLocalizationManager::Get().EnableGameLocalizationPreview(Culture);
			UE_LOG(LogMultiFPS, Log, TEXT("Preview language set to %s"), *Culture);
			return true;
		}
#endif
		// 게임의 컬처 설정으로 저장해야 유지된다
		UKismetInternationalizationLibrary::SetCurrentCulture(Culture, /*SaveToConfig*/ true);
		UE_LOG(LogMultiFPS, Log, TEXT("Language set to %s"), *Culture);
		return true;
	}
}
