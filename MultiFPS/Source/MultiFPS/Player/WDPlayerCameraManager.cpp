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

	const FRotator Rotation = Controller->GetControlRotation();
	const FVector Pivot = Watched->GetActorLocation() + FVector(0.f, 0.f, Watched->BaseEyeHeight)
		+ FRotationMatrix(Rotation).GetUnitAxis(EAxis::Y) * SpectateShoulderOffset;

	// Pulled in short of whatever is between the teammate and the view
	FVector Location = Pivot - Rotation.Vector() * SpectateArmLength;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(WDSpectateCamera), false, Watched);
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
