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
	/** User에 입력 설정이 없음을 로그로 남긴다: 오버라이드도 프로젝트 기본값(UWDInputSettings)도 불러와지지 않는다. */
	MULTIFPS_API void ReportMissingConfig(const UObject& User, const FSoftObjectPath& Path);

	/** Override를 불러오고, 없으면 프로젝트 기본값을 불러온다. 실패하면 에러를 로그로 남기고 null. */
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

	/** 이전 컨트롤러의 로컬 플레이어에서 Context를 떼어 새 컨트롤러에 추가한다. 둘 중 하나는 null이거나 원격일 수 있다. */
	MULTIFPS_API void MoveMappingContext(const UInputMappingContext* Context, int32 Priority, const AController* OldController, const AController* NewController);

	/** UWDInputSettings의 모든 입력 설정의 매핑 컨텍스트. 걷기 입력이 먼저이며, 불러오지 않았으면 불러온다. */
	MULTIFPS_API TArray<const UInputMappingContext*> GetProjectContexts();

	/**
	 * 프로젝트 매핑 컨텍스트를 LocalPlayer의 Enhanced Input 사용자 설정에 등록해, 플레이어가 바꾼 키가
	 * 적용되고 지금 쓰이지 않아도 설정 화면에 나열되게 한다.
	 */
	MULTIFPS_API void RegisterPlayerMappableKeys(ULocalPlayer* LocalPlayer);

	/** Controller의 플레이어가 Action에 매핑한 첫 키를 플레이어에게 보이는 대로(예: "F"). 입력이 준비되기 전에는 Fallback. */
	MULTIFPS_API FText GetMappedKeyName(const APlayerController* Controller, const UInputAction* Action, const FText& Fallback);
}
