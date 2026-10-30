// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "UI/WDHUDElementWidget.h"
#include "UI/WDMapImage.h"
#include "WDHUDMapElements.generated.h"

class AWDPlayerController;

/**
 * 월드 위에 놓이는 마커: 팀 핑(누가 찍었는지, 무엇을 가리키는지, 거리). 시야 밖이면 그쪽 화면 가장자리(플레이어 뒤쪽
 * 포함)에 방향 화살표와 함께 남는다. 뷰를 매 프레임 따라가므로 Paint에서 그린다. 표시할 것이 없으면 숨긴다.
 */
UCLASS(meta = (DisableNativeTick))
class MULTIFPS_API UWDWorldMarkersWidget : public UWDHUDElementWidget
{
	GENERATED_BODY()

protected:
	virtual void NativeConstruct() override;
	virtual void BindController(AWDPlayerController& Controller) override;
	virtual void UnbindController(AWDPlayerController& Controller) override;
	virtual void OnPlayerStateChanged(AWDPlayerState* OldPlayerState, AWDPlayerState* NewPlayerState) override;
	virtual void OnLocalTeamChanged() override;
	virtual int32 NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

private:
	void HandlePingsChanged();

	/** 표시할 팀원이나 핑이 있는 동안 보인다. */
	void UpdateVisibility();

	/** 시야 안의 살아 있는 팀원 이름을 머리 위에 표시한다. 벽 뒤여도 보인다. */
	void PaintTeammates(const APlayerController& Controller, const FVector& ViewLocation, const FRotator& ViewRotation, const FGeometry& Geometry,
		FSlateWindowElementList& OutDrawElements, int32 LayerId) const;

	/**
	 * Location의 마커가 놓일 화면 위치: 시야 안이면 투영된 위치, 아니면 그쪽 화면 가장자리에서 Inset만큼 안쪽.
	 * 가장자리로 갔는지 반환하며, OutDirection은 화면에서 그쪽으로 향하는 방향이다.
	 */
	static bool PlaceMarker(const APlayerController& Controller, const FVector& ViewLocation, const FRotator& ViewRotation, const FVector& Location,
		const FVector2f& Size, float Inset, FVector2f& OutCenter, FVector2f& OutDirection);
	/** Center의 반지름 Radius 마커 바로 바깥에서 Direction을 가리키는 화살표. */
	static void DrawEdgeArrow(FSlateWindowElementList& OutDrawElements, int32 LayerId, const FGeometry& Geometry, const FVector2f& Center, float Radius,
		const FVector2f& Direction, const FLinearColor& Color);
};

/**
 * 왼쪽 위 모서리의 정사각 미니맵: 로컬 플레이어 주변의 레벨 지도 이미지를 시선이 위를 향하게 돌려 보여주고, 로컬 팀
 * 플레이어, 팀 핑(가장자리에 유지), 북쪽을 표시한다. 뷰를 매 프레임 따라가므로 Paint에서 그린다. 살아 있는 폰이
 * 없으면 비어 있다.
 */
UCLASS(meta = (DisableNativeTick))
class MULTIFPS_API UWDMinimapWidget : public UWDHUDElementWidget
{
	GENERATED_BODY()

protected:
	virtual void NativeConstruct() override;
	virtual int32 NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

	UPROPERTY(EditDefaultsOnly, Category = "HUD", meta = (ClampMin = "50"))
	float MinimapSize = 220.f;

	/** 미니맵 중심에서 가장자리까지의 월드 거리. */
	UPROPERTY(EditDefaultsOnly, Category = "HUD", meta = (ClampMin = "1000", Units = "cm"))
	float MinimapRange = 4000.f;

private:
	UPROPERTY(Transient)
	FWDMapImage Image;
};

/**
 * 하단 중앙의 나침반 띠: 로컬 플레이어 시선 주변의 방위와 각도, 진행 방향, 팀 핑의 방향. Paint에서 그린다. 살아
 * 있는 폰이 없으면 비어 있다.
 */
UCLASS(meta = (DisableNativeTick))
class MULTIFPS_API UWDCompassWidget : public UWDHUDElementWidget
{
	GENERATED_BODY()

protected:
	virtual int32 NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

	UPROPERTY(EditDefaultsOnly, Category = "HUD", meta = (ClampMin = "100"))
	float CompassWidth = 480.f;

	UPROPERTY(EditDefaultsOnly, Category = "HUD", meta = (ClampMin = "10"))
	float CompassHeight = 34.f;

	/** 띠가 보여주는 수평선 범위. */
	UPROPERTY(EditDefaultsOnly, Category = "HUD", meta = (ClampMin = "30", ClampMax = "360", Units = "deg"))
	float CompassSpan = 180.f;
};
