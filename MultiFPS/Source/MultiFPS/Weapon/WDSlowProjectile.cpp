// Copyright Epic Games, Inc. All Rights Reserved.

#include "Weapon/WDSlowProjectile.h"
#include "Engine/World.h"
#include "MultiFPS.h"
#include "Weapon/WDSlowZone.h"

AWDSlowProjectile::AWDSlowProjectile()
{
	bDetonateOnImpact = true;
	// 아무 데도 안 닿고 떨어지는 경우의 상한
	FuseTime = 5.f;
	ZoneClass = AWDSlowZone::StaticClass();
}

void AWDSlowProjectile::Detonate()
{
	const FVector Origin = GetActorLocation();
	FVector Floor = Origin;
	FHitResult Hit;
	const FCollisionQueryParams Params(SCENE_QUERY_STAT(WDSlowFloor), false, this);
	if (GetWorld()->LineTraceSingleByObjectType(Hit, Origin, Origin - FVector(0.f, 0.f, MaxFloorDistance), FCollisionObjectQueryParams(ECC_WorldStatic), Params))
	{
		Floor = Hit.ImpactPoint;
	}

	if (ZoneClass)
	{
		if (AWDSlowZone* Zone = GetWorld()->SpawnActorDeferred<AWDSlowZone>(ZoneClass, FTransform(Floor), GetOwner(), GetInstigator(), ESpawnActorCollisionHandlingMethod::AlwaysSpawn))
		{
			Zone->SetSourceTeam(GetSourceTeam());
			Zone->FinishSpawning(FTransform(Floor));
			UE_LOG(LogMultiFPS, Verbose, TEXT("%ls slow zone at %ls"), *GetName(), *Floor.ToCompactString());
		}
	}

	MulticastDetonated(Origin);
	Retire();
}
