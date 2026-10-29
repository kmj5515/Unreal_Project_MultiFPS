// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "UI/WDHUDElementWidget.h"
#include "UI/WDMapImage.h"
#include "WDHUDMapElements.generated.h"

class AWDPlayerController;

/**
 * Markers placed over the world: the team's pings (who placed it, what it marks and how far). They stay on screen when
 * out of view, at the screen edge toward them (behind the player too) with an arrow pointing the way. Drawn in paint,
 * as they follow the view every frame; hidden while there is nothing to mark.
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

	/** Shown while there are teammates or a ping to mark. */
	void UpdateVisibility();

	/** Each living teammate's name over their head, where they are in view, walls or not. */
	void PaintTeammates(const APlayerController& Controller, const FVector& ViewLocation, const FRotator& ViewRotation, const FGeometry& Geometry,
		FSlateWindowElementList& OutDrawElements, int32 LayerId) const;

	/**
	 * Where on screen a marker for Location goes: where it projects when in view, otherwise on the screen edge toward
	 * it, Inset in from the edge. Returns whether it went to the edge, with OutDirection the way to it on screen.
	 */
	static bool PlaceMarker(const APlayerController& Controller, const FVector& ViewLocation, const FRotator& ViewRotation, const FVector& Location,
		const FVector2f& Size, float Inset, FVector2f& OutCenter, FVector2f& OutDirection);
	/** An arrow just outside a marker of Radius at Center, pointing along Direction. */
	static void DrawEdgeArrow(FSlateWindowElementList& OutDrawElements, int32 LayerId, const FGeometry& Geometry, const FVector2f& Center, float Radius,
		const FVector2f& Direction, const FLinearColor& Color);
};

/**
 * A square minimap in the top left corner: the level's map image around the local player, turned so their view
 * points up, with the local team's players, the team's pings (kept at the edge) and north. Drawn in paint, as it follows the view every frame; empty while there is no living pawn.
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

	/** World distance from the middle of the minimap to its edge. */
	UPROPERTY(EditDefaultsOnly, Category = "HUD", meta = (ClampMin = "1000", Units = "cm"))
	float MinimapRange = 4000.f;

private:
	UPROPERTY(Transient)
	FWDMapImage Image;
};

/**
 * A compass strip at the bottom centre: the directions and bearings around the local player's view, their heading,
 * and the directions of the team's pings. Drawn in paint; empty while there is no living pawn.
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

	/** How much of the horizon the strip spans. */
	UPROPERTY(EditDefaultsOnly, Category = "HUD", meta = (ClampMin = "30", ClampMax = "360", Units = "deg"))
	float CompassSpan = 180.f;
};
