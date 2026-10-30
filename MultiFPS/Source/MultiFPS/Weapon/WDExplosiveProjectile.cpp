// Copyright Epic Games, Inc. All Rights Reserved.

#include "Weapon/WDExplosiveProjectile.h"
#include "Engine/World.h"
#include "MultiFPS.h"

void AWDExplosiveProjectile::Detonate()
{
	const FVector Origin = GetActorLocation();
	UE_LOGF(LogMultiFPS, Verbose, "%ls goes off at %ls", *GetName(), *Origin.ToCompactString());
	WDExplosion::ApplyDamage(GetWorld(), Origin, GetExplosionParams(), GetSourceAbilitySystem(), this, GetSourceTeam(), GetInstigator());
	MulticastDetonated(Origin);
	Retire();
}

void AWDExplosiveProjectile::PlayDetonationEffects(const FVector& Origin)
{
	Super::PlayDetonationEffects(Origin);

	// 물리 바디는 모든 머신에서 시뮬레이션되므로 각자 민다
	const FWDExplosionParams Params = GetExplosionParams();
	WDExplosion::PushPhysicsBodies(GetWorld(), Origin, Params, this);

	if (GetNetMode() != NM_DedicatedServer)
	{
		WDExplosion::ShakeLocalViews(GetWorld(), Origin, Params);
	}
}

FWDExplosionParams AWDExplosiveProjectile::GetExplosionParams() const
{
	FWDExplosionParams Params;
	Params.Damage = ExplosionDamage;
	Params.Radius = ExplosionRadius;
	Params.MinDamageFraction = MinDamageFraction;
	Params.bFriendlyFire = bFriendlyFire;
	Params.BlastSpeed = BlastSpeed;
	Params.BlastFullSpeedMass = BlastFullSpeedMass;
	Params.CharacterBlastSpeed = CharacterBlastSpeed;
	Params.ViewShakeRadiusScale = ViewShakeRadiusScale;
	return Params;
}
