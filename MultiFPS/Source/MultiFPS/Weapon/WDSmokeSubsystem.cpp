// Copyright Epic Games, Inc. All Rights Reserved.

#include "Weapon/WDSmokeSubsystem.h"
#include "Weapon/WDSmokeProjectile.h"

void UWDSmokeSubsystem::Register(AWDSmokeProjectile* Smoke)
{
	Clouds.AddUnique(Smoke);
}

void UWDSmokeSubsystem::Unregister(AWDSmokeProjectile* Smoke)
{
	Clouds.RemoveAll([Smoke](const TWeakObjectPtr<AWDSmokeProjectile>& Cloud) { return !Cloud.IsValid() || Cloud.Get() == Smoke; });
}

AWDSmokeProjectile* UWDSmokeSubsystem::FindCloud(const FVector& Location, const APlayerState* Source) const
{
	for (const TWeakObjectPtr<AWDSmokeProjectile>& Cloud : Clouds)
	{
		AWDSmokeProjectile* Smoke = Cloud.Get();
		const float Radius = Smoke ? Smoke->GetCloudRadius() : 0.f;
		if (Radius > 0.f && (!Source || Smoke->GetSourcePlayer() == Source) && FVector::DistSquared(Location, Smoke->GetCloudCentre()) < FMath::Square(Radius))
		{
			return Smoke;
		}
	}
	return nullptr;
}

bool UWDSmokeSubsystem::BlocksSight(const FVector& From, const FVector& To) const
{
	for (const TWeakObjectPtr<AWDSmokeProjectile>& Cloud : Clouds)
	{
		const AWDSmokeProjectile* Smoke = Cloud.Get();
		const float Radius = Smoke ? Smoke->GetCloudRadius() : 0.f;
		if (Radius > 0.f)
		{
			const FVector Centre = Smoke->GetCloudCentre();
			if (FVector::DistSquared(FMath::ClosestPointOnSegment(Centre, From, To), Centre) < FMath::Square(Radius))
			{
				return true;
			}
		}
	}
	return false;
}
