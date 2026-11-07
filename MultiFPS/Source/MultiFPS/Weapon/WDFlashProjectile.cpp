// Copyright Epic Games, Inc. All Rights Reserved.

#include "Weapon/WDFlashProjectile.h"
#include "Character/WDCharacter.h"
#include "Weapon/WDFlashBurst.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Perception/AISense_Hearing.h"
#include "MultiFPS.h"

namespace WDFlash
{
	// 섬광을 이 코사인 안(시선에서 60°)으로 바라보면 완전히 실명한다
	constexpr float FullFacingCosine = 0.5f;
}

AWDFlashProjectile::AWDFlashProjectile()
{
	FuseTime = 2.f;
	BurstClass = AWDFlashBurst::StaticClass();
}

void AWDFlashProjectile::PlayDetonationEffects(const FVector& Origin)
{
	Super::PlayDetonationEffects(Origin);
	if (GetNetMode() == NM_DedicatedServer || !BurstClass)
	{
		return;
	}
	// 바닥에 놓인 탄에서 띄워 빛이 땅에 반쯤 묻히지 않게
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	if (AWDFlashBurst* Burst = GetWorld()->SpawnActor<AWDFlashBurst>(BurstClass, Origin + FVector(0.f, 0.f, 25.f), FRotator::ZeroRotator, Params))
	{
		Burst->Init(FlareMaterial);
	}
}

void AWDFlashProjectile::Detonate()
{
	const FVector Origin = GetActorLocation();
	FCollisionQueryParams CoverParams(SCENE_QUERY_STAT(WDFlashCover), false, this);
	const FCollisionObjectQueryParams WorldOnly(FCollisionObjectQueryParams::InitType::AllStaticObjects);

	for (TActorIterator<AWDCharacter> It(GetWorld()); It; ++It)
	{
		AWDCharacter* Character = *It;
		if (Character->IsDead())
		{
			continue;
		}
		const FVector Eye = Character->GetPawnViewLocation();
		const float Distance = FVector::Dist(Eye, Origin);
		if (Distance > FlashRadius || GetWorld()->LineTraceTestByObjectType(Origin, Eye, WorldOnly, CoverParams))
		{
			UE_LOGF(LogMultiFPS, Verbose, "Flash at %ls misses %ls (%.0f cm, covered %d)", *Origin.ToCompactString(), *Character->GetName(), Distance, Distance <= FlashRadius);
			continue;
		}

		const float Facing = FVector::DotProduct(Character->GetBaseAimRotation().Vector(), (Origin - Eye).GetSafeNormal());
		const float FacingFraction = FMath::GetMappedRangeValueClamped(FVector2f(-1.f, WDFlash::FullFacingCosine), FVector2f(LookingAwayFraction, 1.f), Facing);
		const float DistanceFraction = FMath::Lerp(1.f, MinDistanceFraction, Distance / FMath::Max(FlashRadius, 1.f));
		const float BlindTime = MaxBlindTime * FacingFraction * DistanceFraction;
		if (BlindTime >= MinBlindTime)
		{
			Character->Blind(BlindTime, FacingFraction, Origin);
		}
		else
		{
			UE_LOGF(LogMultiFPS, Verbose, "Flash too weak for %ls (%.2f s)", *Character->GetName(), BlindTime);
		}
	}

	if (NoiseRange > 0.f)
	{
		UAISense_Hearing::ReportNoiseEvent(GetWorld(), Origin, 1.f, GetInstigator() ? static_cast<AActor*>(GetInstigator()) : this, NoiseRange);
	}

	MulticastDetonated(Origin);
	Retire();
}
