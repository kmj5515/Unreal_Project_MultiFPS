// Copyright Epic Games, Inc. All Rights Reserved.

#include "Weapon/WDRevealTrail.h"
#include "Character/WDCharacter.h"
#include "Components/CapsuleComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Net/UnrealNetwork.h"
#include "TimerManager.h"
#include "Weapon/WDLightning.h"
#include "MultiFPS.h"

namespace WDRevealTrail
{
	constexpr float GroundOffset = 6.f;
	// 계단 · 경사에서 흔적과 발 높이가 이만큼 달라도 밟은 것으로 본다
	constexpr float MaxHeightDifference = 100.f;
	constexpr float RevealCheckInterval = 0.1f;
	// 돌진 시간 동안 이보다 많이 남길 일은 없다
	constexpr int32 MaxPoints = 16;
}

AWDRevealTrail::AWDRevealTrail()
{
	PrimaryActorTick.bCanEverTick = false;
	bReplicates = true;
	SetCanBeDamaged(false);
	BoltClass = AWDLightningBolt::StaticClass();

	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
}

void AWDRevealTrail::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(AWDRevealTrail, Points);
}

void AWDRevealTrail::BeginPlay()
{
	Super::BeginPlay();

	StartTime = GetWorld()->GetTimeSeconds();
	if (HasAuthority())
	{
		SetLifeSpan(Duration);
	}
}

void AWDRevealTrail::Follow(AWDCharacter& InUser)
{
	User = &InUser;
	UserTeam = InUser.GetGenericTeamId().GetId();
	UE_LOGF(LogMultiFPS, Verbose, "%ls trail from %ls", *InUser.GetName(), *InUser.GetActorLocation().ToCompactString());
	GetWorldTimerManager().SetTimer(RecordTimer, this, &ThisClass::Record, RecordInterval, true);
	Record();
	GetWorldTimerManager().SetTimer(RevealTimer, this, &ThisClass::RevealSteppers, WDRevealTrail::RevealCheckInterval, true);
}

void AWDRevealTrail::Record()
{
	const AWDCharacter* Character = User.Get();
	if (!Character || Character->IsDead())
	{
		GetWorldTimerManager().ClearTimer(RecordTimer);
		return;
	}
	// 틱이 드물어도 끝 위치는 남겨 흔적이 최소 한 선이 되게 한다
	if (GetWorld()->GetTimeSeconds() - StartTime >= RecordTime || Points.Num() + 1 >= WDRevealTrail::MaxPoints)
	{
		GetWorldTimerManager().ClearTimer(RecordTimer);
	}
	// 공중에 떠 있어도 아래 바닥에 남긴다
	const FVector Feet = Character->GetActorLocation() - FVector(0.f, 0.f, Character->GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
	FVector Spot = Feet;
	FHitResult Ground;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(WDTrailGround), false, Character);
	if (GetWorld()->LineTraceSingleByChannel(Ground, Feet + FVector(0.f, 0.f, 30.f), Feet - FVector(0.f, 0.f, 300.f), ECC_Visibility, Params))
	{
		Spot = Ground.Location;
	}
	Points.Add(Spot + FVector(0.f, 0.f, WDRevealTrail::GroundOffset));
	OnRep_Points();
}

void AWDRevealTrail::RevealSteppers()
{
	if (Points.Num() < 2)
	{
		return;
	}
	for (TActorIterator<AWDCharacter> It(GetWorld()); It; ++It)
	{
		AWDCharacter* Enemy = *It;
		const FGenericTeamId Team = Enemy->GetGenericTeamId();
		if (Enemy->IsDead() || Team == FGenericTeamId::NoTeam || Team.GetId() == UserTeam)
		{
			continue;
		}
		const FVector Feet = Enemy->GetActorLocation() - FVector(0.f, 0.f, Enemy->GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
		for (int32 Index = 1; Index < Points.Num(); ++Index)
		{
			const FVector Closest = FMath::ClosestPointOnSegment(Feet, Points[Index - 1], Points[Index]);
			if (FVector::DistSquared2D(Closest, Feet) <= FMath::Square(Radius) && FMath::Abs(Closest.Z - Feet.Z) <= WDRevealTrail::MaxHeightDifference)
			{
				if (!Enemy->IsRevealed())
				{
					UE_LOGF(LogMultiFPS, Verbose, "%ls revealed %ls", *GetName(), *Enemy->GetName());
				}
				Enemy->Reveal(RevealDuration);
				break;
			}
		}
	}
}

void AWDRevealTrail::OnRep_Points()
{
	UpdateBolt();
}

void AWDRevealTrail::UpdateBolt()
{
	if (Points.Num() < 2 || GetNetMode() == NM_DedicatedServer)
	{
		return;
	}
	const float Left = Duration - static_cast<float>(GetWorld()->GetTimeSeconds() - StartTime);
	if (!IsValid(Bolt))
	{
		Bolt = AWDLightningBolt::SpawnLocal(GetWorld(), BoltClass, Points[0], FMath::Max(Left, 0.1f));
	}
	if (IsValid(Bolt))
	{
		Bolt->ClearPaths();
		Bolt->AddPath(TArray<FVector>(Points));
	}
}
