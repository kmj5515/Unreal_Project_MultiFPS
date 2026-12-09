// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "WDCrosshairStyle.generated.h"

/**
 * 플레이어가 고르는 조준선 모양. UWDGameUserSettings가 GameUserSettings.ini에 통째로 저장한다.
 * 길이 · 두께 · 간격 · 점 크기의 단위는 화면 UI 단위(DPI 배율 적용 전 픽셀).
 * 그리기는 WDCrosshairPainter(HUD와 설정 화면 미리보기가 같이 씀).
 */
USTRUCT()
struct MULTIFPS_API FWDCrosshairStyle
{
	GENERATED_BODY()

	/** GetColorNames의 인덱스. */
	UPROPERTY()
	int32 ColorIndex = 0;

	/** 0~1. 조준 중 사라지는 것과는 따로 곱한다. */
	UPROPERTY()
	float Opacity = 0.85f;

	/** 밝은 배경에서도 보이게 검은 테두리 1단위. */
	UPROPERTY()
	bool bOutline = true;

	UPROPERTY()
	bool bCenterDot = false;

	/** 정사각형 한 변. */
	UPROPERTY()
	float DotSize = 2.f;

	/** 네 방향 선. 끄고 가운데 점도 끄면 아무것도 안 보이므로 Sanitize가 점을 켠다. */
	UPROPERTY()
	bool bLines = true;

	UPROPERTY()
	float LineLength = 10.f;

	UPROPERTY()
	float LineThickness = 2.f;

	/** 가운데에서 선까지 최소 거리. 퍼짐을 따르면 퍼짐 원이 이보다 클 때 더 벌어진다. */
	UPROPERTY()
	float LineGap = 4.f;

	/** 무기 탄퍼짐(이동 · 연사)만큼 선이 벌어진다. 끄면 항상 LineGap. */
	UPROPERTY()
	bool bFollowSpread = true;

	static constexpr float MinLength = 1.f;
	static constexpr float MaxLength = 20.f;
	static constexpr float MinThickness = 1.f;
	static constexpr float MaxThickness = 6.f;
	static constexpr float MaxGap = 20.f;
	static constexpr float MinOpacity = 0.1f;

	FLinearColor GetColor() const;
	static TArray<FText> GetColorNames();

	/** ini를 손으로 고쳤거나 옛 값이어도 그릴 수 있는 범위로. */
	void Sanitize();
};
