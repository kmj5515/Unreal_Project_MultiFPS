// Copyright Epic Games, Inc. All Rights Reserved.

#include "Weapon/WDShieldWall.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/CollisionProfile.h"
#include "Engine/DamageEvents.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/GameStateBase.h"
#include "TimerManager.h"
#include "Materials/MaterialInterface.h"
#include "MultiFPS.h"
#include "Net/UnrealNetwork.h"
#include "UObject/ConstructorHelpers.h"
#include "Weapon/WDWeaponHits.h"

AWDShieldWall::AWDShieldWall()
{
	bReplicates = true;
	SetReplicatingMovement(false);
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;

	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));

	// 엔진 기본 1m 큐브(원점이 중심)를 칸 크기로 늘린다
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
	Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
	Mesh->SetupAttachment(RootComponent);
	Mesh->SetCollisionProfileName(UCollisionProfile::BlockAll_ProfileName);
	Mesh->ComponentTags.Add(WDWeaponHits::ImpenetrableTag);
	if (Cube.Succeeded())
	{
		Mesh->SetStaticMesh(Cube.Object);
	}
}

void AWDShieldWall::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(AWDShieldWall, BrokenSegments);
	DOREPLIFETIME(AWDShieldWall, StartTime);
	DOREPLIFETIME(AWDShieldWall, EndTime);
}

void AWDShieldWall::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);

	const int32 Count = FMath::Clamp(Segments, 1, 32);
	if (SegmentMeshes.Num() != Count)
	{
		for (UStaticMeshComponent* Segment : SegmentMeshes)
		{
			if (Segment && Segment != Mesh)
			{
				Segment->DestroyComponent();
			}
		}
		SegmentMeshes.Reset();
		SegmentMeshes.Add(Mesh);
		for (int32 Index = 1; Index < Count; ++Index)
		{
			UStaticMeshComponent* Segment = NewObject<UStaticMeshComponent>(this, *FString::Printf(TEXT("Segment%d"), Index));
			Segment->SetupAttachment(RootComponent);
			Segment->SetStaticMesh(Mesh->GetStaticMesh());
			Segment->SetMaterial(0, Mesh->GetMaterial(0));
			Segment->SetCollisionProfileName(UCollisionProfile::BlockAll_ProfileName);
			Segment->ComponentTags = Mesh->ComponentTags;
			Segment->RegisterComponent();
			SegmentMeshes.Add(Segment);
		}
	}

	// 칸은 폭 방향(Y)으로 나란히
	const float Width = Size.Y / Count;
	for (int32 Index = 0; Index < Count; ++Index)
	{
		SegmentMeshes[Index]->SetRelativeLocation(FVector(0.f, (Index + 0.5f) * Width - Size.Y * 0.5f, Size.Z * 0.5f));
		SegmentMeshes[Index]->SetRelativeScale3D(FVector(Size.X, Width, Size.Z) / 100.f);
	}
}

void AWDShieldWall::BeginPlay()
{
	Super::BeginPlay();

	SetCanBeDamaged(SegmentHealth > 0.f);
	SegmentHealthLeft.Init(SegmentHealth, SegmentMeshes.Num());
	OnRep_BrokenSegments();
	if (HasAuthority())
	{
		StartTime = GetServerTime();
	}
	UpdateMotion();
}

void AWDShieldWall::SetLifetime(float Lifetime)
{
	SetLifeSpan(Lifetime);
	EndTime = GetServerTime() + Lifetime;
	OnRep_EndTime();
}

void AWDShieldWall::OnRep_EndTime()
{
	if (bPreview || EndTime <= 0.0)
	{
		return;
	}
	const float Delay = static_cast<float>(EndTime - SinkTime - GetServerTime());
	if (Delay > 0.f)
	{
		GetWorldTimerManager().SetTimer(SinkTimer, this, &ThisClass::UpdateMotion, Delay);
	}
	else
	{
		UpdateMotion();
	}
}

double AWDShieldWall::GetServerTime() const
{
	const AGameStateBase* GameState = GetWorld()->GetGameState();
	return GameState ? GameState->GetServerWorldTimeSeconds() : GetWorld()->GetTimeSeconds();
}

float AWDShieldWall::GetHeightAlpha() const
{
	if (bPreview)
	{
		return 1.f;
	}
	const double Now = GetServerTime();
	const float Rise = RiseTime > 0.f ? static_cast<float>((Now - StartTime) / RiseTime) : 1.f;
	const float Sink = EndTime > 0.0 && SinkTime > 0.f ? static_cast<float>((EndTime - Now) / SinkTime) : 1.f;
	return FMath::Clamp(FMath::Min(Rise, Sink), 0.f, 1.f);
}

void AWDShieldWall::UpdateMotion()
{
	const float Alpha = GetHeightAlpha();
	ApplyHeight(Alpha);
	const bool bSinking = EndTime > 0.0 && GetServerTime() >= EndTime - SinkTime;
	SetActorTickEnabled(Alpha < 1.f || bSinking);
}

void AWDShieldWall::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	UpdateMotion();
}

void AWDShieldWall::ApplyHeight(float Alpha)
{
	// 바닥에 붙은 채로 높이만 바뀐다. 0 크기는 충돌이 깨지므로 아주 얇게 남긴다
	const float Height = Size.Z * FMath::Max(Alpha, 0.01f);
	const float Width = Size.Y / FMath::Max(SegmentMeshes.Num(), 1);
	for (int32 Index = 0; Index < SegmentMeshes.Num(); ++Index)
	{
		SegmentMeshes[Index]->SetRelativeLocation(FVector(0.f, (Index + 0.5f) * Width - Size.Y * 0.5f, Height * 0.5f));
		SegmentMeshes[Index]->SetRelativeScale3D(FVector(Size.X, Width, Height) / 100.f);
	}
}

void AWDShieldWall::SetPreview(UMaterialInterface* Material)
{
	bPreview = true;
	SetActorTickEnabled(false);
	ApplyHeight(1.f);
	SetActorEnableCollision(false);
	SetCanBeDamaged(false);
	for (UStaticMeshComponent* Segment : SegmentMeshes)
	{
		Segment->SetCastShadow(false);
		if (Material)
		{
			Segment->SetMaterial(0, Material);
		}
	}
}

float AWDShieldWall::TakeDamage(float DamageAmount, const FDamageEvent& DamageEvent, AController* EventInstigator, AActor* DamageCauser)
{
	if (!HasAuthority() || SegmentHealth <= 0.f || DamageAmount <= 0.f || !DamageEvent.IsOfType(FPointDamageEvent::ClassID))
	{
		return 0.f;
	}
	const UPrimitiveComponent* HitComponent = static_cast<const FPointDamageEvent&>(DamageEvent).HitInfo.GetComponent();
	const int32 Index = SegmentMeshes.IndexOfByKey(HitComponent);
	if (!SegmentHealthLeft.IsValidIndex(Index) || (BrokenSegments & (1 << Index)))
	{
		return 0.f;
	}

	SegmentHealthLeft[Index] -= DamageAmount;
	UE_LOGF(LogMultiFPS, Verbose, "%ls segment %d took %.0f, %.0f left", *GetName(), Index, DamageAmount, SegmentHealthLeft[Index]);
	if (SegmentHealthLeft[Index] <= 0.f)
	{
		BrokenSegments |= 1 << Index;
		OnRep_BrokenSegments();
		if (BrokenSegments == static_cast<int32>((1ull << SegmentMeshes.Num()) - 1))
		{
			Destroy();
		}
	}
	return DamageAmount;
}

void AWDShieldWall::OnRep_BrokenSegments()
{
	for (int32 Index = 0; Index < SegmentMeshes.Num(); ++Index)
	{
		if (BrokenSegments & (1 << Index))
		{
			SegmentMeshes[Index]->SetVisibility(false);
			SegmentMeshes[Index]->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		}
	}
}
