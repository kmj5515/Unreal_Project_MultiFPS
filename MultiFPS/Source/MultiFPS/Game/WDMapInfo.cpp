// Copyright Epic Games, Inc. All Rights Reserved.

#include "Game/WDMapInfo.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "EngineUtils.h"

AWDMapInfo::AWDMapInfo()
{
	PrimaryActorTick.bCanEverTick = false;
	bIsEditorOnlyActor = false;
#if WITH_EDITORONLY_DATA
	// The map screen reads it wherever the player is
	SetIsSpatiallyLoaded(false);
#endif
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
}

bool FWDMapCallout::Contains(const FVector& Location) const
{
	return FMath::Abs(Location.X - Center.X) <= Extent.X && FMath::Abs(Location.Y - Center.Y) <= Extent.Y;
}

const FWDMapCallout* FWDMapCallout::Find(TConstArrayView<FWDMapCallout> Callouts, const FVector& Location)
{
	const FWDMapCallout* Smallest = nullptr;
	for (const FWDMapCallout& Callout : Callouts)
	{
		if (Callout.Contains(Location) && (!Smallest || Callout.Extent.X * Callout.Extent.Y < Smallest->Extent.X * Smallest->Extent.Y))
		{
			Smallest = &Callout;
		}
	}
	return Smallest;
}

const AWDMapInfo* AWDMapInfo::Find(const UWorld* World)
{
	if (!World)
	{
		return nullptr;
	}
	for (TActorIterator<AWDMapInfo> It(const_cast<UWorld*>(World)); It; ++It)
	{
		return *It;
	}
	return nullptr;
}
