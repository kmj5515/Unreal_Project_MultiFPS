// Copyright Epic Games, Inc. All Rights Reserved.

#include "Weapon/WDWeaponHits.h"
#include "AbilitySystem/WDAttributeSet.h"
#include "AbilitySystem/WDDamageEffect.h"
#include "AbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"
#include "Character/WDCharacter.h"
#include "Components/PrimitiveComponent.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GenericTeamAgentInterface.h"
#include "Player/WDPlayerState.h"
#include "MultiFPS.h"
#include "Weapon/WDLagCompensation.h"
#include "Weapon/WDWeapon.h"
#include "Weapon/WDWeaponAbilities.h"

namespace WDWeaponHits
{
	const FName ImpenetrableTag(TEXT("WDImpenetrable"));

	// How far a claimed hit on anything but a character may sit from where the server has it; only characters are rewound
	constexpr float MaxHitDistanceFromTarget = 300.f;

	// A bullet starts again this far past a wall's far side, so it does not strike the same face
	constexpr float ExitNudge = 0.5f;

	bool FindWallExit(UPrimitiveComponent& Wall, const FVector& Entry, const FVector& Direction, float MaxThickness, FVector& OutExit)
	{
		if (MaxThickness <= 0.f || Wall.ComponentHasTag(ImpenetrableTag))
		{
			return false;
		}
		// Back from the deepest point a bullet could reach; a start inside the wall finds no face, so it is too thick
		FHitResult Exit;
		FCollisionQueryParams Params(SCENE_QUERY_STAT(WDWallExit), true);
		if (!Wall.LineTraceComponent(Exit, Entry + Direction * MaxThickness, Entry, Params))
		{
			return false;
		}
		OutExit = Exit.ImpactPoint;
		return true;
	}

	FHitResult TraceBullet(const UWorld& World, const AActor* Shooter, const AWDWeapon& Weapon, const FVector& Start, const FVector& Direction)
	{
		const FVector End = Start + Direction * Weapon.MaxRange;
		FCollisionQueryParams Params(SCENE_QUERY_STAT(WDWeaponTrace), true, Shooter);
		Params.bReturnPhysicalMaterial = true;

		float DepthLeft = Weapon.PenetrationDepth;
		FVector From = Start;
		FHitResult Hit;
		for (int32 Wall = 0; ; ++Wall)
		{
			const bool bHit = Weapon.TraceRadius > 0.f
				? World.SweepSingleByChannel(Hit, From, End, FQuat::Identity, WD_TRACE_CHANNEL_WEAPON, FCollisionShape::MakeSphere(Weapon.TraceRadius), Params)
				: World.LineTraceSingleByChannel(Hit, From, End, WD_TRACE_CHANNEL_WEAPON, Params);
			if (!bHit)
			{
				// Misses go along too, so other machines can trace them again
				Hit = FHitResult(nullptr, nullptr, End, Direction);
				break;
			}

			FVector Exit;
			UPrimitiveComponent* WallComponent = Hit.GetComponent();
			const bool bWall = !Cast<APawn>(Hit.GetActor());
			if (!bWall || Wall >= MaxWalls || !WallComponent || !FindWallExit(*WallComponent, Hit.ImpactPoint, Direction, DepthLeft, Exit))
			{
				break;
			}
			DepthLeft -= FVector::Dist(Hit.ImpactPoint, Exit);
			From = Exit + Direction * ExitNudge;
		}
		Hit.TraceStart = Start;
		Hit.TraceEnd = End;
		return Hit;
	}

	bool MeasureWalls(const UWorld& World, const AActor* Shooter, const AActor* Target, const FVector& Start, const FVector& End, float MaxThickness, float& OutThickness)
	{
		OutThickness = 0.f;
		const FVector Direction = (End - Start).GetSafeNormal();
		FCollisionQueryParams Params(SCENE_QUERY_STAT(WDWeaponWallCheck), true, Shooter);
		Params.AddIgnoredActor(Target);
		const FCollisionObjectQueryParams WorldOnly(FCollisionObjectQueryParams::InitType::AllStaticObjects);

		FVector From = Start;
		for (int32 Wall = 0; ; ++Wall)
		{
			FHitResult Hit;
			if (!World.LineTraceSingleByObjectType(Hit, From, End, WorldOnly, Params))
			{
				return true;
			}
			FVector Exit;
			UPrimitiveComponent* WallComponent = Hit.GetComponent();
			if (Wall >= MaxWalls || !WallComponent || !FindWallExit(*WallComponent, Hit.ImpactPoint, Direction, MaxThickness - OutThickness, Exit))
			{
				return false;
			}
			OutThickness += FVector::Dist(Hit.ImpactPoint, Exit);
			From = Exit + Direction * ExitNudge;
		}
	}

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
