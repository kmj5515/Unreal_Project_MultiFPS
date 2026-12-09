// Copyright Epic Games, Inc. All Rights Reserved.

#include "Settings/WDCrosshairStyle.h"

#define LOCTEXT_NAMESPACE "WDSettings"

namespace WDCrosshairColors
{
	// 흰색, 그리고 회색 · 모래색 맵에서 잘 보이는 채도 높은 색들. 빨강은 적 표시 색과 겹칠 수 있어 마지막
	const FLinearColor Colors[] =
	{
		FLinearColor(1.f, 1.f, 1.f),
		FLinearColor(0.3f, 1.f, 0.3f),
		FLinearColor(1.f, 0.95f, 0.2f),
		FLinearColor(0.2f, 1.f, 1.f),
		FLinearColor(1.f, 0.35f, 0.9f),
		FLinearColor(1.f, 0.25f, 0.2f),
	};
	constexpr int32 Num = UE_ARRAY_COUNT(Colors);
}

FLinearColor FWDCrosshairStyle::GetColor() const
{
	return WDCrosshairColors::Colors[FMath::Clamp(ColorIndex, 0, WDCrosshairColors::Num - 1)];
}

TArray<FText> FWDCrosshairStyle::GetColorNames()
{
	return {
		LOCTEXT("CrosshairWhite", "White"),
		LOCTEXT("CrosshairGreen", "Green"),
		LOCTEXT("CrosshairYellow", "Yellow"),
		LOCTEXT("CrosshairCyan", "Cyan"),
		LOCTEXT("CrosshairPink", "Pink"),
		LOCTEXT("CrosshairRed", "Red"),
	};
}

void FWDCrosshairStyle::Sanitize()
{
	ColorIndex = FMath::Clamp(ColorIndex, 0, WDCrosshairColors::Num - 1);
	Opacity = FMath::Clamp(Opacity, MinOpacity, 1.f);
	DotSize = FMath::Clamp(DotSize, MinThickness, MaxThickness);
	LineLength = FMath::Clamp(LineLength, MinLength, MaxLength);
	LineThickness = FMath::Clamp(LineThickness, MinThickness, MaxThickness);
	LineGap = FMath::Clamp(LineGap, 0.f, MaxGap);
	if (!bLines && !bCenterDot)
	{
		bCenterDot = true;
	}
}

#undef LOCTEXT_NAMESPACE
