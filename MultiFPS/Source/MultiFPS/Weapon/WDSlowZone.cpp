// Copyright Epic Games, Inc. All Rights Reserved.

#include "Weapon/WDSlowZone.h"
#include "Components/DecalComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "TimerManager.h"
#include "Engine/World.h"
#include "GameFramework/GameStateBase.h"
#include "Net/UnrealNetwork.h"
#include "NiagaraComponent.h"
#include "Weapon/WDSlowZoneSubsystem.h"

namespace WDSlowZone
{
	// 끝난 뒤 제거가 복제되기 전 클라이언트가 먼저 끝을 판단하도록 조금 더 둔다
	constexpr float LingerAfterEnd = 1.f;
}

AWDSlowZone::AWDSlowZone()
{
	PrimaryActorTick.bCanEverTick = false;
	bReplicates = true;
	SetCanBeDamaged(false);

	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));

	Decal = CreateDefaultSubobject<UDecalComponent>(TEXT("Decal"));
	Decal->SetupAttachment(RootComponent);
	// 데칼은 X축으로 투영한다: 아래를 향하게
	Decal->SetRelativeRotation(FRotator(-90.f, 0.f, 0.f));

	Effect = CreateDefaultSubobject<UNiagaraComponent>(TEXT("Effect"));
	Effect->SetupAttachment(RootComponent);
}

void AWDSlowZone::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME_CONDITION(AWDSlowZone, SourceTeam, COND_InitialOnly);
	DOREPLIFETIME_CONDITION(AWDSlowZone, EndTime, COND_InitialOnly);
}

void AWDSlowZone::PostInitializeComponents()
{
	Super::PostInitializeComponents();

	// 투영 깊이는 위아래 모두 덮도록
	Decal->DecalSize = FVector(Height + MaxStepDown, Radius, Radius);
}

void AWDSlowZone::BeginPlay()
{
	Super::BeginPlay();

	if (HasAuthority())
	{
		EndTime = GetServerTime() + Duration;
		SetLifeSpan(Duration + WDSlowZone::LingerAfterEnd);
		ScheduleFadeOut();
	}

	if (UWDSlowZoneSubsystem* Zones = GetWorld()->GetSubsystem<UWDSlowZoneSubsystem>())
	{
		Zones->Register(this);
	}
	PlaceDressing();
}

void AWDSlowZone::PlaceDressing()
{
	if (!DressingMesh || GetNetMode() == NM_DedicatedServer)
	{
		return;
	}
	// 지역 위치로 섞어 머신마다 같은 배치
	const FVector Origin = GetActorLocation();
	FRandomStream Stream(FMath::RoundToInt(Origin.X) * 73856093 ^ FMath::RoundToInt(Origin.Y) * 19349663);
	FCollisionQueryParams Params(SCENE_QUERY_STAT(WDSlowZoneDressing), false, this);
	for (int32 Index = 0; Index < DressingCount; ++Index)
	{
		// 고르게 퍼지도록 원판 넓이 기준으로 뽑고 가장자리는 조금 비운다
		const float Angle = Stream.FRandRange(0.f, UE_TWO_PI);
		const float Distance = Radius * 0.85f * FMath::Sqrt(Stream.FRand());
		const FVector Above = Origin + FVector(FMath::Cos(Angle) * Distance, FMath::Sin(Angle) * Distance, Height * 0.5f);
		FHitResult Ground;
		if (!GetWorld()->LineTraceSingleByChannel(Ground, Above, Above - FVector(0.f, 0.f, Height + MaxStepDown), ECC_Visibility, Params))
		{
			continue;
		}
		UStaticMeshComponent* Dressing = NewObject<UStaticMeshComponent>(this, *FString::Printf(TEXT("Dressing%d"), Index));
		Dressing->SetupAttachment(RootComponent);
		Dressing->SetStaticMesh(DressingMesh);
		Dressing->SetRelativeScale3D(FVector(DressingScale));
		if (DressingMaterial)
		{
			for (int32 MaterialIndex = 0; MaterialIndex < Dressing->GetNumMaterials(); ++MaterialIndex)
			{
				Dressing->SetMaterial(MaterialIndex, DressingMaterial);
			}
		}
		Dressing->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Dressing->SetCanEverAffectNavigation(false);
		Dressing->SetWorldLocationAndRotation(Ground.Location, FRotator(0.f, Stream.FRandRange(0.f, 360.f), 0.f));
		Dressing->RegisterComponent();
		Dressings.Add(Dressing);
	}
}

void AWDSlowZone::HideDressing()
{
	for (UStaticMeshComponent* Dressing : Dressings)
	{
		if (Dressing)
		{
			Dressing->SetVisibility(false);
		}
	}
}

void AWDSlowZone::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UWDSlowZoneSubsystem* Zones = GetWorld()->GetSubsystem<UWDSlowZoneSubsystem>())
	{
		Zones->Unregister(this);
	}

	Super::EndPlay(EndPlayReason);
}

void AWDSlowZone::OnRep_EndTime()
{
	ScheduleFadeOut();
}

void AWDSlowZone::ScheduleFadeOut()
{
	if (GetNetMode() == NM_DedicatedServer)
	{
		return;
	}
	const float Left = static_cast<float>(EndTime - GetServerTime());
	Decal->SetFadeOut(FMath::Max(Left - FadeOutTime, 0.f), FMath::Min(FadeOutTime, FMath::Max(Left, 0.01f)), false);
	// 장식은 끝나는 순간 걷는다. 액터는 끝난 뒤에도 잠시 남는다
	GetWorldTimerManager().SetTimer(DressingTimer, this, &ThisClass::HideDressing, FMath::Max(Left, 0.01f), false);
}

bool AWDSlowZone::Affects(const FVector& Location, FGenericTeamId Team) const
{
	if (EndTime <= 0.0 || GetServerTime() >= EndTime)
	{
		return false;
	}
	if (!bAffectsAllies && Team == FGenericTeamId(SourceTeam) && Team != FGenericTeamId::NoTeam)
	{
		return false;
	}
	const FVector Floor = GetActorLocation();
	const double Up = Location.Z - Floor.Z;
	return Up >= -MaxStepDown && Up <= Height && FVector::DistSquared2D(Location, Floor) <= FMath::Square(Radius);
}

double AWDSlowZone::GetServerTime() const
{
	const AGameStateBase* GameState = GetWorld()->GetGameState();
	return GameState ? GameState->GetServerWorldTimeSeconds() : GetWorld()->GetTimeSeconds();
}
