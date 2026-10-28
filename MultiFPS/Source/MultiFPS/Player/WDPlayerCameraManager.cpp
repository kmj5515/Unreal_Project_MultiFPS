// Copyright Epic Games, Inc. All Rights Reserved.

#include "Player/WDPlayerCameraManager.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "Player/WDPlayerController.h"
#include "Settings/WDGameUserSettings.h"

void AWDPlayerCameraManager::UpdateViewTarget(FTViewTarget& OutVT, float DeltaTime)
{
	const AWDPlayerController* Controller = Cast<AWDPlayerController>(GetOwningPlayerController());
	if (const APawn* Watched = Controller ? Controller->GetSpectatedPawn() : nullptr)
	{
		UpdateSpectateView(Watched, OutVT);
	}
	else
	{
		Super::UpdateViewTarget(OutVT, DeltaTime);
	}

	if (const UWDGameUserSettings* Settings = UWDGameUserSettings::Get())
	{
		OutVT.POV.FOV = Settings->ScaleFieldOfView(OutVT.POV.FOV);
	}
}

void AWDPlayerCameraManager::UpdateSpectateView(const APawn* Watched, FTViewTarget& OutVT) const
{
	const AWDPlayerController* Controller = CastChecked<AWDPlayerController>(GetOwningPlayerController());

	// A passenger sits in a vehicle, so the view orbits the vehicle as it does for a driver
	const AActor* Body = Watched->GetAttachParentActor() ? Watched->GetAttachParentActor() : Watched;
	const FRotator Rotation = Controller->GetControlRotation();
	FVector Pivot;
	float ArmLength;
	if (Body == Watched && Watched->IsA<ACharacter>())
	{
		Pivot = Watched->GetActorLocation() + FVector(0.f, 0.f, Watched->BaseEyeHeight)
			+ FRotationMatrix(Rotation).GetUnitAxis(EAxis::Y) * SpectateShoulderOffset;
		ArmLength = SpectateArmLength;
	}
	else
	{
		FVector Origin;
		FVector Extent;
		Body->GetActorBounds(true, Origin, Extent);
		Pivot = Origin + FVector(0.f, 0.f, Extent.Z * 0.5f);
		ArmLength = Extent.Size() * SpectateVehicleArmScale;
	}

	// Pulled in short of whatever is between the teammate and the view
	FVector Location = Pivot - Rotation.Vector() * ArmLength;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(WDSpectateCamera), false, Body);
	Params.AddIgnoredActor(Watched);
	Params.AddIgnoredActor(Controller->GetPawn());
	FHitResult Hit;
	if (GetWorld()->SweepSingleByChannel(Hit, Pivot, Location, FQuat::Identity, ECC_Camera, FCollisionShape::MakeSphere(SpectateProbeRadius), Params))
	{
		Location = Hit.Location;
	}

	OutVT.POV.Location = Location;
	OutVT.POV.Rotation = Rotation;
	OutVT.POV.FOV = DefaultFOV;
}
