// Copyright Epic Games, Inc. All Rights Reserved.

#include "Weapon/WDExplosion.h"
#include "AbilitySystem/WDDamageEffect.h"
#include "AbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"
#include "Character/WDCharacter.h"
#include "Character/WDFirstPersonAnimComponent.h"
#include "Components/PrimitiveComponent.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Perception/AISense_Hearing.h"
#include "Vehicle/WDVehicleHealthComponent.h"
#include "MultiFPS.h"

namespace WDExplosion
{
	/** Something this close to the target along the line is what the target stands on or against. */
	constexpr float CoverTolerance = 30.f;

	/** Characters are thrown at least this much upward share of the knockback, so the blast lifts them off the ground. */
	constexpr float CharacterBlastMinLift = 0.35f;

	/** Whether cover stands between Origin and Point on Target, Distance away. */
	bool IsBlastBlocked(const UWorld* World, const FVector& Origin, const FVector& Point, float Distance, const AActor* Target, const AActor* Causer)
	{
		FCollisionQueryParams CoverParams(SCENE_QUERY_STAT(WDExplosionCover), false, Causer);
		CoverParams.AddIgnoredActor(Target);
		FCollisionObjectQueryParams Cover(FCollisionObjectQueryParams::InitType::AllStaticObjects);
		Cover.AddObjectTypesToQuery(ECC_Destructible);
		// The ground under something standing on it is not cover: only a hit well short of it counts
		FHitResult CoverHit;
		return World->LineTraceSingleByObjectType(CoverHit, Origin, Point, Cover, CoverParams) && CoverHit.Distance < Distance - CoverTolerance;
	}

	void KnockBackCharacters(UWorld* World, const FVector& Origin, const FWDExplosionParams& Params, const AActor* IgnoredActor, TArrayView<const AActor* const> UnpushedCharacters)
	{
		if (Params.CharacterBlastSpeed <= 0.f)
		{
			return;
		}

		TArray<FOverlapResult> Overlaps;
		const FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(WDExplosionKnockBack), false, IgnoredActor);
		World->OverlapMultiByObjectType(Overlaps, Origin, FQuat::Identity, FCollisionObjectQueryParams(ECC_Pawn), FCollisionShape::MakeSphere(Params.Radius), QueryParams);

		TSet<const AWDCharacter*> Pushed;
		for (const FOverlapResult& Overlap : Overlaps)
		{
			AWDCharacter* Character = Cast<AWDCharacter>(Overlap.GetActor());
			// The server moves everyone; a client predicts only its own character
			if (!Character || Pushed.Contains(Character) || Character->IsDead() || Character->IsSeated() || UnpushedCharacters.Contains(Character)
				|| !(Character->HasAuthority() || Character->IsLocallyControlled()))
			{
				continue;
			}
			Pushed.Add(Character);

			const FVector Center = Character->GetActorLocation();
			const float Distance = FVector::Dist(Origin, Center);
			const float Strength = 1.f - Distance / FMath::Max(Params.Radius, 1.f);
			if (Strength <= 0.f || IsBlastBlocked(World, Origin, Center, Distance, Character, IgnoredActor))
			{
				continue;
			}

			FVector Direction = Distance > KINDA_SMALL_NUMBER ? (Center - Origin) / Distance : FVector::UpVector;
			Direction.Z = FMath::Max(Direction.Z, CharacterBlastMinLift);
			Character->LaunchCharacter(Direction.GetSafeNormal() * Params.CharacterBlastSpeed * Strength, false, false);
			UE_LOGF(LogMultiFPS, Verbose, "Explosion knocked back %ls at %.0f cm/s", *Character->GetName(), Params.CharacterBlastSpeed * Strength);
		}
	}
}

void WDExplosion::ApplyDamage(UWorld* World, const FVector& Origin, const FWDExplosionParams& Params, UAbilitySystemComponent* Source, AActor* Causer,
	FGenericTeamId SourceTeam, const AActor* AlwaysDamaged, TArrayView<const AActor* const> IgnoredActors)
{
	if (!World || !Source)
	{
		return;
	}

	if (Params.NoiseRange > 0.f)
	{
		AActor* NoiseInstigator = Causer && Causer->GetInstigator() ? Causer->GetInstigator() : Causer;
		UAISense_Hearing::ReportNoiseEvent(World, Origin, 1.f, NoiseInstigator, Params.NoiseRange);
	}

	FCollisionObjectQueryParams Objects;
	Objects.AddObjectTypesToQuery(ECC_Pawn);
	Objects.AddObjectTypesToQuery(ECC_Vehicle);
	Objects.AddObjectTypesToQuery(ECC_PhysicsBody);
	Objects.AddObjectTypesToQuery(ECC_Destructible);

	FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(WDExplosion), false, Causer);
	for (const AActor* IgnoredActor : IgnoredActors)
	{
		QueryParams.AddIgnoredActor(IgnoredActor);
	}

	TArray<FOverlapResult> Overlaps;
	World->OverlapMultiByObjectType(Overlaps, Origin, FQuat::Identity, Objects, FCollisionShape::MakeSphere(Params.Radius), QueryParams);
	UE_LOGF(LogMultiFPS, Verbose, "Explosion (%ls) at %ls reaches %d bodies", *GetNameSafe(Causer), *Origin.ToCompactString(), Overlaps.Num());

	TSet<const AActor*> Damaged;
	for (const FOverlapResult& Overlap : Overlaps)
	{
		AActor* Target = Overlap.GetActor();
		if (!Target || Damaged.Contains(Target))
		{
			continue;
		}

		const AWDCharacter* TargetCharacter = Cast<AWDCharacter>(Target);
		if (TargetCharacter && TargetCharacter->IsDead())
		{
			continue;
		}

		UAbilitySystemComponent* TargetAbilitySystem = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Target);
		if (!TargetAbilitySystem)
		{
			continue;
		}

		if (!Params.bFriendlyFire && Target != AlwaysDamaged && SourceTeam != FGenericTeamId::NoTeam
			&& SourceTeam == FGenericTeamId::GetTeamIdentifier(Target))
		{
			continue;
		}

		FVector ClosestPoint;
		float Distance = Overlap.GetComponent()->GetClosestPointOnCollision(Origin, ClosestPoint);
		if (Distance < 0.f)
		{
			// The middle of what was overlapped, not the actor's origin, which may sit on the ground
			ClosestPoint = Overlap.GetComponent()->Bounds.Origin;
			Distance = FVector::Dist(Origin, ClosestPoint);
		}

		// Cover blocks the blast, including what is left of a destructible wall
		if (WDExplosion::IsBlastBlocked(World, Origin, ClosestPoint, Distance, Target, Causer))
		{
			continue;
		}

		Damaged.Add(Target);

		const float Falloff = FMath::Clamp(Distance / FMath::Max(Params.Radius, 1.f), 0.f, 1.f);
		const float VehicleScale = Target->FindComponentByClass<UWDVehicleHealthComponent>() ? Params.VehicleDamageScale : 1.f;
		const float Damage = Params.Damage * FMath::Lerp(1.f, Params.MinDamageFraction, Falloff) * VehicleScale;

		// Source's owner (a PlayerState for players) is the instigator, for the kill credit; the causer is where bodies fall away from
		FGameplayEffectContextHandle Context = Source->MakeEffectContext();
		Context.AddInstigator(Source->GetOwnerActor(), Causer);
		Context.AddOrigin(Origin);

		FGameplayEffectSpecHandle Spec = Source->MakeOutgoingSpec(UWDGameplayEffect_Damage::StaticClass(), 1.f, Context);
		Spec.Data->SetSetByCallerMagnitude(UWDGameplayEffect_Damage::DamageDataName, -Damage);
		Source->ApplyGameplayEffectSpecToTarget(*Spec.Data, TargetAbilitySystem);

		UE_LOGF(LogMultiFPS, Verbose, "%ls's explosion (%ls) hit %ls for %.0f", *GetNameSafe(Source->GetOwnerActor()), *GetNameSafe(Causer), *Target->GetName(), Damage);
	}
}

void WDExplosion::PushPhysicsBodies(UWorld* World, const FVector& Origin, const FWDExplosionParams& Params, const AActor* IgnoredActor,
	TArrayView<const AActor* const> UnpushedCharacters)
{
	if (!World)
	{
		return;
	}

	FCollisionObjectQueryParams Objects;
	Objects.AddObjectTypesToQuery(ECC_PhysicsBody);
	Objects.AddObjectTypesToQuery(ECC_Vehicle);
	Objects.AddObjectTypesToQuery(ECC_WorldDynamic);
	Objects.AddObjectTypesToQuery(ECC_Destructible);

	TArray<FOverlapResult> Overlaps;
	const FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(WDExplosionBlast), false, IgnoredActor);
	World->OverlapMultiByObjectType(Overlaps, Origin, FQuat::Identity, Objects, FCollisionShape::MakeSphere(Params.Radius), QueryParams);

	TSet<const UPrimitiveComponent*> Pushed;
	for (const FOverlapResult& Overlap : Overlaps)
	{
		UPrimitiveComponent* Component = Overlap.GetComponent();
		if (!Component || !Component->IsSimulatingPhysics() || Pushed.Contains(Component))
		{
			continue;
		}
		Pushed.Add(Component);

		const float MassScale = FMath::Min(Params.BlastFullSpeedMass / FMath::Max(Component->GetMass(), 1.f), 1.f);
		Component->AddRadialImpulse(Origin, Params.Radius, Params.BlastSpeed * MassScale, RIF_Linear, true);
	}

	WDExplosion::KnockBackCharacters(World, Origin, Params, IgnoredActor, UnpushedCharacters);
}

void WDExplosion::ShakeLocalViews(UWorld* World, const FVector& Origin, const FWDExplosionParams& Params)
{
	const float ShakeRadius = Params.Radius * Params.ViewShakeRadiusScale;
	if (!World || ShakeRadius <= 0.f)
	{
		return;
	}

	for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
	{
		const APlayerController* Controller = It->Get();
		const AWDCharacter* Character = Controller && Controller->IsLocalController() ? Cast<AWDCharacter>(Controller->GetPawn()) : nullptr;
		if (!Character)
		{
			continue;
		}

		const float Distance = FVector::Dist(Origin, Character->GetPawnViewLocation());
		const float Strength = 1.f - Distance / ShakeRadius;
		if (Strength > 0.f)
		{
			Character->GetFirstPersonAnim()->AddViewShake(Strength);
		}
	}
}
