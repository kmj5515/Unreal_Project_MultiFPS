// Copyright Epic Games, Inc. All Rights Reserved.

#include "Weapon/WDProjectile.h"
#include "AbilitySystemComponent.h"
#include "Components/AudioComponent.h"
#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/ProjectileMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Particles/ParticleSystem.h"
#include "Particles/ParticleSystemComponent.h"
#include "Sound/SoundBase.h"
#include "TimerManager.h"
#include "Weapon/WDWeapon.h"

namespace WDProjectile
{
	// Long enough for the detonation multicast to arrive before the actor goes away
	constexpr float LingerAfterDetonation = 1.f;
}

AWDProjectile::AWDProjectile()
{
	PrimaryActorTick.bCanEverTick = false;
	bReplicates = true;
	SetReplicatingMovement(true);
	SetCanBeDamaged(false);

	Collision = CreateDefaultSubobject<USphereComponent>(TEXT("Collision"));
	Collision->InitSphereRadius(5.f);
	Collision->SetCollisionObjectType(ECC_WorldDynamic);
	Collision->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	Collision->SetCollisionResponseToAllChannels(ECR_Ignore);
	Collision->SetCollisionResponseToChannel(ECC_WorldStatic, ECR_Block);
	Collision->SetCollisionResponseToChannel(ECC_WorldDynamic, ECR_Block);
	Collision->SetCollisionResponseToChannel(ECC_PhysicsBody, ECR_Block);
	Collision->SetCollisionResponseToChannel(ECC_Vehicle, ECR_Block);
	Collision->SetCollisionResponseToChannel(ECC_Destructible, ECR_Block);
	RootComponent = Collision;

	Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
	Mesh->SetupAttachment(Collision);
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	Trail = CreateDefaultSubobject<UParticleSystemComponent>(TEXT("Trail"));
	Trail->SetupAttachment(Collision);

	ProjectileMovement = CreateDefaultSubobject<UProjectileMovementComponent>(TEXT("ProjectileMovement"));
	ProjectileMovement->UpdatedComponent = Collision;
	ProjectileMovement->InitialSpeed = 0.f;
	ProjectileMovement->bInitialVelocityInLocalSpace = false;
	ProjectileMovement->bShouldBounce = true;
	ProjectileMovement->Bounciness = 0.3f;
	ProjectileMovement->Friction = 0.4f;
	// Tumbles nose first along its flight
	ProjectileMovement->bRotationFollowsVelocity = true;
}

void AWDProjectile::PostInitializeComponents()
{
	Super::PostInitializeComponents();

	Collision->SetCollisionResponseToChannel(ECC_Pawn, bHitCharacters ? ECR_Block : ECR_Ignore);
}

void AWDProjectile::InitLaunch(UAbilitySystemComponent* InSourceAbilitySystem, const AWDWeapon* InSourceWeapon, const FVector& Velocity)
{
	SourceAbilitySystem = InSourceAbilitySystem;
	SourceTeam = FGenericTeamId::GetTeamIdentifier(GetInstigator());
	SourceWeaponClass = InSourceWeapon ? InSourceWeapon->GetClass() : nullptr;
	ProjectileMovement->Velocity = Velocity;
}

void AWDProjectile::BeginPlay()
{
	Super::BeginPlay();

	if (HasAuthority())
	{
		GetWorldTimerManager().SetTimer(FuseTimer, this, &ThisClass::TriggerDetonation, FMath::Max(FuseTime, KINDA_SMALL_NUMBER));
	}

	// Clients simulate the flight between updates too, so every machine hears its own bounces
	ProjectileMovement->OnProjectileBounce.AddDynamic(this, &ThisClass::OnBounce);
	ProjectileMovement->OnProjectileStop.AddDynamic(this, &ThisClass::OnStop);

	if (FlightSound && GetNetMode() != NM_DedicatedServer)
	{
		FlightAudio = UGameplayStatics::SpawnSoundAttached(FlightSound, Collision);
	}
}

void AWDProjectile::PostNetReceiveVelocity(const FVector& NewVelocity)
{
	// Clients keep simulating the flight between movement updates
	ProjectileMovement->Velocity = NewVelocity;
}

void AWDProjectile::TriggerDetonation()
{
	if (bDetonated)
	{
		return;
	}
	bDetonated = true;
	GetWorldTimerManager().ClearTimer(FuseTimer);
	Detonate();
}

void AWDProjectile::MulticastDetonated_Implementation(FVector_NetQuantize Origin)
{
	PlayDetonationEffects(Origin);
}

void AWDProjectile::PlayDetonationEffects(const FVector& Origin)
{
	Trail->Deactivate();
	ProjectileMovement->StopMovementImmediately();
	Mesh->SetVisibility(false);
	if (FlightAudio)
	{
		FlightAudio->Stop();
	}

	if (GetNetMode() != NM_DedicatedServer)
	{
		UGameplayStatics::SpawnEmitterAtLocation(this, DetonationEffect, Origin);
		UGameplayStatics::PlaySoundAtLocation(this, DetonationSound, Origin);
	}
}

void AWDProjectile::Retire()
{
	ProjectileMovement->StopMovementImmediately();
	SetActorHiddenInGame(true);
	SetActorEnableCollision(false);
	SetLifeSpan(WDProjectile::LingerAfterDetonation);
}

void AWDProjectile::OnBounce(const FHitResult& ImpactResult, const FVector& ImpactVelocity)
{
	if (bDetonateOnImpact)
	{
		if (HasAuthority())
		{
			TriggerDetonation();
		}
		return;
	}

	if (BounceSound && GetNetMode() != NM_DedicatedServer && ImpactVelocity.Size() >= MinBounceSoundSpeed)
	{
		UGameplayStatics::PlaySoundAtLocation(this, BounceSound, ImpactResult.ImpactPoint);
	}
}

void AWDProjectile::OnStop(const FHitResult& ImpactResult)
{
	// Without bounces, the first hit stops the flight; a grenade also stops once it comes to rest
	if (bDetonateOnImpact && HasAuthority())
	{
		TriggerDetonation();
	}
}
