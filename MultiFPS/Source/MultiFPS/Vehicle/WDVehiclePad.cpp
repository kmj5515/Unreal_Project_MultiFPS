// Copyright Epic Games, Inc. All Rights Reserved.

#include "Vehicle/WDVehiclePad.h"
#include "Components/ArrowComponent.h"
#include "Engine/World.h"
#include "Vehicle/WDVehiclePawn.h"

AWDVehiclePad::AWDVehiclePad()
{
	PrimaryActorTick.bCanEverTick = false;
#if WITH_EDITORONLY_DATA
	// Purchases look for pads anywhere on the map, so pads stay loaded. Only the editor has the setting
	SetIsSpatiallyLoaded(false);
#endif

	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));

#if WITH_EDITORONLY_DATA
	Arrow = CreateEditorOnlyDefaultSubobject<UArrowComponent>(TEXT("Arrow"));
	if (Arrow)
	{
		Arrow->SetupAttachment(RootComponent);
		Arrow->ArrowSize = 4.f;
		Arrow->bIsScreenSizeScaled = false;
	}
#endif
}

bool AWDVehiclePad::Accepts(int32 InTeam, const FGameplayTag& ItemPadType) const
{
	return Team == InTeam && PadType.MatchesTag(ItemPadType);
}

AWDVehiclePawn* AWDVehiclePad::SpawnVehicle(TSubclassOf<AWDVehiclePawn> VehicleClass) const
{
	// Spawning into something launches both, so a blocked pad takes nothing
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButDontSpawnIfColliding;
	return GetWorld()->SpawnActor<AWDVehiclePawn>(VehicleClass, GetActorTransform(), Params);
}
