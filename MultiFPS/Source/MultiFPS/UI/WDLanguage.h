// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

/**
 * 게임이 표시되는 언어. 플레이어가 고르기 전에는 엔진이 시스템 언어를 따른다. 선택은
 * GameUserSettings.ini([Internationalization] Culture)에 저장되며 엔진이 시작 때 다시
 * 읽는다. 번역은 Content/Localization/Game에 있다(Config/Localization/Game.ini
 * 참고).
 */
namespace WDLanguage
{
	/** 게임에 텍스트가 있는 컬처, 예: "en", "ko". 정렬됨. */
	MULTIFPS_API TArray<FString> GetAvailableLanguages();

	/** 지금 게임이 표시되는 컬처. */
	MULTIFPS_API FString GetCurrentLanguage();

	/** Culture 이름을 그 언어로 표기한 것. 예: "ko"는 "한국어". 현재 표시 언어와 상관없이 플레이어가 자기 언어를 찾게 한다. */
	MULTIFPS_API FText GetLanguageDisplayName(const FString& Culture);

	/**
	 * 이제부터 게임을 Culture로 표시하며 재시작 후에도 유지한다. 게임에 그 컬처의 텍스트가 없으면 아무것도 바꾸지 않고
	 * false. 에디터에서는 대신 플레이 세션이 쓰는 프리뷰 게임 언어를 설정한다.
	 */
	MULTIFPS_API bool SetLanguage(const FString& Culture);
}
