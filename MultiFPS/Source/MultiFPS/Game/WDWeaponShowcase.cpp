// Copyright Epic Games, Inc. All Rights Reserved.

#include "Game/WDWeaponShowcase.h"
#include "Character/WDCharacter.h"
#include "Components/CapsuleComponent.h"
#include "Components/TextRenderComponent.h"
#include "Weapon/WDEquipmentComponent.h"
#include "Weapon/WDWeapon.h"
#include "Weapon/WDWeaponCatalog.h"

namespace WDWeaponShowcase
{
	// 이름표는 발에서 이만큼 위
	constexpr float LabelHeight = 210.f;
}

AWDWeaponShowcase::AWDWeaponShowcase()
{
	PrimaryActorTick.bCanEverTick = false;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	WeaponCatalog = TSoftObjectPtr<UWDWeaponCatalog>(FSoftObjectPath(TEXT("/Game/Data/DA_WeaponCatalog.DA_WeaponCatalog")));
}

void AWDWeaponShowcase::BeginPlay()
{
	Super::BeginPlay();

	if (!HasAuthority() || !CharacterClass)
	{
		return;
	}

	TArray<TSubclassOf<AWDWeapon>> WeaponClasses;
	if (const UWDWeaponCatalog* Catalog = WeaponCatalog.LoadSynchronous())
	{
		for (const FWDWeaponShopItem& Item : Catalog->Items)
		{
			WeaponClasses.AddUnique(Item.WeaponClass);
		}
	}
	for (const TSubclassOf<AWDWeapon>& WeaponClass : ExtraWeapons)
	{
		WeaponClasses.AddUnique(WeaponClass);
	}
	WeaponClasses.Remove(nullptr);

	for (int32 Index = 0; Index < WeaponClasses.Num(); ++Index)
	{
		SpawnHolder(WeaponClasses[Index], Index);
	}
}

void AWDWeaponShowcase::SpawnHolder(TSubclassOf<AWDWeapon> WeaponClass, int32 Index)
{
	// 액터 위치가 발밑이다
	const FVector Feet = GetActorLocation() + GetActorRightVector() * (Spacing * Index);
	const float HalfHeight = CharacterClass->GetDefaultObject<AWDCharacter>()->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AWDCharacter* Holder = GetWorld()->SpawnActor<AWDCharacter>(CharacterClass, Feet + FVector(0.f, 0.f, HalfHeight), GetActorRotation(), Params);
	if (!Holder)
	{
		return;
	}
	Holder->GetEquipment()->GiveWeapon(WeaponClass);
	// 시뮬레이트(플레이어 없음)에서는 "주인만 보기"가 안 먹어 1인칭 팔 · 무기가 몸에 겹쳐 그려진다
	Holder->GetFirstPersonRig()->SetVisibility(false, true);
	// 화면 밖에서 찍어도(뷰포트 캡처 · 다른 창) 자세가 멈춰 있지 않게
	Holder->GetMesh()->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;

	UTextRenderComponent* Label = NewObject<UTextRenderComponent>(this);
	Label->SetupAttachment(RootComponent);
	Label->RegisterComponent();
	Label->SetWorldLocationAndRotation(Feet + FVector(0.f, 0.f, WDWeaponShowcase::LabelHeight), GetActorRotation());
	Label->SetHorizontalAlignment(EHTA_Center);
	Label->SetWorldSize(16.f);
	// 기본 글꼴에 한글이 없어 무기 표시 이름 대신 BP 이름(BP_Weapon_ 뺌)을 쓴다
	FString Name = WeaponClass->GetName();
	Name.RemoveFromStart(TEXT("BP_Weapon_"));
	Name.RemoveFromEnd(TEXT("_C"));
	Label->SetText(FText::AsCultureInvariant(Name));
}
