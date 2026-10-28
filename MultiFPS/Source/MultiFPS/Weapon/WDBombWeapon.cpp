// Copyright Epic Games, Inc. All Rights Reserved.

#include "Weapon/WDBombWeapon.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "UObject/ConstructorHelpers.h"

#define LOCTEXT_NAMESPACE "WDBombWeapon"

AWDBombWeapon::AWDBombWeapon()
{
	DisplayName = LOCTEXT("Bomb", "Bomb");
	Slot = EWDWeaponSlot::Bomb;
	FireAbility = nullptr;
	FireMode = EWDFireMode::SemiAutomatic;
	bUsesAmmo = false;
	bCanAim = false;
	SpreadAngle = 0.f;
	MovingSpreadAngle = 0.f;
	AirSpreadAngle = 0.f;
	MuzzleVelocity = 0.f;
	NoiseRange = 0.f;

	// Held low in front, facing +Y like the other weapon meshes
	FirstPersonMesh->SetRelativeLocationAndRotation(FVector(32.f, 12.f, -14.f), FRotator(0.f, -90.f, 0.f));
	ThirdPersonMesh->SetRelativeRotation(FRotator(0.f, -90.f, 0.f));

	// The same stand-in shape as AWDBomb until the bomb has a model of its own, in front of the grip
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cylinder(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	const FVector BombOffset(0.f, 8.f, -3.f);
	const FVector BombScale(0.14f, 0.14f, 0.08f);

	FirstPersonBombMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("FirstPersonBombMesh"));
	FirstPersonBombMesh->SetupAttachment(FirstPersonMesh);
	FirstPersonBombMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	FirstPersonBombMesh->SetOnlyOwnerSee(true);
	FirstPersonBombMesh->CastShadow = false;
	FirstPersonBombMesh->SetRelativeLocation(BombOffset);
	FirstPersonBombMesh->SetRelativeScale3D(BombScale);

	ThirdPersonBombMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("ThirdPersonBombMesh"));
	ThirdPersonBombMesh->SetupAttachment(ThirdPersonMesh);
	ThirdPersonBombMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	ThirdPersonBombMesh->SetOwnerNoSee(true);
	ThirdPersonBombMesh->SetRelativeLocation(BombOffset);
	ThirdPersonBombMesh->SetRelativeScale3D(BombScale);

	if (Cylinder.Succeeded())
	{
		FirstPersonBombMesh->SetStaticMesh(Cylinder.Object);
		ThirdPersonBombMesh->SetStaticMesh(Cylinder.Object);
	}
}

#undef LOCTEXT_NAMESPACE
