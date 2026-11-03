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
	NoiseRange = 0.f;
	// 블루프린트 없이 쓰는 클래스라 스킬 바 아이콘을 여기서 정한다 (SourceArt/SkillIcons)
	Icon = TSoftObjectPtr<UTexture2D>(FSoftObjectPath(TEXT("/Game/UI/SkillIcons/T_SkillIcon_Bomb.T_SkillIcon_Bomb")));

	// 앞쪽 낮게 들고, 다른 무기 메시처럼 +Y를 향한다
	FirstPersonMesh->SetRelativeLocationAndRotation(FVector(32.f, 12.f, -14.f), FRotator(0.f, -90.f, 0.f));
	ThirdPersonMesh->SetRelativeRotation(FRotator(0.f, -90.f, 0.f));

	// 폭탄 모델이 생기기 전까지 AWDBomb과 같은 임시 모양, 그립 앞에 둔다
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
