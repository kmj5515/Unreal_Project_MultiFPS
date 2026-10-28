// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Game/WDMapInfo.h"
#include "Styling/SlateBrush.h"
#include "WDMapImage.generated.h"

class UTexture2D;

/**
 * The level seen from above, as the map screen and the minimap draw it: the image from the level's AWDMapInfo and
 * the square of world it covers, or without one a plain field around the spawns and zones. +X is up, +Y right.
 */
USTRUCT()
struct MULTIFPS_API FWDMapImage
{
	GENERATED_BODY()

	/** Reads the level's map info, or sizes the plain field to its spawns and zones. */
	void Init(const UWorld* World);

	/** Where Location falls on the image: 0 to 1 from the left and from the top. */
	FVector2D ToImage(const FVector& Location) const;

	/** Null when the level has no image. */
	UPROPERTY(Transient)
	TObjectPtr<UTexture2D> Texture;

	/** Draws Texture. */
	FSlateBrush Brush;

	/** World area the image shows: centre and side length. */
	FVector2D Center = FVector2D::ZeroVector;
	double Extent = 100000.0;

	/** The level's named areas (AWDMapInfo::Callouts). */
	TArray<FWDMapCallout> Callouts;
};
