// Copyright Epic Games, Inc. All Rights Reserved.

#include "Weapon/WDWeaponHits.h"
#include "AbilitySystem/WDAttributeSet.h"
#include "AbilitySystem/WDDamageEffect.h"
#include "AbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"
#include "Character/WDCharacter.h"
#include "Engine/DamageEvents.h"
#include "Engine/World.h"
#include "GenericTeamAgentInterface.h"
#include "MultiFPS.h"
#include "WDPenetration.h"
#include "Weapon/WDWeapon.h"
#include "Weapon/WDWeaponAbilities.h"

namespace WDWeaponHits
{
	FHitResult TraceBullet(const UWorld& World, const AActor* Shooter, const AWDWeapon& Weapon, const FVector& Start, const FVector& Direction,
		TArray<FHitResult>* OutWallHits, EWDAttack Attack)
	{
		FWDBulletTraceParams Params;
		Params.Range = Weapon.GetMaxRange(Attack);
		Params.PenetrationDepth = Weapon.PenetrationDepth;
		Params.TraceRadius = Weapon.TraceRadius;
		Params.TraceChannel = WD_TRACE_CHANNEL_WEAPON;
		return WDPenetration::TraceBullet(World, Shooter, Params, Start, Direction, OutWallHits);
	}

	void ApplyHit(AWDCharacter* Shooter, const AWDWeapon* Weapon, const FHitResult& Hit, float DamageScale)
	{
		AActor* Target = Hit.GetActor();
		UAbilitySystemComponent* ShooterAbilitySystem = Shooter ? Shooter->GetAbilitySystemComponent() : nullptr;
		if (!Target || !Weapon || !ShooterAbilitySystem)
		{
			return;
		}

		const AWDCharacter* TargetCharacter = Cast<AWDCharacter>(Target);
		if (TargetCharacter && TargetCharacter->IsDead())
		{
			return;
		}

		UAbilitySystemComponent* TargetAbilitySystem = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Target);
		if (!TargetAbilitySystem)
		{
			// 체력 속성이 없는 부서지는 것(요원 벽 칸 등). 팀 구분 없이 맞는다
			if (Target->CanBeDamaged())
			{
				const float Damage = Weapon->GetDamageAtRange(FVector::Dist(Shooter->GetActorLocation(), Hit.ImpactPoint)) * DamageScale;
				Target->TakeDamage(Damage, FPointDamageEvent(Damage, Hit, (Hit.TraceEnd - Hit.TraceStart).GetSafeNormal(), nullptr), Shooter->GetController(), Shooter);
			}
			return;
		}

		const UWDGameplayAbility_FireWeapon* FireAbility = Weapon->FireAbility ? Cast<UWDGameplayAbility_FireWeapon>(Weapon->FireAbility->GetDefaultObject()) : nullptr;
		const bool bFriendlyFire = FireAbility && FireAbility->bFriendlyFire;
		const FGenericTeamId ShooterTeam = FGenericTeamId::GetTeamIdentifier(Shooter);
		if (!bFriendlyFire && ShooterTeam != FGenericTeamId::NoTeam && ShooterTeam == FGenericTeamId::GetTeamIdentifier(Target))
		{
			return;
		}

		const float Distance = FVector::Dist(Shooter->GetActorLocation(), Hit.ImpactPoint);
		const float Damage = Weapon->GetDamageAtRange(Distance) * DamageScale
			* (TargetCharacter ? TargetCharacter->GetBoneDamageMultiplier(Hit.BoneName, Weapon->HeadshotMultiplier) : 1.f);

		FGameplayEffectContextHandle Context = ShooterAbilitySystem->MakeEffectContext();
		Context.AddHitResult(Hit);
		const FGameplayEffectSpecHandle Spec = ShooterAbilitySystem->MakeOutgoingSpec(UWDGameplayEffect_Damage::StaticClass(), 1.f, Context);
		Spec.Data->SetSetByCallerMagnitude(UWDGameplayEffect_Damage::DamageDataName, Damage);
		ShooterAbilitySystem->ApplyGameplayEffectSpecToTarget(*Spec.Data, TargetAbilitySystem);

		UE_LOGF(LogMultiFPS, Verbose, "%ls hit %ls (%ls) for %.0f, health now %.0f, armor %.0f", *Shooter->GetName(), *Target->GetName(), *Hit.BoneName.ToString(),
			Damage, TargetAbilitySystem->GetNumericAttribute(UWDAttributeSet::GetHealthAttribute()), TargetAbilitySystem->GetNumericAttribute(UWDAttributeSet::GetArmorAttribute()));
	}
}
