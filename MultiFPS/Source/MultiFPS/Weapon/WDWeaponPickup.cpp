// Copyright Epic Games, Inc. All Rights Reserved.

#include "Weapon/WDWeaponPickup.h"
#include "Character/WDCharacter.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/SphereComponent.h"
#include "Engine/CollisionProfile.h"
#include "Engine/World.h"
#include "Net/UnrealNetwork.h"
#include "Weapon/WDEquipmentComponent.h"

namespace WDPickup
{
	/** Seconds the dropper cannot take it back by walking over it. */
	constexpr double DropperGrace = 1.5;
	/** Lifts the mesh off the ground so it does not sink in. */
	constexpr float GroundLift = 4.f;
}

AWDWeaponPickup::AWDWeaponPickup()
{
	PrimaryActorTick.bCanEverTick = false;
	bReplicates = true;

	PickupArea = CreateDefaultSubobject<USphereComponent>(TEXT("PickupArea"));
	PickupArea->InitSphereRadius(60.f);
	PickupArea->SetCollisionProfileName(UCollisionProfile::CustomCollisionProfileName);
	PickupArea->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	PickupArea->SetCollisionResponseToAllChannels(ECR_Ignore);
	PickupArea->SetCollisionResponseToChannel(ECC_Pawn, ECR_Overlap);
	PickupArea->OnComponentBeginOverlap.AddDynamic(this, &ThisClass::OnPickupOverlap);
	RootComponent = PickupArea;

	Mesh = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("Mesh"));
	Mesh->SetupAttachment(PickupArea);
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Mesh->SetRelativeLocation(FVector(0.f, 0.f, -PickupArea->GetUnscaledSphereRadius() + WDPickup::GroundLift));
}

void AWDWeaponPickup::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME_CONDITION(AWDWeaponPickup, WeaponClass, COND_InitialOnly);
}

void AWDWeaponPickup::BeginPlay()
{
	Super::BeginPlay();
	ApplyMesh();
}

bool AWDWeaponPickup::CanDrop(EWDWeaponSlot Slot)
{
	return Slot == EWDWeaponSlot::Primary || Slot == EWDWeaponSlot::Secondary;
}

AWDWeaponPickup* AWDWeaponPickup::Drop(AWDCharacter& Character, EWDWeaponSlot Slot, bool bInFront)
{
	UWDEquipmentComponent* Equipment = Character.GetEquipment();
	const AWDWeapon* Weapon = Equipment->GetWeapon(Slot);
	UWorld* World = Character.GetWorld();
	if (!Character.HasAuthority() || !CanDrop(Slot) || !Weapon || !World)
	{
		return nullptr;
	}

	const FVector Spot = Character.FindDropSpot(bInFront) + FVector(0.f, 0.f, GetDefault<AWDWeaponPickup>()->PickupArea->GetUnscaledSphereRadius());
	const FRotator Facing(0.f, Character.GetActorRotation().Yaw, 0.f);
	FActorSpawnParameters SpawnParams;
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	// Filled before it begins play, so its overlaps already know the weapon and the dropper
	AWDWeaponPickup* Pickup = World->SpawnActorDeferred<AWDWeaponPickup>(StaticClass(), FTransform(Facing, Spot), nullptr, nullptr, SpawnParams.SpawnCollisionHandlingOverride);
	if (!Pickup)
	{
		return nullptr;
	}
	Pickup->Fill(*Weapon, &Character);
	Pickup->FinishSpawning(FTransform(Facing, Spot));
	Equipment->RemoveWeapon(Slot);
	return Pickup;
}

void AWDWeaponPickup::Fill(const AWDWeapon& Weapon, const AActor* InDropper)
{
	WeaponClass = Weapon.GetClass();
	Ammo = Weapon.GetAmmo();
	ReserveAmmo = Weapon.GetReserveAmmo();
	Dropper = InDropper;
	DropTime = GetWorld()->GetTimeSeconds();
}

void AWDWeaponPickup::GiveTo(AWDCharacter& Character)
{
	if (AWDWeapon* Weapon = Character.GetEquipment()->GiveWeapon(WeaponClass))
	{
		Weapon->SetAmmo(Ammo);
		Weapon->SetReserveAmmo(ReserveAmmo);
	}
	WeaponClass = nullptr;
	Destroy();
}

void AWDWeaponPickup::OnPickupOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor, UPrimitiveComponent* OtherComp,
	int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult)
{
	AWDCharacter* Character = Cast<AWDCharacter>(OtherActor);
	if (!HasAuthority() || !Character || Character->IsDead() || !WeaponClass || IsActorBeingDestroyed())
	{
		return;
	}
	if (Character == Dropper.Get() && GetWorld()->GetTimeSeconds() - DropTime < WDPickup::DropperGrace)
	{
		return;
	}
	// Only into a free slot: nobody loses the weapon they carry by walking past
	if (!Character->GetEquipment()->GetWeapon(GetDefault<AWDWeapon>(WeaponClass)->Slot))
	{
		GiveTo(*Character);
	}
}

void AWDWeaponPickup::OnRep_WeaponClass()
{
	ApplyMesh();
}

void AWDWeaponPickup::ApplyMesh()
{
	const AWDWeapon* Template = WeaponClass ? GetDefault<AWDWeapon>(WeaponClass) : nullptr;
	const USkeletalMeshComponent* TemplateMesh = Template ? Template->GetThirdPersonMesh() : nullptr;
	if (!TemplateMesh)
	{
		return;
	}
	Mesh->SetSkeletalMeshAsset(TemplateMesh->GetSkeletalMeshAsset());
	// As held, then laid on its side
	const FQuat Held = TemplateMesh->GetRelativeRotation().Quaternion();
	Mesh->SetRelativeRotation(FQuat(FVector::ForwardVector, FMath::DegreesToRadians(90.f)) * Held);
	Mesh->SetRelativeScale3D(TemplateMesh->GetRelativeScale3D());
}
