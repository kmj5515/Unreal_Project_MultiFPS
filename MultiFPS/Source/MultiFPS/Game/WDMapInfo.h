// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "WDMapInfo.generated.h"

class UTexture2D;

/** A named part of the level, such as a bomb site or a lane, for the map, under the minimap and in callouts. */
USTRUCT(BlueprintType)
struct MULTIFPS_API FWDMapCallout
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Map")
	FText Name;

	/** Middle of the area on the ground plane. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Map", meta = (Units = "cm"))
	FVector2D Center = FVector2D::ZeroVector;

	/** Half the area's size along X and along Y. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Map", meta = (Units = "cm"))
	FVector2D Extent = FVector2D(500.0);

	bool Contains(const FVector& Location) const;

	/** The smallest of Callouts that Location is in; null outside them all. */
	static const FWDMapCallout* Find(TConstArrayView<FWDMapCallout> Callouts, const FVector& Location);
};

/**
 * Tells the map screen what the level looks like from above: a top-down image of a square MapExtent across,
 * centred on this actor, with +X up and +Y right, and the names of its areas (Callouts). One per level, always
 * loaded; levels without one get a plain map sized to their spawns and zones.
 *
 * Tools/Map draws a grey-box level's image from its boxes: export_level.py, draw_map.py, then place_map_info.py.
 */
UCLASS(NotBlueprintable)
class MULTIFPS_API AWDMapInfo : public AActor
{
	GENERATED_BODY()

public:
	AWDMapInfo();

	/** The level's map info, or null when it has none. */
	static const AWDMapInfo* Find(const UWorld* World);

	/** The top-down image; +X at the top, +Y at the right. */
	UPROPERTY(EditInstanceOnly, Category = "Map")
	TSoftObjectPtr<UTexture2D> MapTexture;

	/** Width and height of the area the image shows. */
	UPROPERTY(EditInstanceOnly, Category = "Map", meta = (ClampMin = "100", Units = "cm"))
	float MapExtent = 806400.f;

	/** The level's named areas. Where they overlap, the smaller one names the spot. */
	UPROPERTY(EditInstanceOnly, Category = "Map")
	TArray<FWDMapCallout> Callouts;
};
