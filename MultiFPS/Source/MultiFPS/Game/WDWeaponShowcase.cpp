// Copyright Epic Games, Inc. All Rights Reserved.

#include "Game/WDWeaponShowcase.h"
#include "Character/WDAgentDefinition.h"
#include "Character/WDAgentSettings.h"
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

	TArray<const UWDAgentDefinition*> Shown;
	for (const TSoftObjectPtr<UWDAgentDefinition>& Agent : Agents)
	{
		Shown.Add(Agent.LoadSynchronous());
	}
	if (Agents.IsEmpty())
	{
		Shown = GetDefault<UWDAgentSettings>()->LoadAgents();
	}
	for (int32 Index = 0; Index < Shown.Num(); ++Index)
	{
		const UWDAgentDefinition* Agent = Shown[Index];
		if (!Agent)
		{
			continue;
		}
		const FVector Feet = GetActorLocation() - GetActorRightVector() * (Spacing * (Index + 1));
		if (AWDCharacter* Model = SpawnCharacter(AgentWeapon, Feet))
		{
			Model->GetFirstPersonRig()->SetVisibility(false, true);
			// 플레이어 상태가 없어 요원을 직접 입힌다
			Model->ApplyAppearance(Agent);
		}
		FString Name = Agent->GetName();
		Name.RemoveFromStart(TEXT("DA_Agent_"));
		AddLabel(Feet, Name);
	}
}

void AWDWeaponShowcase::SpawnHolder(TSubclassOf<AWDWeapon> WeaponClass, int32 Index)
{
	// 액터 위치가 발밑이다
	const FVector Feet = GetActorLocation() + GetActorRightVector() * (Spacing * Index);
	// 시뮬레이트(플레이어 없음)에서는 "주인만 보기" · "주인은 안 보기"가 안 먹어 1인칭과 3인칭이 겹쳐 그려지므로 한쪽씩 숨긴다
	if (AWDCharacter* Holder = SpawnCharacter(WeaponClass, Feet))
	{
		Holder->GetFirstPersonRig()->SetVisibility(false, true);
	}
	if (FirstPersonRowGap > 0.f)
	{
		if (AWDCharacter* Viewer = SpawnCharacter(WeaponClass, Feet - GetActorForwardVector() * FirstPersonRowGap))
		{
			// 3인칭 무기는 몸에 붙어 있어 같이 숨는다
			Viewer->GetMesh()->SetVisibility(false, true);
		}
	}

	// 기본 글꼴에 한글이 없어 무기 표시 이름 대신 BP 이름(BP_Weapon_ 뺌)을 쓴다
	FString Name = WeaponClass->GetName();
	Name.RemoveFromStart(TEXT("BP_Weapon_"));
	Name.RemoveFromEnd(TEXT("_C"));
	AddLabel(Feet, Name);
}

void AWDWeaponShowcase::AddLabel(const FVector& Feet, const FString& Name)
{
	UTextRenderComponent* Label = NewObject<UTextRenderComponent>(this);
	Label->SetupAttachment(RootComponent);
	Label->RegisterComponent();
	Label->SetWorldLocationAndRotation(Feet + FVector(0.f, 0.f, WDWeaponShowcase::LabelHeight), GetActorRotation());
	Label->SetHorizontalAlignment(EHTA_Center);
	Label->SetWorldSize(16.f);
	Label->SetText(FText::AsCultureInvariant(Name));
}

AWDCharacter* AWDWeaponShowcase::SpawnCharacter(TSubclassOf<AWDWeapon> WeaponClass, const FVector& Feet) const
{
	const float HalfHeight = CharacterClass->GetDefaultObject<AWDCharacter>()->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AWDCharacter* Character = GetWorld()->SpawnActor<AWDCharacter>(CharacterClass, Feet + FVector(0.f, 0.f, HalfHeight), GetActorRotation(), Params);
	if (!Character)
	{
		return nullptr;
	}
	Character->GetEquipment()->GiveWeapon(WeaponClass);
	// 화면 밖에서 찍어도(뷰포트 캡처 · 다른 창) 자세가 멈춰 있지 않게
	Character->GetMesh()->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
	Character->GetFirstPersonMesh()->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
	// 조종자가 없어 무기 1인칭 메시는 기본으로 틱이 꺼진다
	if (AWDWeapon* Weapon = Character->GetEquipment()->GetCurrentWeapon())
	{
		Weapon->SetAlwaysTickFirstPerson(true);
	}
	return Character;
}
