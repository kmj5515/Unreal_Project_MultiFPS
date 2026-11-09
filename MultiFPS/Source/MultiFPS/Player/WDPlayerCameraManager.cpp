// Copyright Epic Games, Inc. All Rights Reserved.

#include "Player/WDPlayerCameraManager.h"
#include "Engine/World.h"
#include "Game/WDMenuStage.h"
#include "GameFramework/Character.h"
#include "Player/WDPlayerController.h"
#include "Settings/WDGameUserSettings.h"

void AWDPlayerCameraManager::UpdateViewTarget(FTViewTarget& OutVT, float DeltaTime)
{
	const AWDPlayerController* Controller = Cast<AWDPlayerController>(GetOwningPlayerController());
	// 결과 화면 무대는 자기 카메라 그대로(시야 설정도 안 탐). 블렌드 중 떠나는 쪽은 관전 시점이라 거기서 넘어간다
	const bool bStage = Cast<AWDMenuStage>(OutVT.Target) != nullptr;
	const APawn* Watched = Controller && !bStage ? Controller->GetSpectatedPawn() : nullptr;
	if (Watched)
	{
		UpdateSpectateView(Watched, OutVT);
	}
	else
	{
		Super::UpdateViewTarget(OutVT, DeltaTime);
	}

	const UWDGameUserSettings* Settings = UWDGameUserSettings::Get();
	if (Settings && !bStage)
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

	// 팀원과 시점 사이에 뭔가 있으면 그 앞까지 당긴다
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
