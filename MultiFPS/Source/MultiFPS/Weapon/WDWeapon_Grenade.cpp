// Copyright Epic Games, Inc. All Rights Reserved.

#include "Weapon/WDWeapon_Grenade.h"
#include "Components/StaticMeshComponent.h"
#include "Weapon/WDExplosiveProjectile.h"

AWDWeapon_Grenade::AWDWeapon_Grenade()
{
	Slot = EWDWeaponSlot::Throwable;
	StartingReserveAmmo = 0;
	bCanAim = false;
	SpreadAngle = 0.f;
	ProjectileClass = AWDExplosiveProjectile::StaticClass();
	LaunchSpeed = 1500.f;
	LaunchLoftAngle = 8.f;
	LaunchRecoveryTime = 0.4f;

	// The grenade in hand; the Blueprint sets its mesh
	FirstPersonGrenadeMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("FirstPersonGrenadeMesh"));
	FirstPersonGrenadeMesh->SetupAttachment(FirstPersonMesh);
	FirstPersonGrenadeMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	FirstPersonGrenadeMesh->SetOnlyOwnerSee(true);
	FirstPersonGrenadeMesh->CastShadow = false;

	ThirdPersonGrenadeMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("ThirdPersonGrenadeMesh"));
	ThirdPersonGrenadeMesh->SetupAttachment(ThirdPersonMesh);
	ThirdPersonGrenadeMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	ThirdPersonGrenadeMesh->SetOwnerNoSee(true);
}
