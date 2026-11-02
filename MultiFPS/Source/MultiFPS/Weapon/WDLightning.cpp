// Copyright Epic Games, Inc. All Rights Reserved.

#include "Weapon/WDLightning.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "UObject/ConstructorHelpers.h"

namespace WDLightning
{
	const FName IntensityParameter(TEXT("Intensity"));
	const FName ColorParameter(TEXT("Color"));
	// 엔진 원기둥은 지름 · 높이 100cm, 가운데가 원점이다
	constexpr float CylinderSize = 100.f;
	// 깜빡일 때 밝기가 이 비율 아래로는 안 떨어진다
	constexpr float MinFlicker = 0.55f;
}

AWDLightningBolt::AWDLightningBolt()
{
	PrimaryActorTick.bCanEverTick = true;
	bReplicates = false;
	SetCanBeDamaged(false);

	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));

	Bolts = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("Bolts"));
	Bolts->SetupAttachment(RootComponent);
	Bolts->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Bolts->CastShadow = false;
	Bolts->SetGenerateOverlapEvents(false);

	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cylinder(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	if (Cylinder.Succeeded())
	{
		Bolts->SetStaticMesh(Cylinder.Object);
	}
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Glow(TEXT("/Game/Blueprints/Abilities/M_Lightning.M_Lightning"));
	if (Glow.Succeeded())
	{
		Bolts->SetMaterial(0, Glow.Object);
	}

	Light = CreateDefaultSubobject<UPointLightComponent>(TEXT("Light"));
	Light->SetupAttachment(RootComponent);
	Light->SetCastShadows(false);
	Light->SetIntensityUnits(ELightUnits::Candelas);
	Light->SetVisibility(false);
}

AWDLightningBolt* AWDLightningBolt::SpawnLocal(UWorld* World, TSubclassOf<AWDLightningBolt> Class, const FVector& Location, float InLifetime)
{
	if (!World || World->GetNetMode() == NM_DedicatedServer)
	{
		return nullptr;
	}
	FActorSpawnParameters SpawnParams;
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	SpawnParams.ObjectFlags |= RF_Transient;
	AWDLightningBolt* Bolt = World->SpawnActor<AWDLightningBolt>(Class ? *Class : StaticClass(), FTransform(Location), SpawnParams);
	if (Bolt && InLifetime > 0.f)
	{
		Bolt->Lifetime = InLifetime;
	}
	return Bolt;
}

void AWDLightningBolt::BeginPlay()
{
	Super::BeginPlay();

	Material = Bolts->CreateDynamicMaterialInstance(0);
	if (Material)
	{
		Material->SetVectorParameterValue(WDLightning::ColorParameter, Color);
		Material->SetScalarParameterValue(WDLightning::IntensityParameter, GlowIntensity);
	}
	Light->SetIntensity(LightIntensity);
	Light->SetLightColor(Color);
	Light->SetAttenuationRadius(LightRadius);
	Light->SetVisibility(LightIntensity > 0.f);
}

void AWDLightningBolt::AddPath(TConstArrayView<FVector> Points)
{
	if (Points.Num() >= 2)
	{
		Paths.Emplace(Points);
		Rebuild();
	}
}

void AWDLightningBolt::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	Age += DeltaSeconds;
	if (Age >= Lifetime)
	{
		Destroy();
		return;
	}
	SinceFlicker += DeltaSeconds;
	if (SinceFlicker < FlickerInterval)
	{
		return;
	}
	SinceFlicker = 0.f;
	Rebuild();

	const float Fade = FMath::Square(1.f - Age / FMath::Max(Lifetime, KINDA_SMALL_NUMBER)) * FMath::FRandRange(WDLightning::MinFlicker, 1.f);
	if (Material)
	{
		Material->SetScalarParameterValue(WDLightning::IntensityParameter, GlowIntensity * Fade);
	}
	if (LightIntensity > 0.f)
	{
		Light->SetIntensity(LightIntensity * Fade);
	}
}

void AWDLightningBolt::Rebuild()
{
	if (Paths.IsEmpty())
	{
		return;
	}
	TArray<FTransform> Pieces;
	for (const TArray<FVector>& Path : Paths)
	{
		// 끝점은 그대로 두고 그 사이 점만 선에서 옆으로 흔든다
		TArray<FVector> Jagged;
		Jagged.Add(Path[0]);
		for (int32 Index = 1; Index < Path.Num(); ++Index)
		{
			const FVector From = Path[Index - 1];
			const FVector To = Path[Index];
			const FVector Along = (To - From).GetSafeNormal();
			const int32 Steps = FMath::Max(1, FMath::CeilToInt(FVector::Dist(From, To) / SegmentLength));
			for (int32 Step = 1; Step < Steps; ++Step)
			{
				const FVector Side = FVector::VectorPlaneProject(FMath::VRand(), Along).GetSafeNormal();
				Jagged.Add(FMath::Lerp(From, To, static_cast<float>(Step) / Steps) + Side * FMath::FRandRange(0.f, Jitter));
			}
			Jagged.Add(To);
		}
		for (int32 Index = 1; Index < Jagged.Num(); ++Index)
		{
			const FVector Piece = Jagged[Index] - Jagged[Index - 1];
			const float Length = Piece.Size();
			if (Length > KINDA_SMALL_NUMBER)
			{
				const float Width = Thickness / WDLightning::CylinderSize;
				Pieces.Emplace(FRotationMatrix::MakeFromZ(Piece / Length).ToQuat(), (Jagged[Index] + Jagged[Index - 1]) * 0.5f,
					FVector(Width, Width, Length / WDLightning::CylinderSize));
			}
		}
	}
	Bolts->ClearInstances();
	Bolts->AddInstances(Pieces, false, true);
}
