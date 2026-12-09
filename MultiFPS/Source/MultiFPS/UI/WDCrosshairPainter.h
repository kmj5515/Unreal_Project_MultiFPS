// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "WDCrosshairPainter.generated.h"

struct FWDCrosshairStyle;

namespace WDCrosshairPainter
{
	/**
	 * Center에 Style대로 조준선을 그리고 마지막으로 쓴 레이어를 돌려준다(외곽선은 Layer, 채움은 Layer + 1).
	 * SpreadRadius: 탄퍼짐 원뿔이 화면에서 덮는 반지름 — 퍼짐을 따르는 스타일이면 선 간격이 이보다 작아지지 않는다.
	 * bDotOnly: 퍼짐이 없는 무기(근접 · 투척)라 선 없이 가운데 점만.
	 * OpacityScale: 조준 중 사라지는 정도 등 스타일 불투명도에 곱함.
	 */
	int32 Paint(FSlateWindowElementList& Out, int32 Layer, const FGeometry& Geometry, const FVector2f& Center, const FWDCrosshairStyle& Style,
		float SpreadRadius, bool bDotOnly, float OpacityScale);
}

/**
 * 설정 화면의 조준선 미리보기: 어두운 · 밝은 배경 위에 하나씩 그려 외곽선 효과를 비교할 수 있다.
 * 설정이 바뀔 때만 다시 그린다(OnCrosshairChanged).
 */
UCLASS(meta = (DisableNativeTick))
class MULTIFPS_API UWDCrosshairPreviewWidget : public UUserWidget
{
	GENERATED_BODY()

protected:
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;
	virtual int32 NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

private:
	void HandleCrosshairChanged();

	FDelegateHandle ChangedHandle;
};
