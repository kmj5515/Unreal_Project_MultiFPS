// Copyright Epic Games, Inc. All Rights Reserved.

#include "Weapon/WDDeviceWeapon.h"
#include "AbilitySystemComponent.h"
#include "Camera/CameraComponent.h"
#include "Components/AudioComponent.h"
#include "Character/WDCharacter.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "TimerManager.h"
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

	// 앞쪽 낮게 들고, 다른 무기 메시처럼 +Y를 향한다
	FirstPersonMesh->SetRelativeLocationAndRotation(FVector(32.f, 12.f, -14.f), FRotator(0.f, -90.f, 0.f));
	ThirdPersonMesh->SetRelativeRotation(FRotator(0.f, -90.f, 0.f));

	// 능력 모델이 생기기 전까지 작은 구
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

	// 손을 펴는 포즈는 쥔 것이 없는 모양이라 임시 장치를 숨긴다
	if (FirstPersonHands.bOpenHands)
	{
		FirstPersonDeviceMesh->SetHiddenInGame(true);
	}

	AWDCharacter* Character = Cast<AWDCharacter>(GetOwner());
	UAbilitySystemComponent* AbilitySystem = Character ? Character->GetAbilitySystemComponent() : nullptr;
	if (bUseAtOnce && HasAuthority() && AbilitySystem)
	{
		AtOnceAbility = AbilitySystem->GiveAbility(FGameplayAbilitySpec(UWDGameplayAbility_UseDeviceAtOnce::StaticClass(), 1, INDEX_NONE, this));
	}
}

namespace WDDeviceWeapon
{
	/** 조준 대상을 다시 고르는 주기(초). 시선을 돌리면 바로 따라오는 것처럼 보일 만큼. */
	constexpr float AimTargetCheckInterval = 0.1f;
}

void AWDDeviceWeapon::SetEquipped(bool bEquipped)
{
	Super::SetEquipped(bEquipped);

	FTimerManager& Timers = GetWorldTimerManager();
	if (bEquipped && UsesAimTarget() && IsHeldByLocalPlayer())
	{
		Timers.SetTimer(AimTargetTimer, this, &ThisClass::UpdateAimTarget, WDDeviceWeapon::AimTargetCheckInterval, true, 0.f);
	}
	else
	{
		Timers.ClearTimer(AimTargetTimer);
		SetShownAimTarget(nullptr);
	}
}

void AWDDeviceWeapon::UpdateAimTarget()
{
	const AWDCharacter* User = Cast<AWDCharacter>(GetOwner());
	SetShownAimTarget(User && !User->IsDead() ? FindAimTarget(*User) : nullptr);
}

void AWDDeviceWeapon::SetShownAimTarget(AWDCharacter* Target)
{
	AWDCharacter* Old = ShownAimTarget.Get();
	if (Old == Target)
	{
		// 같은 대상이어도 세부 정보(체력)는 바뀔 수 있다
		if (Target)
		{
			OnAimTargetChanged.Broadcast(this);
		}
		return;
	}
	if (Old)
	{
		Old->SetAbilityTargeted(false);
	}
	ShownAimTarget = Target;
	if (Target)
	{
		Target->SetAbilityTargeted(true);
	}
	OnAimTargetChanged.Broadcast(this);
}

void AWDDeviceWeapon::SetCastSoundPlaying(bool bPlaying)
{
	if (IsHeldByLocalPlayer())
	{
		PlayCastSound(bPlaying);
	}
	if (HasAuthority())
	{
		MulticastCastSound(bPlaying);
	}
}

void AWDDeviceWeapon::MulticastCastSound_Implementation(bool bPlaying)
{
	if (!IsHeldByLocalPlayer())
	{
		PlayCastSound(bPlaying);
	}
}

void AWDDeviceWeapon::PlayCastSound(bool bPlaying)
{
	if (UAudioComponent* Audio = CastAudio.Get())
	{
		Audio->FadeOut(0.1f, 0.f);
		CastAudio.Reset();
	}
	// 즉시 사용형은 손에 들지 않으므로 사용자 몸에 붙인다
	const AActor* User = GetOwner();
	if (bPlaying && CastSound && User && GetNetMode() != NM_DedicatedServer)
	{
		CastAudio = UGameplayStatics::SpawnSoundAttached(CastSound, User->GetRootComponent());
	}
}

void AWDDeviceWeapon::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	GetWorldTimerManager().ClearTimer(AimTargetTimer);
	SetShownAimTarget(nullptr);

	// 어빌리티 시스템은 캐릭터보다 오래 살아남으며 PlayerState에 있다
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
	// 카메라가 아니라 기본 조준 회전을 쓴다. 서버에서는 원격 플레이어의 카메라가 시점대로 돌아가 있지 않다
	FRotator AimRotation = User.GetBaseAimRotation();
	AimRotation.Pitch = FRotator::NormalizeAxis(AimRotation.Pitch);
	const FVector Eye = User.GetFirstPersonCamera()->GetComponentLocation();
	const FVector End = Eye + AimRotation.Vector() * Range;

	FHitResult Hit;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(WDDeviceAim), false, &User);
	// 설치물이 표면 안에서 시작하지 않도록 표면에서 띄운다
	return GetWorld()->LineTraceSingleByChannel(Hit, Eye, End, ECC_Visibility, Params) ? Hit.Location + Hit.ImpactNormal * 30.f : End;
}
