// Copyright Epic Games, Inc. All Rights Reserved.

#include "Weapon/WDShellCasing.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"

namespace WDShellCasing
{
	/** Turns a mesh lying along Z to lie along X. */
	const FRotator MeshRotation(90.f, 0.f, 0.f);

	constexpr float MassKg = 0.02f;
}

AWDShellCasing::AWDShellCasing()
{
	bReplicates = false;
	SetCanBeDamaged(false);
	InitialLifeSpan = 4.f;

	Collision = CreateDefaultSubobject<UBoxComponent>(TEXT("Collision"));
	Collision->InitBoxExtent(FVector(2.f, 0.5f, 0.5f));
	Collision->SetCollisionEnabled(ECollisionEnabled::PhysicsOnly);
	Collision->SetCollisionObjectType(ECC_PhysicsBody);
	Collision->SetCollisionResponseToAllChannels(ECR_Ignore);
	Collision->SetCollisionResponseToChannel(ECC_WorldStatic, ECR_Block);
	Collision->SetCollisionResponseToChannel(ECC_WorldDynamic, ECR_Block);
	Collision->SetGenerateOverlapEvents(false);
	Collision->CanCharacterStepUpOn = ECB_No;
	RootComponent = Collision;

	Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
	Mesh->SetupAttachment(Collision);
	Mesh->SetRelativeRotation(WDShellCasing::MeshRotation);
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Mesh->SetGenerateOverlapEvents(false);
	Mesh->CastShadow = false;
}

void AWDShellCasing::Eject(UStaticMesh* InMesh, const FVector& Velocity, const FVector& AngularVelocity)
{
	Mesh->SetStaticMesh(InMesh);
	if (InMesh)
	{
		// Centre the mesh on the box and fit the box around it
		const FBoxSphereBounds Bounds = InMesh->GetBounds();
		Mesh->SetRelativeLocation(-WDShellCasing::MeshRotation.RotateVector(Bounds.Origin));
		Collision->SetBoxExtent(FVector(Bounds.BoxExtent.Z, Bounds.BoxExtent.X, Bounds.BoxExtent.Y));
	}

	Collision->SetMassOverrideInKg(NAME_None, WDShellCasing::MassKg);
	Collision->SetSimulatePhysics(true);
	Collision->SetPhysicsLinearVelocity(Velocity);
	Collision->SetPhysicsAngularVelocityInDegrees(AngularVelocity);
}
