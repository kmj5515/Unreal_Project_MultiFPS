// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "UI/WDMapImage.h"
#include "UI/WDMenuWidget.h"
#include "WDMapWidget.generated.h"

class APlayerStart;
class AWDGameState;
class AWDDeviceWeapon;
class UTextBlock;

/**
 * 지도 본체. Paint에서 그린다: 레벨의 탑다운 이미지(AWDMapInfo) 또는 스폰에 맞춘 단색 영역,
 * GridSpacing마다 격자, 양 팀의 스폰(로컬 팀은 팀 색), 로컬 팀의 살아 있는 플레이어, 팀 핑, 로컬 플레이어.
 *
 * 지도 이미지처럼 +X가 위, +Y가 오른쪽이다.
 *
 * 지점 고르기(BeginTargeting) 중에는 마우스를 받아, 사용자 둘레 사거리 원과 커서 자리를 그리고 클릭한 곳을
 * 서버로 보낸다(AWDPlayerController::ServerUseMapTarget). 사거리 밖은 붉게 그리고 클릭해도 보내지 않는다.
 */
UCLASS(meta = (DisableNativeTick))
class MULTIFPS_API UWDMapViewWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	/** 지도 지정 능력 AbilitySlot(EWDWeaponSlot)의 지점 고르기를 시작한다. 지점을 보내면 OnChosen. */
	void BeginTargeting(uint8 AbilitySlot, FSimpleDelegate OnChosen);
	void EndTargeting();
	bool IsTargeting() const { return TargetSlot != INDEX_NONE; }

protected:
	virtual void NativeConstruct() override;
	virtual FReply NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;
	virtual FReply NativeOnMouseMove(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;
	virtual void NativeOnMouseLeave(const FPointerEvent& InMouseEvent) override;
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

	/** 고르는 중인 능력. 없거나 다 썼으면 null. */
	const AWDDeviceWeapon* GetTargetDevice() const;
	/** 위젯 안 위치의 월드 XY. 지도 정사각형 밖이면 false. */
	bool LocalToWorld(const FGeometry& Geometry, const FVector2f& LocalPosition, FVector2D& OutWorld) const;
	/** 사용자에서 사거리 안인지. */
	bool IsInTargetRange(const FVector2D& World) const;
	/** 지도 이미지에는 높이가 없으므로 그 자리의 사용자 높이로 지도 위치를 구한다. */
	FVector WorldXYToLocation(const FVector2D& World) const;

	UPROPERTY(Transient)
	FWDMapImage Image;

	int32 TargetSlot = INDEX_NONE;
	FSimpleDelegate OnTargetChosen;
	/** 커서가 지도 위에 있을 때 그 월드 XY. */
	TOptional<FVector2D> HoverWorld;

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

	/** 지도 지정 능력 AbilitySlot의 지점 고르기로 바꾼다. 지점을 보내면 지도가 닫힌다. */
	void BeginTargeting(uint8 AbilitySlot);

protected:
	virtual void NativeOnInitialized() override;
	virtual void NativeOnDeactivated() override;
	virtual const UInputAction* GetToggleAction(const UWDPlayerInputConfig& Config) const override;

	UPROPERTY(BlueprintReadOnly, Category = "Map", meta = (BindWidgetOptional))
	TObjectPtr<UWDMapViewWidget> MapView;

	UPROPERTY(BlueprintReadOnly, Category = "Map", meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> TitleText;

	/** 지점 고르기 중에만 보이는 안내. */
	UPROPERTY(BlueprintReadOnly, Category = "Map", meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> TargetHintText;

private:
	void BuildDefaultLayout();
	void UpdateTitle();
};
