// Copyright Epic Games, Inc. All Rights Reserved.

#include "Weapon/WDFlashBurst.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UObject/ConstructorHelpers.h"

namespace WDFlashBurst
{
	// 0에서 최대까지 오르는 시간
	constexpr float RiseTime = 0.015f;
	// 엔진 Plane은 한 변 100cm
	constexpr float PlaneSize = 100.f;
	const FName FadeParameter(TEXT("Fade"));
	const FName TintParameter(TEXT("Tint"));
	const FName IntensityParameter(TEXT("Intensity"));
}

AWDFlashBurst::AWDFlashBurst()
{
	PrimaryActorTick.bCanEverTick = true;
	bReplicates = false;

	Light = CreateDefaultSubobject<UPointLightComponent>(TEXT("Light"));
	SetRootComponent(Light);
	Light->SetIntensityUnits(ELightUnits::Candelas);
	Light->SetIntensity(0.f);
	Light->SetAttenuationRadius(LightRadius);
	Light->SetLightColor(FLinearColor(1.f, 0.97f, 0.92f));
	Light->SetSourceRadius(10.f);

	Flare = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Flare"));
	Flare->SetupAttachment(Light);
	Flare->SetUsingAbsoluteRotation(true);
	Flare->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Flare->SetCastShadow(false);
	Flare->SetVisibility(false);
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Plane(TEXT("/Engine/BasicShapes/Plane.Plane"));
	if (Plane.Succeeded())
	{
		Flare->SetStaticMesh(Plane.Object);
	}
}

void AWDFlashBurst::Init(UMaterialInterface* FlareMaterial)
{
	Light->SetAttenuationRadius(LightRadius);
	if (FlareMaterial)
	{
		FlareInstance = Flare->CreateDynamicMaterialInstance(0, FlareMaterial);
		FlareInstance->SetVectorParameterValue(WDFlashBurst::TintParameter, FlareTint);
		FlareInstance->SetScalarParameterValue(WDFlashBurst::IntensityParameter, FlareIntensity);
		Flare->SetVisibility(true);
	}
	Tick(0.f);
}

float AWDFlashBurst::GetEnvelope() const
{
	return FMath::Min(Age / WDFlashBurst::RiseTime, 1.f) * FMath::Exp(-FMath::Max(Age - WDFlashBurst::RiseTime, 0.f) / DecayTime);
}

void AWDFlashBurst::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	Age += DeltaSeconds;
	if (Age >= Lifetime)
	{
		Destroy();
		return;
	}
	const float Envelope = GetEnvelope();
	Light->SetIntensity(PeakIntensity * GetLightEnvelope());

	if (!FlareInstance)
	{
		return;
	}
	// 이 머신의 카메라를 본다(복제 안 하는 액터라 머신마다 자기 시점)
	const APlayerController* Viewer = GetWorld()->GetFirstPlayerController();
	if (const APlayerCameraManager* Camera = Viewer ? Viewer->PlayerCameraManager.Get() : nullptr)
	{
		const FVector ToCamera = (Camera->GetCameraLocation() - GetActorLocation()).GetSafeNormal();
		Flare->SetWorldLocationAndRotation(GetActorLocation() + ToCamera * FlareForward, FRotationMatrix::MakeFromZX(ToCamera, FVector::UpVector).Rotator());
	}
	const float Grow = 0.6f + 0.4f * FMath::Min(Age / 0.05f, 1.f);
	Flare->SetWorldScale3D(FVector(FlareSize / WDFlashBurst::PlaneSize * Grow));
	FlareInstance->SetScalarParameterValue(WDFlashBurst::FadeParameter, Envelope);
}
