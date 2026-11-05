// Copyright Epic Games, Inc. All Rights Reserved.

#include "Character/WDHealCueComponent.h"
#include "AbilitySystem/WDGameplayTags.h"
#include "AbilitySystemComponent.h"
#include "Components/AudioComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/Actor.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInterface.h"
#include "MultiFPS.h"
#include "Particles/ParticleSystem.h"
#include "Sound/SoundBase.h"
#include "TimerManager.h"
#include "UObject/ConstructorHelpers.h"

UWDHealCueComponent::UWDHealCueComponent()
{
	PrimaryComponentTick.bCanEverTick = false;

	// 합성음(SourceArt/Sounds/make_sounds.py)
	static ConstructorHelpers::FObjectFinder<USoundBase> HealLoop(TEXT("/Game/Audio/Abilities/S_Heal_Loop.S_Heal_Loop"));
	if (HealLoop.Succeeded())
	{
		LoopSound = HealLoop.Object;
	}
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cylinder(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	if (Cylinder.Succeeded())
	{
		AuraMesh = Cylinder.Object;
	}
	static ConstructorHelpers::FObjectFinder<UParticleSystem> Sparks(TEXT("/Game/Realistic_Starter_VFX_Pack_Vol2/Particles/Sparks/P_Sparks_C.P_Sparks_C"));
	if (Sparks.Succeeded())
	{
		ReviveEffect = Sparks.Object;
	}
}

void UWDHealCueComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	Unbind();
	GetWorld()->GetTimerManager().ClearTimer(ReviveAuraTimer);
	Super::EndPlay(EndPlayReason);
}

void UWDHealCueComponent::Bind(UAbilitySystemComponent& AbilitySystem)
{
	// 되살아난 빛은 그대로 둔다: 클라이언트에서는 되살림 연출이 어빌리티 시스템보다 먼저 올 수 있다
	StopListening();
	if (GetNetMode() == NM_DedicatedServer)
	{
		return;
	}
	BoundSystem = &AbilitySystem;
	HealingHandle = AbilitySystem.RegisterGameplayTagEvent(WDGameplayTags::State_Healing, EGameplayTagEventType::NewOrRemoved)
		.AddUObject(this, &ThisClass::HandleHealingChanged);
	SetHealing(AbilitySystem.HasMatchingGameplayTag(WDGameplayTags::State_Healing));
}

void UWDHealCueComponent::Unbind()
{
	StopListening();
	SetHealing(false);
	EndReviveAura();
}

void UWDHealCueComponent::StopListening()
{
	if (UAbilitySystemComponent* AbilitySystem = BoundSystem.Get())
	{
		AbilitySystem->RegisterGameplayTagEvent(WDGameplayTags::State_Healing, EGameplayTagEventType::NewOrRemoved).Remove(HealingHandle);
	}
	BoundSystem.Reset();
	HealingHandle.Reset();
}

void UWDHealCueComponent::PlayRevived()
{
	const AActor* Owner = GetOwner();
	if (GetNetMode() == NM_DedicatedServer || !Owner)
	{
		return;
	}
	UE_LOGF(LogMultiFPS, Verbose, "%ls revive cue", *Owner->GetName());
	if (ReviveEffect)
	{
		// 캡슐 가운데(가슴 높이 근처)에서 위로 튀는 불꽃 한 번
		UGameplayStatics::SpawnEmitterAtLocation(this, ReviveEffect, Owner->GetActorLocation());
	}
	if (ReviveAuraTime > 0.f)
	{
		GetWorld()->GetTimerManager().SetTimer(ReviveAuraTimer, this, &ThisClass::EndReviveAura, ReviveAuraTime);
	}
	UpdateAura();
}

void UWDHealCueComponent::HandleHealingChanged(const FGameplayTag Tag, int32 Count)
{
	UE_LOGF(LogMultiFPS, Verbose, "%ls healing cue %ls", *GetNameSafe(GetOwner()), Count > 0 ? TEXT("on") : TEXT("off"));
	SetHealing(Count > 0);
}

void UWDHealCueComponent::SetHealing(bool bInHealing)
{
	bHealing = bInHealing;
	UpdateAura();
	if (!bHealing)
	{
		if (LoopAudio)
		{
			LoopAudio->Stop();
			LoopAudio = nullptr;
		}
		return;
	}
	const AActor* Owner = GetOwner();
	if (!LoopAudio && LoopSound && Owner)
	{
		LoopAudio = UGameplayStatics::SpawnSoundAttached(LoopSound, Owner->GetRootComponent());
	}
}

void UWDHealCueComponent::EndReviveAura()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(ReviveAuraTimer);
	}
	UpdateAura();
}

void UWDHealCueComponent::UpdateAura()
{
	const UWorld* World = GetWorld();
	const bool bShow = bHealing || (World && World->GetTimerManager().IsTimerActive(ReviveAuraTimer));
	AActor* Owner = GetOwner();
	if (!bShow || !Owner || !AuraMesh || !AuraMaterial)
	{
		if (AuraComponent)
		{
			AuraComponent->SetVisibility(false);
		}
		return;
	}
	if (!AuraComponent)
	{
		AuraComponent = NewObject<UStaticMeshComponent>(Owner, TEXT("HealAura"));
		AuraComponent->SetStaticMesh(AuraMesh);
		AuraComponent->SetMaterial(0, AuraMaterial);
		AuraComponent->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		AuraComponent->SetCastShadow(false);
		// 자기 몸을 감싼 원기둥은 1인칭 화면을 가리므로 본인에게는 소리만
		AuraComponent->SetOwnerNoSee(true);
		AuraComponent->SetupAttachment(Owner->GetRootComponent());
		AuraComponent->RegisterComponent();
		// 메시는 지름 · 높이 100cm: 캡슐보다 조금 크게
		float Radius = 34.f;
		float HalfHeight = 88.f;
		Owner->GetSimpleCollisionCylinder(Radius, HalfHeight);
		AuraComponent->SetRelativeScale3D(FVector(Radius * 2.6f / 100.f, Radius * 2.6f / 100.f, HalfHeight * 2.f / 100.f));
	}
	AuraComponent->SetVisibility(true);
}
