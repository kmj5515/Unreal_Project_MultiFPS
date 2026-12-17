// Copyright Epic Games, Inc. All Rights Reserved.

#include "Weapon/WDBombWeapon.h"
#include "Character/WDCharacter.h"
#include "Components/StaticMeshComponent.h"
#include "Game/WDBomb.h"
#include "Game/WDGameState.h"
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

	// 1인칭: 두 손바닥으로 장약 양옆을 받쳐 든다. 손 사이(팔 공간 X ±12.5)가 줄인 장약 폭(20cm)에 손 두께를 더한 만큼
	FirstPersonHands.bOpenHands = true;
	FirstPersonHands.RightHandLocation = FVector(-12.5f, 48.f, 147.f);
	FirstPersonHands.FingerCurl = 20.f;

	// AWDBomb과 같은 장약 모델(밑면 가운데가 원점). 1인칭은 0.85배로 두 손 사이(눈 앞 48 · 아래 21cm)를 무기 메시 공간으로 옮긴 값,
	// 3인칭은 그립 앞. 화면(모델 +X)이 나를 보게 요 -90
	static ConstructorHelpers::FObjectFinder<UStaticMesh> ChargeMesh(TEXT("/Game/Blueprints/Game/SM_DemolitionCharge.SM_DemolitionCharge"));
	const FRotator BombRotation(0.f, -90.f, 0.f);

	FirstPersonBombMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("FirstPersonBombMesh"));
	FirstPersonBombMesh->SetupAttachment(FirstPersonMesh);
	FirstPersonBombMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	FirstPersonBombMesh->SetOnlyOwnerSee(true);
	FirstPersonBombMesh->CastShadow = false;
	FirstPersonBombMesh->SetRelativeLocationAndRotation(FVector(12.f, 16.f, -12.5f), BombRotation);
	FirstPersonBombMesh->SetRelativeScale3D(FVector(0.85f));

	ThirdPersonBombMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("ThirdPersonBombMesh"));
	ThirdPersonBombMesh->SetupAttachment(ThirdPersonMesh);
	ThirdPersonBombMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	ThirdPersonBombMesh->SetOwnerNoSee(true);
	ThirdPersonBombMesh->SetRelativeLocationAndRotation(FVector(0.f, 8.f, -8.f), BombRotation);
	ThirdPersonBombMesh->SetRelativeScale3D(FVector(0.55f));
	ThirdPersonBombInHand = ThirdPersonBombMesh->GetRelativeTransform();

	if (ChargeMesh.Succeeded())
	{
		FirstPersonBombMesh->SetStaticMesh(ChargeMesh.Object);
		ThirdPersonBombMesh->SetStaticMesh(ChargeMesh.Object);
	}
}

void AWDBombWeapon::HandleBombActionChanged(EWDBombAction Action)
{
	Super::HandleBombActionChanged(Action);

	const AWDCharacter* Character = Cast<AWDCharacter>(GetOwner());
	const AWDGameState* WDGameState = GetWorld()->GetGameState<AWDGameState>();
	const AWDBomb* Bomb = WDGameState ? WDGameState->GetBomb() : nullptr;
	if (Action == EWDBombAction::Plant && Character && Bomb)
	{
		// 놓인 폭탄(AWDBomb)과 같은 자리 · 방향 · 크기라 설치가 끝나 바뀌어도 그대로 보인다
		// 장착 표시(ApplyMeshVisibility)는 붙은 자식에게만 퍼지므로, 장착이 늦게 복제돼도 바닥에 보이게 따로 켠다
		ThirdPersonBombMesh->DetachFromComponent(FDetachmentTransformRules::KeepWorldTransform);
		ThirdPersonBombMesh->SetWorldTransform(Bomb->FindPlantTransform(*Character));
		ThirdPersonBombMesh->SetVisibility(true);
	}
	else if (ThirdPersonBombMesh->GetAttachParent() != ThirdPersonMesh)
	{
		ThirdPersonBombMesh->AttachToComponent(ThirdPersonMesh, FAttachmentTransformRules::KeepRelativeTransform);
		ThirdPersonBombMesh->SetRelativeTransform(ThirdPersonBombInHand);
		ThirdPersonBombMesh->SetVisibility(ThirdPersonMesh->IsVisible());
	}
}

#undef LOCTEXT_NAMESPACE
