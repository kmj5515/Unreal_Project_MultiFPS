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

TArray<AWDBombSite*> AWDBombSite::GetAll(const UWorld* World)
{
	TArray<AWDBombSite*> Sites;
	for (TActorIterator<AWDBombSite> It(World); World && It; ++It)
	{
		Sites.Add(*It);
	}
	Sites.Sort([](const AWDBombSite& A, const AWDBombSite& B) { return A.GetName() < B.GetName(); });
	return Sites;
}

bool AWDBombSite::HasAny(const UWorld* World)
{
	return World && TActorIterator<AWDBombSite>(World);
}
