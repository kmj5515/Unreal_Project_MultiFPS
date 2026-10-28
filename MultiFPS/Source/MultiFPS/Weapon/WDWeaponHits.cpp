// Copyright Epic Games, Inc. All Rights Reserved.

#include "Weapon/WDWeaponHits.h"
#include "AbilitySystem/WDAttributeSet.h"
#include "AbilitySystem/WDDamageEffect.h"
#include "AbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"
#include "Character/WDCharacter.h"
#include "Engine/World.h"
#include "GenericTeamAgentInterface.h"
#include "Player/WDPlayerState.h"
#include "MultiFPS.h"
#include "Weapon/WDLagCompensation.h"
#include "Weapon/WDWeapon.h"
#include "Weapon/WDWeaponAbilities.h"

namespace WDWeaponHits
{
	// How far a claimed hit on anything but a character may sit from where the server has it; only characters are rewound
	constexpr float MaxHitDistanceFromTarget = 300.f;

	bool IsTargetWhereShooterSawIt(const AWDCharacter* Shooter, const FHitResult& Hit)
	{
		const AActor* Target = Hit.GetActor();
		if (!Shooter || !Target)
		{
			return false;
		}

		// A character has to have been there as the shooter saw it, one round trip ago
		if (const AWDCharacter* TargetCharacter = Cast<AWDCharacter>(Target))
		{
			const UWDLagCompensation* LagCompensation = Shooter->GetWorld()->GetSubsystem<UWDLagCompensation>();
			const AWDPlayerState* ShooterState = Shooter->GetWDPlayerState();
			const float PingSeconds = ShooterState ? ShooterState->GetPingInMilliseconds() / 1000.f : 0.f;
			return !LagCompensation || LagCompensation->IsPointOnTarget(TargetCharacter, Hit.ImpactPoint, PingSeconds);
		}

		// Anything else roughly where the server has it
		FVector TargetOrigin;
		FVector TargetExtent;
		Target->GetActorBounds(true, TargetOrigin, TargetExtent);
		return FVector::Dist(Hit.ImpactPoint, TargetOrigin) <= TargetExtent.Size() + MaxHitDistanceFromTarget;
	}

	void ApplyHit(AWDCharacter* Shooter, const AWDWeapon* Weapon, const FHitResult& Hit)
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
		const float Damage = Weapon->GetDamageAtRange(Distance)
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
