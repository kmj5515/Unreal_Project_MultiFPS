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
	/** 범위 데칼이 바닥 위아래로 칠하는 깊이(cm). 원 안 계단 · 경사는 덮고 벽은 무릎 높이까지만. */
	constexpr float DecalHalfDepth = 80.f;
	// 끝난 뒤 제거가 복제되기 전 클라이언트가 먼저 끝을 판단하도록 조금 더 둔다
	constexpr float LingerAfterEnd = 1.f;
	// 코일끼리 끝이 벌어져 보이지 않게 조금 겹친다(비율)
	constexpr float RingOverlap = 0.06f;
	// 바닥에 박힌 듯 살짝 묻는다(cm)
	constexpr float RingSink = 4.f;
	// 코일마다 굵기 · 기울기를 조금씩 달리해 찍어낸 듯 보이지 않게
	constexpr float RingRollJitter = 8.f;
	/** 겹치는 반대 코일의 굵기(높이 · 폭) 비율. 바깥 코일 안에 들어가 둘이 한 덩어리로 보이게. */
	constexpr float InnerCoilScale = 0.8f;
	/** 말뚝이 땅에 박힌 깊이(cm)와 기울기 흔들림(도). */
	constexpr float PostSink = 6.f;
	constexpr float PostLeanJitter = 4.f;
	// 펼쳐지기 시작할 때 크기(최종 대비). 터진 통 크기쯤
	const FVector FoldedScale(0.03f, 0.25f, 0.25f);
	constexpr float UnfoldStep = 1.f / 60.f;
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

	// DecalSize는 반경(반쪽 크기). 깊이를 효과 높이만큼 두면 원 안의 벽이 사람 키 넘게 칠해지므로 바닥 높낮이만 덮는다
	Decal->DecalSize = FVector(FMath::Max(MaxStepDown, WDSlowZone::DecalHalfDepth), Radius, Radius);
	// 컴포넌트가 이미 등록돼 렌더 상태가 BP 기본 크기로 만들어졌다. 다시 만들지 않으면 그려진 원이 효과 반경보다 작다
	Decal->MarkRenderStateDirty();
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
	TArray<FTransform> Placements;
	TArray<FTransform> Posts;
	if (DressingLayout == EWDSlowZoneDressing::Rings)
	{
		GetRingDressing(Placements, Posts);
	}
	else
	{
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
			if (GetWorld()->LineTraceSingleByChannel(Ground, Above, Above - FVector(0.f, 0.f, Height + MaxStepDown), ECC_Visibility, Params))
			{
				Placements.Emplace(FRotator(0.f, Stream.FRandRange(0.f, 360.f), 0.f), Ground.Location, FVector(DressingScale));
			}
		}
	}

	for (const FTransform& Placement : Placements)
	{
		AddDressing(DressingMesh, DressingMaterial, Placement);
	}
	for (const FTransform& Post : Posts)
	{
		AddDressing(DressingPostMesh, DressingPostMaterial, Post);
	}

	if (DressingUnfoldTime > 0.f && !Dressings.IsEmpty())
	{
		UnfoldStartTime = GetWorld()->GetTimeSeconds();
		StepUnfold();
		GetWorldTimerManager().SetTimer(UnfoldTimer, this, &ThisClass::StepUnfold, WDSlowZone::UnfoldStep, true);
	}
}

void AWDSlowZone::AddDressing(UStaticMesh* Mesh, UMaterialInterface* Material, const FTransform& Placement)
{
	UStaticMeshComponent* Dressing = NewObject<UStaticMeshComponent>(this, *FString::Printf(TEXT("Dressing%d"), Dressings.Num()));
	Dressing->SetupAttachment(RootComponent);
	Dressing->SetStaticMesh(Mesh);
	if (Material)
	{
		for (int32 MaterialIndex = 0; MaterialIndex < Dressing->GetNumMaterials(); ++MaterialIndex)
		{
			Dressing->SetMaterial(MaterialIndex, Material);
		}
	}
	Dressing->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	// 범위 데칼이 코일 위에 칠해지면 철사가 바닥색에 묻힌다
	Dressing->SetReceivesDecals(false);
	Dressing->SetCanEverAffectNavigation(false);
	Dressing->SetWorldTransform(Placement);
	Dressing->RegisterComponent();
	Dressings.Add(Dressing);
	DressingTargets.Add(Placement);
}

void AWDSlowZone::GetRingDressing(TArray<FTransform>& OutPlacements, TArray<FTransform>& OutPosts) const
{
	// 메시 원점이 코일 한쪽 끝이고 +X로 뻗는다
	const float MeshLength = FMath::Max(DressingMesh->GetBoundingBox().Max.X, 1.f);
	const FVector Origin = GetActorLocation();
	FRandomStream Stream(FMath::RoundToInt(Origin.X) * 73856093 ^ FMath::RoundToInt(Origin.Y) * 19349663);
	FCollisionQueryParams Params(SCENE_QUERY_STAT(WDSlowZoneDressing), false, this);
	auto FindGround = [&](float Angle, float Distance, FVector& OutGround)
	{
		const FVector Above = Origin + FVector(FMath::Cos(Angle) * Distance, FMath::Sin(Angle) * Distance, Height * 0.5f);
		FHitResult Ground;
		if (!GetWorld()->LineTraceSingleByChannel(Ground, Above, Above - FVector(0.f, 0.f, Height + MaxStepDown), ECC_Visibility, Params))
		{
			return false;
		}
		OutGround = Ground.Location;
		return true;
	};

	// 말뚝은 밑면이 땅에 닿게 높이에 맞춰 키운다
	const FBox PostBounds = DressingPostMesh ? DressingPostMesh->GetBoundingBox() : FBox(ForceInit);
	const float PostScale = DressingPostMesh ? DressingPostHeight / FMath::Max(PostBounds.Max.X - PostBounds.Min.X, 1.f) : 0.f;

	for (int32 RingIndex = 0; RingIndex < DressingRings.Num(); ++RingIndex)
	{
		const float Fraction = DressingRings[RingIndex];
		const float RingRadius = Radius * FMath::Clamp(Fraction, 0.05f, 1.f);
		const int32 Segments = FMath::Max(3, FMath::CeilToInt(UE_TWO_PI * RingRadius / (MeshLength * DressingScale)));
		const float Step = UE_TWO_PI / Segments;
		const float Phase = Stream.FRandRange(0.f, Step);
		for (int32 Index = 0; Index < Segments; ++Index)
		{
			// 고리를 이루는 현 하나: 양 끝 땅에 맞춰 경사를 따른다(한쪽이 허공이면 다른 쪽 높이로)
			FVector Start, End;
			const bool bStart = FindGround(Phase + Index * Step, RingRadius, Start);
			const bool bEnd = FindGround(Phase + (Index + 1) * Step, RingRadius, End);
			if (!bStart && !bEnd)
			{
				continue;
			}
			if (!bStart)
			{
				Start = Origin + FVector(FMath::Cos(Phase + Index * Step) * RingRadius, FMath::Sin(Phase + Index * Step) * RingRadius, End.Z - Origin.Z);
			}
			if (!bEnd)
			{
				End = Origin + FVector(FMath::Cos(Phase + (Index + 1) * Step) * RingRadius, FMath::Sin(Phase + (Index + 1) * Step) * RingRadius, Start.Z - Origin.Z);
			}
			if (RingIndex == 0 && DressingPostMesh && bStart)
			{
				// +X를 위로 세우고, 아무 쪽으로나 조금 기운다
				const FQuat Upright = FRotator(0.f, Stream.FRandRange(0.f, 360.f), 0.f).Quaternion() * FRotator(90.f - Stream.FRandRange(0.f, WDSlowZone::PostLeanJitter), 0.f, 0.f).Quaternion();
				const FVector Bottom = Upright.RotateVector(FVector(PostBounds.Min.X * PostScale, 0.f, 0.f));
				OutPosts.Emplace(Upright, Start - Bottom - FVector(0.f, 0.f, WDSlowZone::PostSink), FVector(PostScale));
			}
			const FVector Chord = End - Start;
			const float Length = Chord.Size() * (1.f + WDSlowZone::RingOverlap);
			FRotator Rotation = Chord.Rotation();
			Rotation.Roll = Stream.FRandRange(-WDSlowZone::RingRollJitter, WDSlowZone::RingRollJitter);
			const FVector Scale(Length / MeshLength, DressingScale * Stream.FRandRange(0.9f, 1.1f), DressingScale * Stream.FRandRange(0.85f, 1.1f));
			const FVector Location = Start - Chord.GetSafeNormal() * (Chord.Size() * WDSlowZone::RingOverlap * 0.5f) - FVector(0.f, 0.f, WDSlowZone::RingSink);
			OutPlacements.Emplace(Rotation, Location, Scale);
			if (bDressingDoubleCoil)
			{
				// 끝에서 시작 쪽으로 놓으면 감긴 방향이 거울처럼 뒤집혀 철사가 엇갈린다. 굴림은 원점(밑면) 기준이라 뒤집지 않는다
				FRotator Reverse = (-Chord).Rotation();
				Reverse.Roll = -Rotation.Roll;
				const FVector ReverseLocation = End + Chord.GetSafeNormal() * (Chord.Size() * WDSlowZone::RingOverlap * 0.5f) - FVector(0.f, 0.f, WDSlowZone::RingSink);
				OutPlacements.Emplace(Reverse, ReverseLocation, FVector(Scale.X, Scale.Y * WDSlowZone::InnerCoilScale, Scale.Z * WDSlowZone::InnerCoilScale));
			}
		}
	}
}

void AWDSlowZone::StepUnfold()
{
	const float Alpha = DressingUnfoldTime > 0.f ? FMath::Clamp(static_cast<float>(GetWorld()->GetTimeSeconds() - UnfoldStartTime) / DressingUnfoldTime, 0.f, 1.f) : 1.f;
	// 빨리 튀어나와 끝에서 멈춘다
	const float Eased = 1.f - FMath::Square(1.f - Alpha);
	const FVector Center = GetActorLocation();
	for (int32 Index = 0; Index < Dressings.Num() && Index < DressingTargets.Num(); ++Index)
	{
		if (UStaticMeshComponent* Dressing = Dressings[Index])
		{
			const FTransform& Target = DressingTargets[Index];
			Dressing->SetWorldTransform(FTransform(Target.GetRotation(), FMath::Lerp(Center, Target.GetLocation(), Eased),
				FMath::Lerp(Target.GetScale3D() * WDSlowZone::FoldedScale, Target.GetScale3D(), Eased)));
		}
	}
	if (Alpha >= 1.f)
	{
		GetWorldTimerManager().ClearTimer(UnfoldTimer);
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
