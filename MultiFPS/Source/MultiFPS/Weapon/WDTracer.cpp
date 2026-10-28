// Copyright Epic Games, Inc. All Rights Reserved.

#include "Weapon/WDTracer.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"

namespace WDTracer
{
	/** Stretched and thickened so it reads at a distance. */
	const FVector MeshScale(6.f, 4.f, 4.f);
}

AWDTracer::AWDTracer()
{
	PrimaryActorTick.bCanEverTick = false;
	bReplicates = false;
	SetCanBeDamaged(false);
	// Gone even if its bullet never reports back
	InitialLifeSpan = 3.f;

	Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
	Mesh->SetRelativeScale3D(WDTracer::MeshScale);
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Mesh->SetGenerateOverlapEvents(false);
	Mesh->CastShadow = false;
	Mesh->SetHiddenInGame(true);
	RootComponent = Mesh;
}

void AWDTracer::SetMesh(UStaticMesh* InMesh)
{
	Mesh->SetStaticMesh(InMesh);
	HalfLength = InMesh ? InMesh->GetBounds().BoxExtent.X * WDTracer::MeshScale.X : 0.f;
}

void AWDTracer::PlaceHead(const FVector& Head, const FVector& Direction, float Flown)
{
	// Its tail would still be in the barrel
	Mesh->SetHiddenInGame(Flown < 2.f * HalfLength);
	SetActorLocationAndRotation(Head - Direction * HalfLength, Direction.Rotation());
}
