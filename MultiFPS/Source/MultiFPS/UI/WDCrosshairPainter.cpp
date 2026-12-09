// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/WDCrosshairPainter.h"
#include "Settings/WDCrosshairStyle.h"
#include "Settings/WDGameUserSettings.h"
#include "UI/WDUIStyle.h"

namespace WDCrosshairPainter
{
	namespace
	{
		constexpr float OutlineWidth = 1.f;
		/** 외곽선 알파는 채움 알파에 이 비율. 꽉 찬 검정이면 조준선이 굵어 보인다. */
		constexpr float OutlineAlphaScale = 0.6f;
		/** 퍼짐 없는 무기의 점이 너무 작아 안 보이지 않게. */
		constexpr float MinDotOnlySize = 2.f;

		struct FCrosshairRect
		{
			FVector2f TopLeft;
			FVector2f Size;
		};

		/** 홀수 두께에서 반 픽셀 가장자리가 흐려지지 않게 모서리를 픽셀에 맞춘다. */
		FCrosshairRect Snap(const FVector2f& TopLeft, const FVector2f& Size)
		{
			return { FVector2f(FMath::RoundToFloat(TopLeft.X), FMath::RoundToFloat(TopLeft.Y)), FVector2f(FMath::RoundToFloat(Size.X), FMath::RoundToFloat(Size.Y)) };
		}
	}

	int32 Paint(FSlateWindowElementList& Out, int32 Layer, const FGeometry& Geometry, const FVector2f& Center, const FWDCrosshairStyle& Style,
		float SpreadRadius, bool bDotOnly, float OpacityScale)
	{
		FLinearColor Color = Style.GetColor();
		Color.A = Style.Opacity * OpacityScale;
		if (Color.A <= KINDA_SMALL_NUMBER)
		{
			return Layer;
		}

		TArray<FCrosshairRect, TInlineAllocator<5>> Boxes;
		if (Style.bCenterDot || bDotOnly)
		{
			const float Size = bDotOnly ? FMath::Max(Style.DotSize, MinDotOnlySize) : Style.DotSize;
			Boxes.Add(Snap(Center - FVector2f(Size * 0.5f), FVector2f(Size)));
		}
		if (Style.bLines && !bDotOnly)
		{
			const float Gap = Style.bFollowSpread ? FMath::Max(SpreadRadius, Style.LineGap) : Style.LineGap;
			const float Length = Style.LineLength;
			const float Half = Style.LineThickness * 0.5f;
			const FVector2f Across(Length, Style.LineThickness);
			const FVector2f Along(Style.LineThickness, Length);
			Boxes.Add(Snap(FVector2f(Center.X + Gap, Center.Y - Half), Across));
			Boxes.Add(Snap(FVector2f(Center.X - Gap - Length, Center.Y - Half), Across));
			Boxes.Add(Snap(FVector2f(Center.X - Half, Center.Y + Gap), Along));
			Boxes.Add(Snap(FVector2f(Center.X - Half, Center.Y - Gap - Length), Along));
		}

		if (Style.bOutline)
		{
			const FLinearColor OutlineColor(0.f, 0.f, 0.f, Color.A * OutlineAlphaScale);
			for (const FCrosshairRect& Box : Boxes)
			{
				WDUIStyle::DrawBox(Out, Layer, Geometry, Box.TopLeft - FVector2f(OutlineWidth), Box.Size + FVector2f(OutlineWidth * 2.f), OutlineColor);
			}
		}
		for (const FCrosshairRect& Box : Boxes)
		{
			WDUIStyle::DrawBox(Out, Layer + 1, Geometry, Box.TopLeft, Box.Size, Color);
		}
		return Layer + 1;
	}
}

void UWDCrosshairPreviewWidget::NativeConstruct()
{
	Super::NativeConstruct();
	if (UWDGameUserSettings* Settings = UWDGameUserSettings::Get())
	{
		ChangedHandle = Settings->OnCrosshairChanged.AddUObject(this, &ThisClass::HandleCrosshairChanged);
	}
}

void UWDCrosshairPreviewWidget::NativeDestruct()
{
	if (UWDGameUserSettings* Settings = UWDGameUserSettings::Get())
	{
		Settings->OnCrosshairChanged.Remove(ChangedHandle);
	}
	ChangedHandle.Reset();
	Super::NativeDestruct();
}

void UWDCrosshairPreviewWidget::HandleCrosshairChanged()
{
	Invalidate(EInvalidateWidgetReason::Paint);
}

int32 UWDCrosshairPreviewWidget::NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	LayerId = Super::NativePaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, LayerId, InWidgetStyle, bParentEnabled);

	const UWDGameUserSettings* Settings = UWDGameUserSettings::Get();
	if (!Settings)
	{
		return LayerId;
	}

	// 왼쪽 어두운 바닥 · 오른쪽 밝은 하늘 · 벽 쪽 색. 실제 맵에서 조준선이 놓이는 두 극단
	const FVector2f Size = AllottedGeometry.GetLocalSize();
	const FVector2f HalfSize(Size.X * 0.5f, Size.Y);
	const FLinearColor Backgrounds[] = { FLinearColor(0.04f, 0.045f, 0.05f), FLinearColor(0.72f, 0.74f, 0.75f) };
	int32 MaxLayer = LayerId;
	for (int32 Index = 0; Index < static_cast<int32>(UE_ARRAY_COUNT(Backgrounds)); ++Index)
	{
		const FVector2f TopLeft(HalfSize.X * Index, 0.f);
		WDUIStyle::DrawBox(OutDrawElements, LayerId + 1, AllottedGeometry, TopLeft, HalfSize, Backgrounds[Index]);
		MaxLayer = FMath::Max(MaxLayer, WDCrosshairPainter::Paint(OutDrawElements, LayerId + 2, AllottedGeometry, TopLeft + HalfSize * 0.5f,
			Settings->GetCrosshair(), 0.f, false, 1.f));
	}
	return MaxLayer;
}
