// Copyright Epic Games, Inc. All Rights Reserved.

#include "Weapon/WDLaunchPad.h"
#include "Character/WDCharacter.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Particles/ParticleSystem.h"
#include "UObject/ConstructorHelpers.h"
#include "MultiFPS.h"

namespace WDLaunchPad
{
	constexpr float TriggerHalfHeight = 40.f;
	// Plate 메시의 반지름(cm). Radius / 이 값만큼 가로로 늘린다
	constexpr float PlateMeshRadius = 50.f;
}

AWDLaunchPad::AWDLaunchPad()
{
	PrimaryActorTick.bCanEverTick = false;
	bReplicates = true;
	SetCanBeDamaged(false);

	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));

	Trigger = CreateDefaultSubobject<UBoxComponent>(TEXT("Trigger"));
	Trigger->SetupAttachment(RootComponent);
	Trigger->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	Trigger->SetCollisionResponseToAllChannels(ECR_Ignore);
	Trigger->SetCollisionResponseToChannel(ECC_Pawn, ECR_Overlap);
	Trigger->SetGenerateOverlapEvents(true);

	Plate = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Plate"));
	Plate->SetupAttachment(RootComponent);
	Plate->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	// 블루프린트가 메시를 정하지 않았을 때의 납작한 원판(엔진 원기둥은 지름 · 높이 100cm)
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cylinder(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	if (Cylinder.Succeeded())
	{
		Plate->SetStaticMesh(Cylinder.Object);
		Plate->SetRelativeLocation(FVector(0.f, 0.f, 2.f));
		Plate->SetRelativeScale3D(FVector(1.f, 1.f, 0.04f));
	}
}

void AWDLaunchPad::PostInitializeComponents()
{
	Super::PostInitializeComponents();

	Trigger->SetBoxExtent(FVector(Radius, Radius, WDLaunchPad::TriggerHalfHeight));
	Trigger->SetRelativeLocation(FVector(0.f, 0.f, WDLaunchPad::TriggerHalfHeight));
	const float Spread = Radius / WDLaunchPad::PlateMeshRadius;
	Plate->SetRelativeScale3D(FVector(Spread, Spread, Plate->GetRelativeScale3D().Z));
}

void AWDLaunchPad::BeginPlay()
{
	Super::BeginPlay();

	Trigger->OnComponentBeginOverlap.AddDynamic(this, &ThisClass::OnTriggerOverlap);
	if (HasAuthority() && GetLifeSpan() <= 0.f)
	{
		SetLifeSpan(Lifetime);
	}
}

void AWDLaunchPad::SetLifetime(float Seconds)
{
	SetLifeSpan(Seconds > 0.f ? Seconds : Lifetime);
}

void AWDLaunchPad::OnTriggerOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor, UPrimitiveComponent* OtherComp, int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult)
{
	AWDCharacter* Character = Cast<AWDCharacter>(OtherActor);
	if (!Character || Character->IsDead() || OtherComp != Character->GetRootComponent())
	{
		return;
	}
	const double Now = GetWorld()->GetTimeSeconds();
	if (const double* Last = LastLaunchTimes.Find(Character); Last && Now - *Last < ReuseDelay)
	{
		return;
	}
	LastLaunchTimes.Add(Character, Now);

	// 시뮬레이트 프록시는 서버 이동을 받아 따라오므로 보이기만 한다
	if (HasAuthority() || Character->IsLocallyControlled())
	{
		Character->LaunchCharacter(FVector(0.f, 0.f, LaunchSpeed), false, true);
		UE_LOGF(LogMultiFPS, Verbose, "%ls launched %ls", *GetName(), *Character->GetName());
	}
	if (GetNetMode() == NM_DedicatedServer)
	{
		return;
	}
	// 겹침은 모든 머신에서 생기므로 보이는 것은 각자 낸다
	if (LaunchEffect)
	{
		UGameplayStatics::SpawnEmitterAtLocation(this, LaunchEffect, GetActorLocation(), FRotator::ZeroRotator, FVector(LaunchEffectScale));
	}
	if (LaunchSound)
	{
		UGameplayStatics::PlaySoundAtLocation(this, LaunchSound, GetActorLocation());
	}
}
