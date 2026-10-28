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
 * The map itself, drawn in paint: the level's top-down image (AWDMapInfo) or a plain field sized to the spawns, a
 * grid every GridSpacing, both sides' spawns (the local team's in its colour), the local team's living players, the
 * team's pings and the local player.
 *
 * +X is up and +Y is right, as in the map image.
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
	/** Finds the map image and the spawns; they are level actors, so once is enough. */
	void GatherWorld();

	/** The square the map fills inside Geometry. */
	void GetMapSquare(const FGeometry& Geometry, FVector2f& OutOrigin, float& OutSize) const;
	FVector2f WorldToMap(const FVector& Location, const FVector2f& Origin, float Size) const;

	AWDGameState* GetWDGameState() const;
	int32 GetLocalTeam() const;

	UPROPERTY(Transient)
	FWDMapImage Image;

	TArray<TWeakObjectPtr<APlayerStart>> Starts;
};

/**
 * The map screen: the map and a legend beside it. Opened and closed with the map key. Nothing here ticks; the map
 * repaints with the frame.
 *
 * Without a designer layout the widget builds a default one in code. A Blueprint subclass can supply its own
 * layout instead and bind any of the BindWidgetOptional widgets by name.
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
