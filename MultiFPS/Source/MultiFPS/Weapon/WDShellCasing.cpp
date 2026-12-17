// Copyright Epic Games, Inc. All Rights Reserved.

#include "Weapon/WDShellCasing.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"
#include "UObject/ConstructorHelpers.h"

namespace WDShellCasing
{
	/** Z축으로 누운 메시를 X축으로 눕힌다. */
	const FRotator MeshRotation(90.f, 0.f, 0.f);

	constexpr float MassKg = 0.02f;

	// 연사하면 겹쳐 쌓이므로 작게
	constexpr float LandVolume = 0.5f;
	constexpr float MinLandPitch = 0.85f;
	constexpr float MaxLandPitch = 1.2f;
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

	static ConstructorHelpers::FObjectFinder<USoundBase> Tink(TEXT("/Game/Audio/Weapons/S_Shell_Drop.S_Shell_Drop"));
	if (Tink.Succeeded())
	{
		LandSound = Tink.Object;
	}
}

void AWDShellCasing::Eject(UStaticMesh* InMesh, const FVector& Velocity, const FVector& AngularVelocity)
{
	Mesh->SetStaticMesh(InMesh);
	if (InMesh)
	{
		// 메시를 박스 중심에 두고 박스를 메시에 맞춘다
		const FBoxSphereBounds Bounds = InMesh->GetBounds();
		Mesh->SetRelativeLocation(-WDShellCasing::MeshRotation.RotateVector(Bounds.Origin));
		Collision->SetBoxExtent(FVector(Bounds.BoxExtent.Z, Bounds.BoxExtent.X, Bounds.BoxExtent.Y));
	}

	if (LandSound && GetNetMode() != NM_DedicatedServer)
	{
		Collision->SetNotifyRigidBodyCollision(true);
		Collision->OnComponentHit.AddDynamic(this, &ThisClass::OnLanded);
	}
	Collision->SetMassOverrideInKg(NAME_None, WDShellCasing::MassKg);
	Collision->SetSimulatePhysics(true);
	Collision->SetPhysicsLinearVelocity(Velocity);
	Collision->SetPhysicsAngularVelocityInDegrees(AngularVelocity);
}

void AWDShellCasing::OnLanded(UPrimitiveComponent* HitComponent, AActor* OtherActor, UPrimitiveComponent* OtherComp, FVector NormalImpulse, const FHitResult& Hit)
{
	// 첫 닿음만. 튕길 때마다 내면 연사 때 너무 시끄럽다
	Collision->OnComponentHit.RemoveDynamic(this, &ThisClass::OnLanded);
	Collision->SetNotifyRigidBodyCollision(false);
	UGameplayStatics::PlaySoundAtLocation(this, LandSound, GetActorLocation(), WDShellCasing::LandVolume,
		FMath::FRandRange(WDShellCasing::MinLandPitch, WDShellCasing::MaxLandPitch));
}
