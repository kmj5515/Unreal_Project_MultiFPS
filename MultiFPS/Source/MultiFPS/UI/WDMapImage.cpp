// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/WDMapImage.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Game/WDMapInfo.h"
#include "GameFramework/PlayerStart.h"

void FWDMapImage::Init(const UWorld* World)
{
	Texture = nullptr;
	Callouts.Reset();
	if (!World)
	{
		return;
	}

	if (const AWDMapInfo* Info = AWDMapInfo::Find(World))
	{
		Texture = Info->MapTexture.LoadSynchronous();
		Center = FVector2D(Info->GetActorLocation());
		Extent = Info->MapExtent;
		Callouts = Info->Callouts;
	}
	else
	{
		// 이미지가 없으면 표시할 모든 것 주위의 영역
		FBox Bounds(ForceInit);
		for (TActorIterator<APlayerStart> It(World); It; ++It)
		{
			Bounds += It->GetActorLocation();
		}
		if (Bounds.IsValid)
		{
			Center = FVector2D(Bounds.GetCenter());
			Extent = FMath::Max(Bounds.GetSize().X, Bounds.GetSize().Y) * 1.3 + 4000.0;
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
	// +X 위, +Y 오른쪽
	return FVector2D((Location.Y - Center.Y) / Extent + 0.5, 0.5 - (Location.X - Center.X) / Extent);
}

FVector2D FWDMapImage::FromImage(const FVector2D& ImagePosition) const
{
	return FVector2D(Center.X + (0.5 - ImagePosition.Y) * Extent, Center.Y + (ImagePosition.X - 0.5) * Extent);
}
