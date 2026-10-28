// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/WDMapImage.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Game/WDControlZone.h"
#include "Game/WDMapInfo.h"
#include "GameFramework/PlayerStart.h"

void FWDMapImage::Init(const UWorld* World)
{
	Texture = nullptr;
	if (!World)
	{
		return;
	}

	if (const AWDMapInfo* Info = AWDMapInfo::Find(World))
	{
		Texture = Info->MapTexture.LoadSynchronous();
		Center = FVector2D(Info->GetActorLocation());
		Extent = Info->MapExtent;
	}
	else
	{
		// Without an image, a field around everything there is to mark
		FBox Bounds(ForceInit);
		for (TActorIterator<APlayerStart> It(World); It; ++It)
		{
			Bounds += It->GetActorLocation();
		}
		for (TActorIterator<AWDControlZone> It(World); It; ++It)
		{
			Bounds += It->GetActorLocation();
		}
		if (Bounds.IsValid)
		{
			Center = FVector2D(Bounds.GetCenter());
			Extent = FMath::Max(Bounds.GetSize().X, Bounds.GetSize().Y) * 1.3 + 20000.0;
		}
	}

	if (Texture)
	{
		Brush.SetResourceObject(Texture);
		Brush.ImageSize = FVector2D(Texture->GetSizeX(), Texture->GetSizeY());
		Brush.DrawAs = ESlateBrushDrawType::Image;
	}
}

FVector2D FWDMapImage::ToImage(const FVector& Location) const
{
	// +X up, +Y right
	return FVector2D((Location.Y - Center.Y) / Extent + 0.5, 0.5 - (Location.X - Center.X) / Extent);
}
