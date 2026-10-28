// Copyright Epic Games, Inc. All Rights Reserved.

#include "Game/WDBombSite.h"
#include "Components/BoxComponent.h"
#include "EngineUtils.h"

AWDBombSite::AWDBombSite()
{
	PrimaryActorTick.bCanEverTick = false;

	Area = CreateDefaultSubobject<UBoxComponent>(TEXT("Area"));
	Area->SetBoxExtent(FVector(500.f, 500.f, 200.f));
	Area->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Area->ShapeColor = FColor(255, 140, 0);
	Area->SetHiddenInGame(true);
	RootComponent = Area;
}

bool AWDBombSite::Contains(const FVector& Location) const
{
	const FVector Local = Area->GetComponentTransform().InverseTransformPosition(Location);
	const FVector Extent = Area->GetUnscaledBoxExtent();
	return FBox(-Extent, Extent).IsInsideOrOn(Local);
}

AWDBombSite* AWDBombSite::FindAt(const UWorld* World, const FVector& Location)
{
	if (!World)
	{
		return nullptr;
	}
	for (TActorIterator<AWDBombSite> It(World); It; ++It)
	{
		if (It->Contains(Location))
		{
			return *It;
		}
	}
	return nullptr;
}

bool AWDBombSite::HasAny(const UWorld* World)
{
	return World && TActorIterator<AWDBombSite>(World);
}
