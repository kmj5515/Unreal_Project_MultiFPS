// Copyright Epic Games, Inc. All Rights Reserved.

#include "Weapon/WDExplosion.h"
#include "AbilitySystem/WDDamageEffect.h"
#include "AbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"
#include "Character/WDCharacter.h"
#include "Character/WDFirstPersonAnimComponent.h"
#include "Components/PrimitiveComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/DamageEvents.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "Perception/AISense_Hearing.h"
#include "Weapon/WDShieldWall.h"
#include "MultiFPS.h"

namespace WDExplosion
{
	/** 선 위에서 대상과 이 거리 안에 있는 것은 대상이 딛고 서거나 기댄 면이다. */
	constexpr float CoverTolerance = 30.f;

	/** 캐릭터는 넉백 중 최소 이 비율만큼 위로 던져져 바닥에서 뜬다. */
	constexpr float CharacterBlastMinLift = 0.35f;

	/** Origin과 Target의 Point 사이(Distance)에 엄폐물이 있는지. */
	bool IsBlastBlocked(const UWorld* World, const FVector& Origin, const FVector& Point, float Distance, const AActor* Target, const AActor* Causer)
	{
		FCollisionQueryParams CoverParams(SCENE_QUERY_STAT(WDExplosionCover), false, Causer);
		CoverParams.AddIgnoredActor(Target);
		FCollisionObjectQueryParams Cover(FCollisionObjectQueryParams::InitType::AllStaticObjects);
		Cover.AddObjectTypesToQuery(ECC_Destructible);
		// 서 있는 바닥은 엄폐물이 아니다. 훨씬 앞에서 맞은 것만 엄폐로 센다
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
			// 서버가 모두를 밀고, 클라이언트는 자기 캐릭터만 예측한다
			if (!Character || Pushed.Contains(Character) || Character->IsDead() || UnpushedCharacters.Contains(Character)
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
			// 겹친 부분의 중심을 쓴다. 액터 원점은 바닥에 있을 수 있다
			ClosestPoint = Overlap.GetComponent()->Bounds.Origin;
			Distance = FVector::Dist(Origin, ClosestPoint);
		}

		// 엄폐물이 폭발을 막는다. 부서지는 벽의 남은 부분도 포함한다
		if (WDExplosion::IsBlastBlocked(World, Origin, ClosestPoint, Distance, Target, Causer))
		{
			continue;
		}

		Damaged.Add(Target);

		const float Falloff = FMath::Clamp(Distance / FMath::Max(Params.Radius, 1.f), 0.f, 1.f);
		const float Damage = Params.Damage * FMath::Lerp(1.f, Params.MinDamageFraction, Falloff);

		// Source의 소유자(플레이어면 PlayerState)가 킬 기여자이고, causer는 시신이 밀려나는 기준점이다
		FGameplayEffectContextHandle Context = Source->MakeEffectContext();
		Context.AddInstigator(Source->GetOwnerActor(), Causer);
		Context.AddOrigin(Origin);

		FGameplayEffectSpecHandle Spec = Source->MakeOutgoingSpec(UWDGameplayEffect_Damage::StaticClass(), 1.f, Context);
		Spec.Data->SetSetByCallerMagnitude(UWDGameplayEffect_Damage::DamageDataName, Damage);
		Source->ApplyGameplayEffectSpecToTarget(*Spec.Data, TargetAbilitySystem);

		UE_LOGF(LogMultiFPS, Verbose, "%ls's explosion (%ls) hit %ls for %.0f", *GetNameSafe(Source->GetOwnerActor()), *GetNameSafe(Causer), *Target->GetName(), Damage);
	}

	// 체력 속성이 없는 벽은 칸마다 총알처럼 점 피해로 맞는다. 누구 폭발이든
	AController* InstigatorController = Causer ? Causer->GetInstigatorController() : nullptr;
	for (TActorIterator<AWDShieldWall> It(World); It; ++It)
	{
		AWDShieldWall* Wall = *It;
		for (UStaticMeshComponent* Segment : Wall->GetSegmentMeshes())
		{
			FVector ClosestPoint;
			const float Distance = Segment && Segment->IsCollisionEnabled() ? Segment->GetClosestPointOnCollision(Origin, ClosestPoint) : -1.f;
			if (Distance < 0.f || Distance > Params.Radius || WDExplosion::IsBlastBlocked(World, Origin, ClosestPoint, Distance, Wall, Causer))
			{
				continue;
			}
			const float Falloff = FMath::Clamp(Distance / FMath::Max(Params.Radius, 1.f), 0.f, 1.f);
			const float Damage = Params.Damage * FMath::Lerp(1.f, Params.MinDamageFraction, Falloff);
			FHitResult Hit;
			Hit.Component = Segment;
			Hit.ImpactPoint = ClosestPoint;
			Hit.Location = ClosestPoint;
			Wall->TakeDamage(Damage, FPointDamageEvent(Damage, Hit, (ClosestPoint - Origin).GetSafeNormal(), nullptr), InstigatorController, Causer);
		}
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
