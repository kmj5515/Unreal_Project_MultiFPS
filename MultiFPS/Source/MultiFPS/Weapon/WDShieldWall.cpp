// Copyright Epic Games, Inc. All Rights Reserved.

#include "Weapon/WDShieldWall.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/CollisionProfile.h"
#include "Engine/DamageEvents.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/GameStateBase.h"
#include "Kismet/GameplayStatics.h"
#include "Particles/ParticleSystem.h"
#include "Sound/SoundBase.h"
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
	DOREPLIFETIME(AWDShieldWall, SegmentDamage);
}

void AWDShieldWall::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);

	const int32 Count = FMath::Clamp(Segments, 1, 32);
	// 에디터에서 블루프린트를 다시 컴파일하면 만들어 둔 칸이 사라진 채 배열만 남는다
	const bool bStale = SegmentMeshes.ContainsByPredicate([](const UStaticMeshComponent* Segment) { return !IsValid(Segment); });
	if (SegmentMeshes.Num() != Count || bStale)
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
	BuildShards();
	BuildSegmentLooks();
}

void AWDShieldWall::BuildSegmentLooks()
{
	for (UStaticMeshComponent* Part : LookMeshes)
	{
		if (Part)
		{
			Part->DestroyComponent();
		}
	}
	for (UStaticMeshComponent* Part : BaseDressings)
	{
		if (Part)
		{
			Part->DestroyComponent();
		}
	}
	LookMeshes.Reset();
	BaseDressings.Reset();

	const auto MakePart = [this](const TCHAR* Prefix, int32 Index, UStaticMesh* PartMesh)
	{
		UStaticMeshComponent* Part = NewObject<UStaticMeshComponent>(this, *FString::Printf(TEXT("%s%d"), Prefix, Index));
		Part->SetupAttachment(RootComponent);
		Part->SetStaticMesh(PartMesh);
		Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Part->SetCanEverAffectNavigation(false);
		Part->RegisterComponent();
		return Part;
	};

	const int32 Count = SegmentMeshes.Num();
	const float Width = Size.Y / FMath::Max(Count, 1);
	for (int32 Index = 0; Index < Count; ++Index)
	{
		// 상자는 충돌과 판정만 맡는다. 숨겨도 충돌은 남는다
		SegmentMeshes[Index]->SetVisibility(!SegmentLookMesh);
		if (SegmentLookMesh)
		{
			UStaticMeshComponent* Look = MakePart(TEXT("Look"), Index, SegmentLookMesh);
			Look->SetMaterial(0, Mesh->GetMaterial(0));
			LookMeshes.Add(Look);
		}
		if (BaseDressingMesh)
		{
			// 가장 긴 수평 축을 벽 폭(Y)에 맞춘다
			const FBox Bounds = BaseDressingMesh->GetBoundingBox();
			const FVector Extent = Bounds.GetSize();
			const bool bAlongX = Extent.X > Extent.Y;
			const float Length = FMath::Max(bAlongX ? Extent.X : Extent.Y, 1.f);
			const float Depth = bAlongX ? Extent.Y : Extent.X;
			const float Scale = Width / Length;
			const FRotator Turn(0.f, bAlongX ? 90.f : 0.f, 0.f);
			const FVector Center = Turn.RotateVector(Bounds.GetCenter()) * Scale;
			const float CenterY = (Index + 0.5f) * Width - Size.Y * 0.5f;
			for (const float Side : { 1.f, -1.f })
			{
				UStaticMeshComponent* Dressing = MakePart(Side > 0.f ? TEXT("BaseFront") : TEXT("BaseBack"), Index, BaseDressingMesh);
				Dressing->SetRelativeRotation(Turn);
				Dressing->SetRelativeScale3D(FVector(Scale));
				Dressing->SetRelativeLocation(FVector(Side * (Size.X + Depth * Scale) * 0.5f - Center.X, CenterY - Center.Y, -Bounds.Min.Z * Scale));
				BaseDressings.Add(Dressing);
			}
		}
	}
	ApplyHeight(GetHeightAlpha());
}

void AWDShieldWall::ForEachSegmentPart(int32 Index, TFunctionRef<void(UStaticMeshComponent&)> Visit) const
{
	if (SegmentMeshes.IsValidIndex(Index))
	{
		Visit(*SegmentMeshes[Index]);
	}
	if (LookMeshes.IsValidIndex(Index))
	{
		Visit(*LookMeshes[Index]);
	}
	for (int32 Side = 0; Side < 2; ++Side)
	{
		if (BaseDressings.IsValidIndex(Index * 2 + Side))
		{
			Visit(*BaseDressings[Index * 2 + Side]);
		}
	}
	for (int32 ShardIndex = 0; ShardIndex < Shards.Num() && ShardIndex < ShardMeshes.Num(); ++ShardIndex)
	{
		if (Shards[ShardIndex].Segment == Index)
		{
			Visit(*ShardMeshes[ShardIndex]);
		}
	}
}

void AWDShieldWall::BuildShards()
{
	for (UStaticMeshComponent* Shard : ShardMeshes)
	{
		if (Shard)
		{
			Shard->DestroyComponent();
		}
	}
	ShardMeshes.Reset();
	Shards.Reset();
	if (!ShardMesh)
	{
		return;
	}

	const int32 Count = SegmentMeshes.Num();
	const float Width = Size.Y / FMath::Max(Count, 1);
	// 벽마다 모양이 달라지게 위치를 섞되, 복제된 같은 위치면 머신마다 같다
	const FVector Origin = GetActorLocation();
	const int32 WallSeed = FMath::RoundToInt(Origin.X) * 73856093 ^ FMath::RoundToInt(Origin.Y) * 19349663 ^ FMath::RoundToInt(Origin.Z) * 83492791;
	for (int32 Segment = 0; Segment < Count; ++Segment)
	{
		FRandomStream Stream(WallSeed + Segment * 7919);
		const float CenterY = (Segment + 0.5f) * Width - Size.Y * 0.5f;
		for (int32 Index = 0; Index < TopShards + BaseShards; ++Index)
		{
			const bool bTop = Index < TopShards;
			FShard Shard;
			Shard.Segment = Segment;
			Shard.bTop = bTop;
			const float Height = bTop ? Stream.FRandRange(TopShardHeight.X, TopShardHeight.Y) : Stream.FRandRange(BaseShardHeight.X, BaseShardHeight.Y);
			const float Thickness = Stream.FRandRange(ShardThickness.X, ShardThickness.Y);
			Shard.Scale = FVector(Thickness, Thickness, Height / 100.f);
			const FQuat Yaw(FVector::UpVector, Stream.FRandRange(0.f, 2.f * PI));
			FQuat Lean;
			if (bTop)
			{
				// 위 가장자리에서 조금 박힌 채 아무 쪽으로나 살짝 기운다
				Shard.Location = FVector(Stream.FRandRange(-0.3f, 0.3f) * Size.X, CenterY + Stream.FRandRange(-0.45f, 0.45f) * Width, Size.Z - 15.f);
				Lean = FQuat(FVector::XAxisVector, FMath::DegreesToRadians(Stream.FRandRange(-25.f, 25.f)))
					* FQuat(FVector::YAxisVector, FMath::DegreesToRadians(Stream.FRandRange(-15.f, 15.f)));
			}
			else
			{
				// 밑동은 앞뒤 면에 번갈아, 벽 바깥으로 눕는다
				const float Side = Index % 2 == 0 ? 1.f : -1.f;
				Shard.Location = FVector(Side * Size.X * 0.4f, CenterY + Stream.FRandRange(-0.45f, 0.45f) * Width, -5.f);
				Lean = FQuat(FVector::YAxisVector, Side * FMath::DegreesToRadians(Stream.FRandRange(25.f, 50.f)));
			}

			UStaticMeshComponent* ShardComponent = NewObject<UStaticMeshComponent>(this, *FString::Printf(TEXT("Shard%d_%d"), Segment, Index));
			ShardComponent->SetupAttachment(RootComponent);
			ShardComponent->SetStaticMesh(ShardMesh);
			ShardComponent->SetMaterial(0, Mesh->GetMaterial(0));
			ShardComponent->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			ShardComponent->SetCanEverAffectNavigation(false);
			ShardComponent->SetRelativeRotation(Lean * Yaw);
			ShardComponent->RegisterComponent();
			ShardMeshes.Add(ShardComponent);
			Shards.Add(Shard);
		}
	}
	ApplyHeight(GetHeightAlpha());
}

void AWDShieldWall::BeginPlay()
{
	Super::BeginPlay();

	SetCanBeDamaged(SegmentHealth > 0.f);
	SegmentHealthLeft.Init(SegmentHealth, SegmentMeshes.Num());
	OnRep_BrokenSegments();
	bShowBreakEffects = true;
	if (HasAuthority())
	{
		StartTime = GetServerTime();
		SegmentDamage.Init(0, SegmentMeshes.Num());
	}
	OnRep_SegmentDamage();
	UpdateMotion();
	if (RiseSound && GetServerTime() - StartTime < RiseTime + 0.2)
	{
		// 미리보기는 스폰 직후 SetPreview로 정해지므로 한 틱 뒤에 본다
		GetWorldTimerManager().SetTimerForNextTick(FTimerDelegate::CreateWeakLambda(this, [this]()
		{
			if (!bPreview)
			{
				UGameplayStatics::PlaySoundAtLocation(this, RiseSound, GetActorLocation());
			}
		}));
	}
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
	// 보이는 메시는 상자를 그대로 채운다
	if (SegmentLookMesh)
	{
		const FBox Bounds = SegmentLookMesh->GetBoundingBox();
		const FVector Scale = FVector(Size.X, Width, Height) / Bounds.GetSize().ComponentMax(FVector(1.f));
		for (int32 Index = 0; Index < LookMeshes.Num(); ++Index)
		{
			const FVector BoxCenter(0.f, (Index + 0.5f) * Width - Size.Y * 0.5f, Height * 0.5f);
			LookMeshes[Index]->SetRelativeScale3D(Scale);
			LookMeshes[Index]->SetRelativeLocation(BoxCenter - Bounds.GetCenter() * Scale);
		}
	}

	// 위 조각은 꼭대기를 따라 오르고, 모든 조각이 높이에 맞춰 자란다
	const float Grow = FMath::Max(Alpha, 0.01f);
	for (int32 Index = 0; Index < Shards.Num() && Index < ShardMeshes.Num(); ++Index)
	{
		const FShard& Shard = Shards[Index];
		FVector Location = Shard.Location;
		if (Shard.bTop)
		{
			Location.Z = Height - (Size.Z - Shard.Location.Z);
		}
		ShardMeshes[Index]->SetRelativeLocation(Location);
		ShardMeshes[Index]->SetRelativeScale3D(Shard.Scale * Grow);
	}
}

void AWDShieldWall::SetPreview(UMaterialInterface* Material)
{
	bPreview = true;
	SetActorTickEnabled(false);
	ApplyHeight(1.f);
	SetActorEnableCollision(false);
	SetCanBeDamaged(false);
	TArray<UStaticMeshComponent*> Parts(SegmentMeshes);
	Parts.Append(ShardMeshes);
	Parts.Append(LookMeshes);
	Parts.Append(BaseDressings);
	for (UStaticMeshComponent* Part : Parts)
	{
		Part->SetCastShadow(false);
		// 칸 모양 · 모래주머니는 재질 칸이 여럿이라 0번만 바꾸면 틀 · 관측창이 진짜 재질로 남는다
		for (int32 Index = 0; Material && Index < Part->GetNumMaterials(); ++Index)
		{
			Part->SetMaterial(Index, Material);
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
	if (SegmentDamage.IsValidIndex(Index))
	{
		SegmentDamage[Index] = static_cast<uint8>(FMath::RoundToInt(255.f * FMath::Clamp(1.f - SegmentHealthLeft[Index] / SegmentHealth, 0.f, 1.f)));
		OnRep_SegmentDamage();
	}
	if (SegmentHealthLeft[Index] <= 0.f)
	{
		BrokenSegments |= 1 << Index;
		OnRep_BrokenSegments();
		if (BrokenSegments == static_cast<int32>((1ull << SegmentMeshes.Num()) - 1))
		{
			// 바로 없애면 클라이언트가 마지막 칸이 깨지는 걸 못 받는다. 충돌은 이미 다 꺼졌다
			SetLifeSpan(0.5f);
		}
	}
	return DamageAmount;
}

void AWDShieldWall::OnRep_BrokenSegments()
{
	for (int32 Index = 0; Index < SegmentMeshes.Num(); ++Index)
	{
		const int32 Bit = 1 << Index;
		if (!(BrokenSegments & Bit))
		{
			continue;
		}
		ForEachSegmentPart(Index, [](UStaticMeshComponent& Part) { Part.SetVisibility(false); });
		SegmentMeshes[Index]->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		if (bShowBreakEffects && !(ShownBrokenSegments & Bit) && GetNetMode() != NM_DedicatedServer)
		{
			const FVector Center = SegmentMeshes[Index]->GetComponentLocation();
			if (BreakEffect)
			{
				const FVector Extent = SegmentMeshes[Index]->GetComponentScale();
				UGameplayStatics::SpawnEmitterAtLocation(this, BreakEffect, Center, GetActorRotation(), FVector(FMath::Max(Extent.Y, Extent.Z)));
			}
			if (BreakSound)
			{
				UGameplayStatics::PlaySoundAtLocation(this, BreakSound, Center);
			}
		}
	}
	ShownBrokenSegments = BrokenSegments;
}

void AWDShieldWall::OnRep_SegmentDamage()
{
	for (int32 Index = 0; Index < SegmentDamage.Num(); ++Index)
	{
		SetSegmentDamageParameter(Index, SegmentDamage[Index] / 255.f);
	}
}

void AWDShieldWall::SetSegmentDamageParameter(int32 Segment, float Damage)
{
	ForEachSegmentPart(Segment, [Damage](UStaticMeshComponent& Part) { Part.SetCustomPrimitiveDataFloat(0, Damage); });
}
