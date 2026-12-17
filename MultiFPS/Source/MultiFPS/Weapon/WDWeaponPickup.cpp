// Copyright Epic Games, Inc. All Rights Reserved.

#include "Weapon/WDWeaponPickup.h"
#include "Character/WDCharacter.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/SphereComponent.h"
#include "Engine/CollisionProfile.h"
#include "Engine/World.h"
#include "GameFramework/GameStateBase.h"
#include "Kismet/GameplayStatics.h"
#include "Net/UnrealNetwork.h"
#include "Sound/SoundBase.h"
#include "UObject/ConstructorHelpers.h"
#include "Weapon/WDEquipmentComponent.h"

namespace WDPickup
{
	/** 버린 사람이 그 위를 걸어도 다시 줍지 못하는 시간(초). */
	constexpr double DropperGrace = 1.5;
	/** 메시가 바닥에 파묻히지 않도록 띄운다. */
	constexpr float GroundLift = 4.f;
	/** 버린 지 이보다 오래된 픽업이 보이게 되면(늦게 들어옴 · 관련성) 떨어지는 소리를 내지 않는다(초). */
	constexpr double FreshDropAge = 1.0;

	double GetServerTime(const UWorld* World)
	{
		const AGameStateBase* GameState = World ? World->GetGameState() : nullptr;
		return GameState ? GameState->GetServerWorldTimeSeconds() : (World ? World->GetTimeSeconds() : 0.0);
	}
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

	static ConstructorHelpers::FObjectFinder<USoundBase> Dropped(TEXT("/Game/Audio/Weapons/S_Weapon_Drop.S_Weapon_Drop"));
	if (Dropped.Succeeded())
	{
		DropSound = Dropped.Object;
	}
	static ConstructorHelpers::FObjectFinder<USoundBase> PickedUp(TEXT("/Game/Audio/Weapons/S_Weapon_Pickup.S_Weapon_Pickup"));
	if (PickedUp.Succeeded())
	{
		PickupSound = PickedUp.Object;
	}
}

void AWDWeaponPickup::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME_CONDITION(AWDWeaponPickup, WeaponClass, COND_InitialOnly);
	DOREPLIFETIME_CONDITION(AWDWeaponPickup, DropServerTime, COND_InitialOnly);
}

void AWDWeaponPickup::BeginPlay()
{
	Super::BeginPlay();
	ApplyMesh();
	if (DropSound && GetNetMode() != NM_DedicatedServer && DropServerTime > 0.0
		&& WDPickup::GetServerTime(GetWorld()) - DropServerTime < WDPickup::FreshDropAge)
	{
		UGameplayStatics::PlaySoundAtLocation(this, DropSound, Mesh->GetComponentLocation());
	}
}

void AWDWeaponPickup::MulticastPickedUp_Implementation()
{
	if (PickupSound && GetNetMode() != NM_DedicatedServer)
	{
		UGameplayStatics::PlaySoundAtLocation(this, PickupSound, GetActorLocation());
	}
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
	// BeginPlay 전에 채워, 겹침 판정이 무기와 버린 사람을 이미 알게 한다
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
	DropServerTime = WDPickup::GetServerTime(GetWorld());
}

void AWDWeaponPickup::GiveTo(AWDCharacter& Character)
{
	if (AWDWeapon* Weapon = Character.GetEquipment()->GiveWeapon(WeaponClass))
	{
		Weapon->SetAmmo(Ammo);
		Weapon->SetReserveAmmo(ReserveAmmo);
	}
	WeaponClass = nullptr;
	MulticastPickedUp();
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
	// 빈 슬롯에만 줍는다. 지나가다가 지닌 무기를 잃지 않게 한다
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
	// 든 모습 그대로, 옆으로 눕힌다
	const FQuat Held = TemplateMesh->GetRelativeRotation().Quaternion();
	Mesh->SetRelativeRotation(FQuat(FVector::ForwardVector, FMath::DegreesToRadians(90.f)) * Held);
	Mesh->SetRelativeScale3D(TemplateMesh->GetRelativeScale3D());
}
