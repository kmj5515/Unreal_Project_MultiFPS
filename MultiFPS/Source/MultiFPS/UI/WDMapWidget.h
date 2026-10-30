// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "UI/WDMapImage.h"
#include "UI/WDMenuWidget.h"
#include "WDMapWidget.generated.h"

class APlayerStart;
class AWDGameState;
class UTextBlock;

/**
 * 지도 본체. Paint에서 그린다: 레벨의 탑다운 이미지(AWDMapInfo) 또는 스폰에 맞춘 단색 영역,
 * GridSpacing마다 격자, 양 팀의 스폰(로컬 팀은 팀 색), 로컬 팀의 살아 있는 플레이어, 팀 핑, 로컬 플레이어.
 *
 * 지도 이미지처럼 +X가 위, +Y가 오른쪽이다.
 */
UCLASS(meta = (DisableNativeTick))
class MULTIFPS_API UWDMapViewWidget : public UUserWidget
{
	GENERATED_BODY()

protected:
	virtual void NativeConstruct() override;
	virtual int32 NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

	UPROPERTY(EditDefaultsOnly, Category = "Map", meta = (ClampMin = "100", Units = "cm"))
	float GridSpacing = 1000.f;

private:
	/** 지도 이미지와 스폰을 찾는다. 레벨 액터라서 한 번이면 충분하다. */
	void GatherWorld();

	/** Geometry 안에서 지도가 채우는 정사각형. */
	void GetMapSquare(const FGeometry& Geometry, FVector2f& OutOrigin, float& OutSize) const;
	FVector2f WorldToMap(const FVector& Location, const FVector2f& Origin, float Size) const;

	AWDGameState* GetWDGameState() const;
	int32 GetLocalTeam() const;

	UPROPERTY(Transient)
	FWDMapImage Image;

	TArray<TWeakObjectPtr<APlayerStart>> Starts;
};

/**
 * 지도 화면: 지도와 옆의 범례. 지도 키로 열고 닫는다. Tick하지 않으며 지도는 프레임마다 다시 그려진다.
 *
 * 디자이너 레이아웃이 없으면 위젯이 코드로 기본 레이아웃을 만든다. 블루프린트 서브클래스는 자체 레이아웃을 쓰고
 * BindWidgetOptional 위젯을 이름으로 바인딩할 수 있다.
 */
UCLASS(meta = (DisableNativeTick))
class MULTIFPS_API UWDMapWidget : public UWDMenuWidget
{
	GENERATED_BODY()

public:
	UWDMapWidget(const FObjectInitializer& ObjectInitializer);

protected:
	virtual void NativeOnInitialized() override;
	virtual const UInputAction* GetToggleAction(const UWDPlayerInputConfig& Config) const override;

	UPROPERTY(BlueprintReadOnly, Category = "Map", meta = (BindWidgetOptional))
	TObjectPtr<UWDMapViewWidget> MapView;

	UPROPERTY(BlueprintReadOnly, Category = "Map", meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> TitleText;

private:
	void BuildDefaultLayout();
};
