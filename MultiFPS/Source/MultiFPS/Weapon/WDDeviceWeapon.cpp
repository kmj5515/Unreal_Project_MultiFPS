// Copyright Epic Games, Inc. All Rights Reserved.

#include "Weapon/WDDeviceWeapon.h"
#include "AbilitySystemComponent.h"
#include "Camera/CameraComponent.h"
#include "Character/WDCharacter.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "UObject/ConstructorHelpers.h"
#include "Weapon/WDWeaponAbilities.h"

AWDDeviceWeapon::AWDDeviceWeapon()
{
	Slot = EWDWeaponSlot::Ability1;
	FireAbility = UWDGameplayAbility_UseDevice::StaticClass();
	FireMode = EWDFireMode::SemiAutomatic;
	MagazineSize = 1;
	StartingReserveAmmo = 0;
	bCanAim = false;
	SpreadAngle = 0.f;
	MovingSpreadAngle = 0.f;
	AirSpreadAngle = 0.f;
	NoiseRange = 0.f;

	// Held low in front, facing +Y like the other weapon meshes
	FirstPersonMesh->SetRelativeLocationAndRotation(FVector(32.f, 12.f, -14.f), FRotator(0.f, -90.f, 0.f));
	ThirdPersonMesh->SetRelativeRotation(FRotator(0.f, -90.f, 0.f));

	// A small sphere until the abilities have models of their own
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Sphere(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	const FVector DeviceOffset(0.f, 8.f, -3.f);
	const FVector DeviceScale(0.08f);

	FirstPersonDeviceMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("FirstPersonDeviceMesh"));
	FirstPersonDeviceMesh->SetupAttachment(FirstPersonMesh);
	FirstPersonDeviceMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	FirstPersonDeviceMesh->SetOnlyOwnerSee(true);
	FirstPersonDeviceMesh->CastShadow = false;
	FirstPersonDeviceMesh->SetRelativeLocation(DeviceOffset);
	FirstPersonDeviceMesh->SetRelativeScale3D(DeviceScale);

	ThirdPersonDeviceMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("ThirdPersonDeviceMesh"));
	ThirdPersonDeviceMesh->SetupAttachment(ThirdPersonMesh);
	ThirdPersonDeviceMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	ThirdPersonDeviceMesh->SetOwnerNoSee(true);
	ThirdPersonDeviceMesh->SetRelativeLocation(DeviceOffset);
	ThirdPersonDeviceMesh->SetRelativeScale3D(DeviceScale);

	if (Sphere.Succeeded())
	{
		FirstPersonDeviceMesh->SetStaticMesh(Sphere.Object);
		ThirdPersonDeviceMesh->SetStaticMesh(Sphere.Object);
	}
}

void AWDDeviceWeapon::BeginPlay()
{
	Super::BeginPlay();

	AWDCharacter* Character = Cast<AWDCharacter>(GetOwner());
	UAbilitySystemComponent* AbilitySystem = Character ? Character->GetAbilitySystemComponent() : nullptr;
	if (bUseAtOnce && HasAuthority() && AbilitySystem)
	{
		AtOnceAbility = AbilitySystem->GiveAbility(FGameplayAbilitySpec(UWDGameplayAbility_UseDeviceAtOnce::StaticClass(), 1, INDEX_NONE, this));
	}
}

void AWDDeviceWeapon::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	// The ability system outlives the character, on its PlayerState
	const AWDCharacter* Character = Cast<AWDCharacter>(GetOwner());
	UAbilitySystemComponent* AbilitySystem = Character ? Character->GetAbilitySystemComponent() : nullptr;
	if (AtOnceAbility.IsValid() && AbilitySystem)
	{
		AbilitySystem->ClearAbility(AtOnceAbility);
	}
	AtOnceAbility = FGameplayAbilitySpecHandle();

	Super::EndPlay(EndPlayReason);
}

FVector AWDDeviceWeapon::TraceAim(const AWDCharacter& User, float Range) const
{
	// Base aim rotation, not the camera's: on the server the camera of a remote player is not turned to its view
	FRotator AimRotation = User.GetBaseAimRotation();
	AimRotation.Pitch = FRotator::NormalizeAxis(AimRotation.Pitch);
	const FVector Eye = User.GetFirstPersonCamera()->GetComponentLocation();
	const FVector End = Eye + AimRotation.Vector() * Range;

	FHitResult Hit;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(WDDeviceAim), false, &User);
	// Off the surface, so what is placed there does not start inside it
	return GetWorld()->LineTraceSingleByChannel(Hit, Eye, End, ECC_Visibility, Params) ? Hit.Location + Hit.ImpactNormal * 30.f : End;
}
