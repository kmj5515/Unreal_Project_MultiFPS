// Copyright Epic Games, Inc. All Rights Reserved.

#include "Weapon/WDLaunchPad.h"
#include "Character/WDCharacter.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "TimerManager.h"
#include "UObject/ConstructorHelpers.h"
#include "Weapon/WDLightning.h"
#include "MultiFPS.h"

namespace WDLaunchPad
{
	constexpr float PlateHeight = 4.f;
	constexpr float TriggerHalfHeight = 40.f;
	// 판은 은은하게, 번개만 밝게
	constexpr float PlateGlow = 0.6f;
	constexpr float LaunchBoltHeight = 350.f;
	constexpr float LaunchBoltLifetime = 0.3f;
}

AWDLaunchPad::AWDLaunchPad()
{
	PrimaryActorTick.bCanEverTick = false;
	bReplicates = true;
	SetCanBeDamaged(false);
	SparkClass = AWDLightningBolt::StaticClass();
	LaunchBoltClass = AWDLightningBolt::StaticClass();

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
	Plate->CastShadow = false;
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cylinder(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	if (Cylinder.Succeeded())
	{
		Plate->SetStaticMesh(Cylinder.Object);
	}
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Glow(TEXT("/Game/Blueprints/Abilities/M_Lightning.M_Lightning"));
	if (Glow.Succeeded())
	{
		Plate->SetMaterial(0, Glow.Object);
	}
}

void AWDLaunchPad::PostInitializeComponents()
{
	Super::PostInitializeComponents();

	// 크기는 Radius를 따른다. 엔진 원기둥은 지름 · 높이 100cm
	Trigger->SetBoxExtent(FVector(Radius, Radius, WDLaunchPad::TriggerHalfHeight));
	Trigger->SetRelativeLocation(FVector(0.f, 0.f, WDLaunchPad::TriggerHalfHeight));
	Plate->SetRelativeScale3D(FVector(Radius / 50.f, Radius / 50.f, WDLaunchPad::PlateHeight / 100.f));
	Plate->SetRelativeLocation(FVector(0.f, 0.f, WDLaunchPad::PlateHeight * 0.5f));
}

void AWDLaunchPad::BeginPlay()
{
	Super::BeginPlay();

	Trigger->OnComponentBeginOverlap.AddDynamic(this, &ThisClass::OnTriggerOverlap);
	if (HasAuthority() && GetLifeSpan() <= 0.f)
	{
		SetLifeSpan(Lifetime);
	}
	if (GetNetMode() != NM_DedicatedServer)
	{
		if (UMaterialInstanceDynamic* Material = Plate->CreateDynamicMaterialInstance(0))
		{
			Material->SetScalarParameterValue(TEXT("Intensity"), WDLaunchPad::PlateGlow);
		}
		GetWorldTimerManager().SetTimer(SparkTimer, this, &ThisClass::Spark, SparkInterval, true, FMath::FRandRange(0.f, SparkInterval));
	}
}

void AWDLaunchPad::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	GetWorldTimerManager().ClearTimer(SparkTimer);

	Super::EndPlay(EndPlayReason);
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
	const FVector Base = GetActorLocation();
	if (AWDLightningBolt* Bolt = AWDLightningBolt::SpawnLocal(GetWorld(), LaunchBoltClass, Base, WDLaunchPad::LaunchBoltLifetime))
	{
		Bolt->AddLine(Base, Base + FVector(0.f, 0.f, WDLaunchPad::LaunchBoltHeight));
	}
}

void AWDLaunchPad::Spark()
{
	// 판 가장자리 두 점을 잇는 낮은 호
	const FVector Base = GetActorLocation() + FVector(0.f, 0.f, WDLaunchPad::PlateHeight);
	const FVector From = Base + FVector(FMath::RandPointInCircle(Radius), 0.f);
	const FVector To = Base + FVector(FMath::RandPointInCircle(Radius), 0.f);
	const FVector Peak = (From + To) * 0.5f + FVector(0.f, 0.f, FMath::FRandRange(10.f, 30.f));
	if (AWDLightningBolt* Bolt = AWDLightningBolt::SpawnLocal(GetWorld(), SparkClass, Base, SparkInterval * 0.6f))
	{
		Bolt->AddPath({ From, Peak, To });
	}
}
