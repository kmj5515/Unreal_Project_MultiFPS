// Copyright Epic Games, Inc. All Rights Reserved.

#include "Character/WDHealCueComponent.h"
#include "AbilitySystem/WDGameplayTags.h"
#include "AbilitySystemComponent.h"
#include "Components/AudioComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/Character.h"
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
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Plane(TEXT("/Engine/BasicShapes/Plane.Plane"));
	if (Plane.Succeeded())
	{
		RingMesh = Plane.Object;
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
	const bool bChanged = bHealing != bInHealing;
	bHealing = bInHealing;
	UpdateAura();
	if (bChanged)
	{
		OnHealingChanged.Broadcast();
	}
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
	if (bShow && Owner && !MotesComponent && !RingComponent)
	{
		MotesComponent = CreateAuraPart(*Owner, TEXT("HealMotes"), MotesMesh, MotesMaterial);
		if (MotesComponent)
		{
			// 몸 둘레 알갱이는 1인칭 화면을 가리므로 본인에게는 안 보인다(본인은 화면 가장자리 빛 · 바닥 고리)
			MotesComponent->SetOwnerNoSee(true);
			// 정점이 재질에서 흔들리고 커지므로 경계를 조금 넓힌다
			MotesComponent->SetBoundsScale(1.3f);
		}
		RingComponent = CreateAuraPart(*Owner, TEXT("HealRing"), RingMesh, RingMaterial);
		if (RingComponent)
		{
			float Radius = 34.f;
			float HalfHeight = 88.f;
			Owner->GetSimpleCollisionCylinder(Radius, HalfHeight);
			const float Scale = Radius * RingRadiusScale / 100.f;
			// 바닥과 겹쳐 깜빡이지 않게 2cm 띄운다
			RingComponent->SetRelativeLocation(FVector(0.f, 0.f, 2.f));
			RingComponent->SetRelativeScale3D(FVector(Scale, Scale, 1.f));
		}
	}
	for (UStaticMeshComponent* Part : { MotesComponent.Get(), RingComponent.Get() })
	{
		if (Part)
		{
			Part->SetVisibility(bShow);
		}
	}
}

UStaticMeshComponent* UWDHealCueComponent::CreateAuraPart(AActor& Owner, const TCHAR* Name, UStaticMesh* Mesh, UMaterialInterface* Material) const
{
	if (!Mesh || !Material)
	{
		return nullptr;
	}
	UStaticMeshComponent* Part = NewObject<UStaticMeshComponent>(&Owner, Name);
	Part->SetStaticMesh(Mesh);
	Part->SetMaterial(0, Material);
	Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Part->SetCastShadow(false);
	// 몸 메시는 원점이 발이고 웅크려도 발이 바닥에 있다(캡슐 가운데는 웅크리면 내려감). 숨긴 리더 몸이어도 자식은 따로 그려진다
	const ACharacter* Character = Cast<ACharacter>(&Owner);
	USceneComponent* Parent = Character && Character->GetMesh() ? Character->GetMesh() : Owner.GetRootComponent();
	Part->SetupAttachment(Parent);
	// 몸 메시의 요 회전 · 크기를 따르지 않게: 고리는 둥글고 알갱이 재질은 월드 위쪽 · 로컬 cm 기준
	Part->SetUsingAbsoluteRotation(true);
	Part->SetUsingAbsoluteScale(true);
	Part->RegisterComponent();
	return Part;
}
