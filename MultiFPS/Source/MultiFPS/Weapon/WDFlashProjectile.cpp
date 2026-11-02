// Copyright Epic Games, Inc. All Rights Reserved.

#include "Weapon/WDFlashProjectile.h"
#include "Character/WDCharacter.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Perception/AISense_Hearing.h"
#include "Weapon/WDLightning.h"

namespace WDFlash
{
	// 섬광을 이 코사인 안(시선에서 60°)으로 바라보면 완전히 실명한다
	constexpr float FullFacingCosine = 0.5f;
}

AWDFlashProjectile::AWDFlashProjectile()
{
	FuseTime = 2.f;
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
			continue;
		}

		const float Facing = FVector::DotProduct(Character->GetBaseAimRotation().Vector(), (Origin - Eye).GetSafeNormal());
		const float FacingFraction = FMath::GetMappedRangeValueClamped(FVector2f(-1.f, WDFlash::FullFacingCosine), FVector2f(LookingAwayFraction, 1.f), Facing);
		const float DistanceFraction = FMath::Lerp(1.f, MinDistanceFraction, Distance / FMath::Max(FlashRadius, 1.f));
		const float BlindTime = MaxBlindTime * FacingFraction * DistanceFraction;
		if (BlindTime >= MinBlindTime)
		{
			Character->Blind(BlindTime);
		}
	}

	if (NoiseRange > 0.f)
	{
		UAISense_Hearing::ReportNoiseEvent(GetWorld(), Origin, 1.f, GetInstigator() ? static_cast<AActor*>(GetInstigator()) : this, NoiseRange);
	}

	MulticastDetonated(Origin);
	Retire();
}

void AWDFlashProjectile::PlayDetonationEffects(const FVector& Origin)
{
	Super::PlayDetonationEffects(Origin);

	AWDLightningBolt* Bolt = LightningClass ? AWDLightningBolt::SpawnLocal(GetWorld(), LightningClass, Origin, 0.f) : nullptr;
	if (!Bolt)
	{
		return;
	}
	FCollisionQueryParams Params(SCENE_QUERY_STAT(WDFlashLightning), false, this);
	for (int32 Index = 0; Index < LightningBolts; ++Index)
	{
		const FVector End = Origin + FMath::VRand() * LightningReach;
		FHitResult Hit;
		Bolt->AddLine(Origin, GetWorld()->LineTraceSingleByChannel(Hit, Origin, End, ECC_Visibility, Params) ? Hit.Location : End);
	}
}
