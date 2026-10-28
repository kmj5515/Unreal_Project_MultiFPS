// Copyright Epic Games, Inc. All Rights Reserved.

#include "Weapon/WDWeaponAbilities.h"
#include "AbilitySystem/WDGameplayTags.h"
#include "AbilitySystemComponent.h"
#include "Abilities/GameplayAbilityTargetTypes.h"
#include "Abilities/Tasks/AbilityTask_WaitDelay.h"
#include "Camera/CameraComponent.h"
#include "Character/WDCharacter.h"
#include "Components/PrimitiveComponent.h"
#include "DrawDebugHelpers.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "Perception/AISense_Hearing.h"
#include "Vehicle/WDVehicleSeatComponent.h"
#include "Weapon/WDBallistics.h"
#include "Weapon/WDEquipmentComponent.h"
#include "Weapon/WDWeapon.h"
#include "Weapon/WDProjectile.h"
#include "Weapon/WDProjectileWeapon.h"
#include "Weapon/WDWeaponHits.h"
#include "MultiFPS.h"

namespace WDWeaponAbilities
{
	static bool bDrawDebug = false;
	static FAutoConsoleVariableRef CVarDrawDebug(TEXT("wd.Weapon.DrawDebug"), bDrawDebug, TEXT("Draws hitscan traces and hits. Bullets: wd.Ballistics.DrawDebug."));

	constexpr float RangeTolerance = 100.f;

	// Projectiles start this far in front of the eye, or short of a wall closer than that
	constexpr float LaunchSpawnDistance = 40.f;

	/** The ballistic shot in Data, or null for hitscan hits. */
	const FWDShot* GetShot(const FGameplayAbilityTargetDataHandle& Data)
	{
		const FGameplayAbilityTargetData* TargetData = Data.Get(0);
		return TargetData && TargetData->GetScriptStruct() == FWDGameplayAbilityTargetData_Shot::StaticStruct()
			? &static_cast<const FWDGameplayAbilityTargetData_Shot*>(TargetData)->Shot : nullptr;
	}

	/** Hitscan hits as a shot, for other machines to trace again for impacts. */
	FWDShot MakeShot(const FGameplayAbilityTargetDataHandle& Data)
	{
		FWDShot Shot;
		for (int32 Index = 0; Index < Data.Num(); ++Index)
		{
			const FGameplayAbilityTargetData* TargetData = Data.Get(Index);
			if (const FHitResult* Hit = TargetData ? TargetData->GetHitResult() : nullptr)
			{
				Shot.Origin = Hit->TraceStart;
				Shot.Directions.Add((Hit->TraceEnd - Hit->TraceStart).GetSafeNormal());
			}
		}
		return Shot;
	}
}

UWDWeaponAbility::UWDWeaponAbility()
{
	InstancingPolicy = EGameplayAbilityInstancingPolicy::InstancedPerActor;
	NetExecutionPolicy = EGameplayAbilityNetExecutionPolicy::LocalPredicted;
}

bool UWDWeaponAbility::CanActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayTagContainer* SourceTags, const FGameplayTagContainer* TargetTags, FGameplayTagContainer* OptionalRelevantTags) const
{
	if (!Super::CanActivateAbility(Handle, ActorInfo, SourceTags, TargetTags, OptionalRelevantTags))
	{
		return false;
	}

	const AWDCharacter* Character = GetCharacter(ActorInfo);
	return Character && Character->CanUseWeapons() && GetWeapon(ActorInfo);
}

AWDCharacter* UWDWeaponAbility::GetCharacter(const FGameplayAbilityActorInfo* ActorInfo)
{
	return ActorInfo ? Cast<AWDCharacter>(ActorInfo->AvatarActor.Get()) : nullptr;
}

AWDWeapon* UWDWeaponAbility::GetWeapon(const FGameplayAbilityActorInfo* ActorInfo)
{
	const AWDCharacter* Character = GetCharacter(ActorInfo);
	return Character ? Character->GetEquipment()->GetCurrentWeapon() : nullptr;
}

UWDGameplayAbility_FireWeapon::UWDGameplayAbility_FireWeapon()
{
	SetAssetTags(FGameplayTagContainer(WDGameplayTags::Ability_Weapon_Fire));
	ActivationBlockedTags.AddTag(WDGameplayTags::State_Reloading);
}

bool UWDGameplayAbility_FireWeapon::CanActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayTagContainer* SourceTags, const FGameplayTagContainer* TargetTags, FGameplayTagContainer* OptionalRelevantTags) const
{
	if (!Super::CanActivateAbility(Handle, ActorInfo, SourceTags, TargetTags, OptionalRelevantTags))
	{
		return false;
	}

	const bool bServerCheck = ActorInfo->IsNetAuthority() && !ActorInfo->IsLocallyControlled();
	return GetWeapon(ActorInfo)->CanFire(ActorInfo->AvatarActor->GetWorld()->GetTimeSeconds(), bServerCheck);
}

void UWDGameplayAbility_FireWeapon::ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData)
{
	Super::ActivateAbility(Handle, ActorInfo, ActivationInfo, TriggerEventData);

	UAbilitySystemComponent* AbilitySystem = ActorInfo->AbilitySystemComponent.Get();
	TargetDataDelegateHandle = AbilitySystem->AbilityTargetDataSetDelegate(Handle, ActivationInfo.GetActivationPredictionKey())
		.AddUObject(this, &ThisClass::OnTargetDataReady);

	if (ActorInfo->IsLocallyControlled())
	{
		TraceShot();
	}
	else
	{
		// The client's hits may have arrived before this activation
		AbilitySystem->CallReplicatedTargetDataDelegatesIfSet(Handle, ActivationInfo.GetActivationPredictionKey());
	}
}

void UWDGameplayAbility_FireWeapon::EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled)
{
	if (UAbilitySystemComponent* AbilitySystem = ActorInfo ? ActorInfo->AbilitySystemComponent.Get() : nullptr)
	{
		AbilitySystem->AbilityTargetDataSetDelegate(Handle, ActivationInfo.GetActivationPredictionKey()).Remove(TargetDataDelegateHandle);
		AbilitySystem->ConsumeClientReplicatedTargetData(Handle, ActivationInfo.GetActivationPredictionKey());
	}
	TargetDataDelegateHandle.Reset();

	Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
}

void UWDGameplayAbility_FireWeapon::TraceShot()
{
	UAbilitySystemComponent* AbilitySystem = CurrentActorInfo->AbilitySystemComponent.Get();
	FScopedPredictionWindow ScopedPrediction(AbilitySystem, CurrentActivationInfo.GetActivationPredictionKey());

	AWDCharacter* Character = GetCharacter(CurrentActorInfo);
	const AWDWeapon* Weapon = GetWeapon();
	const UCameraComponent* Camera = Character->GetFirstPersonCamera();
	const FVector Start = Camera->GetComponentLocation();
	const FVector Aim = Character->GetAimDirection();
	const float SpreadRadians = FMath::DegreesToRadians(Weapon->GetCurrentSpreadAngle());

	FGameplayAbilityTargetDataHandle TargetData;

	// Bullets in flight are judged as they land; this sends where they left and which way
	if (!Weapon->IsHitscan())
	{
		FWDGameplayAbilityTargetData_Shot* ShotData = new FWDGameplayAbilityTargetData_Shot();
		ShotData->Shot.Origin = Start;
		ShotData->Shot.Id = GetWorld()->GetSubsystem<UWDBallistics>()->MakeShotId();
		for (int32 Bullet = 0; Bullet < FMath::Min(Weapon->BulletsPerShot, FWDShot::MaxBullets); ++Bullet)
		{
			ShotData->Shot.Directions.Add(FMath::VRandCone(Aim, SpreadRadians));
		}
		TargetData.Add(ShotData);
		OnTargetDataReady(TargetData, FGameplayTag());
		return;
	}

	FCollisionQueryParams Params(SCENE_QUERY_STAT(WDWeaponTrace), true, Character);
	Params.bReturnPhysicalMaterial = true;
	// Shooting out of a vehicle never hits the vehicle itself
	if (const UWDVehicleSeatComponent* Seats = Character->GetVehicleSeats())
	{
		Params.AddIgnoredActor(Seats->GetOwner());
	}

	for (int32 Bullet = 0; Bullet < Weapon->BulletsPerShot; ++Bullet)
	{
		const FVector End = Start + FMath::VRandCone(Aim, SpreadRadians) * Weapon->MaxRange;

		FHitResult Hit;
		const bool bHit = Weapon->TraceRadius > 0.f
			? GetWorld()->SweepSingleByChannel(Hit, Start, End, FQuat::Identity, WD_TRACE_CHANNEL_WEAPON, FCollisionShape::MakeSphere(Weapon->TraceRadius), Params)
			: GetWorld()->LineTraceSingleByChannel(Hit, Start, End, WD_TRACE_CHANNEL_WEAPON, Params);
		if (!bHit)
		{
			// Misses go along too, so other machines can trace them again
			Hit = FHitResult(nullptr, nullptr, End, Aim);
			Hit.TraceStart = Start;
			Hit.TraceEnd = End;
		}

		if (WDWeaponAbilities::bDrawDebug)
		{
			DrawDebugLine(GetWorld(), Start, Hit.bBlockingHit ? Hit.ImpactPoint : End, FColor::Yellow, false, 2.f);
			if (Hit.bBlockingHit)
			{
				DrawDebugPoint(GetWorld(), Hit.ImpactPoint, 8.f, Hit.GetActor() && Hit.GetActor()->IsA<APawn>() ? FColor::Red : FColor::White, false, 2.f);
				UE_LOGF(LogMultiFPS, Log, "Shot hit %ls %ls (%ls)", *GetNameSafe(Hit.GetActor()), *GetNameSafe(Hit.GetComponent()), *Hit.BoneName.ToString());
			}
		}

		TargetData.Add(new FGameplayAbilityTargetData_SingleTargetHit(Hit));
	}

	OnTargetDataReady(TargetData, FGameplayTag());
}

void UWDGameplayAbility_FireWeapon::OnTargetDataReady(const FGameplayAbilityTargetDataHandle& Data, FGameplayTag ApplicationTag)
{
	UAbilitySystemComponent* AbilitySystem = CurrentActorInfo->AbilitySystemComponent.Get();
	FScopedPredictionWindow ScopedPrediction(AbilitySystem);

	// Keep our own copy; the received data is consumed below
	const FGameplayAbilityTargetDataHandle LocalData = Data;

	if (CurrentActorInfo->IsLocallyControlled() && !CurrentActorInfo->IsNetAuthority())
	{
		AbilitySystem->CallServerSetReplicatedTargetData(CurrentSpecHandle, CurrentActivationInfo.GetActivationPredictionKey(),
			LocalData, ApplicationTag, AbilitySystem->ScopedPredictionKey);
	}

	// The weapon can be switched while the server waits for the shot
	AWDWeapon* Weapon = GetWeapon();
	AWDCharacter* Character = GetCharacter(CurrentActorInfo);
	if (Weapon && Weapon->CanFire(GetWorld()->GetTimeSeconds(), CurrentActorInfo->IsNetAuthority() && !CurrentActorInfo->IsLocallyControlled()))
	{
		// The owning client spends the round too, so its magazine is right before the server's count arrives
		Weapon->RecordShot(GetWorld()->GetTimeSeconds());

		// The multicast plays them everywhere else, the server's bots included
		const bool bHeldByLocalPlayer = Weapon->IsHeldByLocalPlayer();
		if (bHeldByLocalPlayer)
		{
			Weapon->PlayFireEffects();
		}

		const FWDShot* Shot = WDWeaponAbilities::GetShot(LocalData);
		if (Shot)
		{
			// The shooter's machine flies the bullets and judges what they hit; the server checks those hits against its record
			UWDBallistics* Ballistics = GetWorld()->GetSubsystem<UWDBallistics>();
			if (CurrentActorInfo->IsLocallyControlled())
			{
				Ballistics->FireShot(Character, Weapon, *Shot, true, bHeldByLocalPlayer);
			}
			else if (CurrentActorInfo->IsNetAuthority())
			{
				Ballistics->RecordShot(Character, Weapon, *Shot);
			}
		}
		else if (bHeldByLocalPlayer)
		{
			for (int32 Index = 0; Index < LocalData.Num(); ++Index)
			{
				const FGameplayAbilityTargetData* TargetData = LocalData.Get(Index);
				if (const FHitResult* Hit = TargetData ? TargetData->GetHitResult() : nullptr)
				{
					Weapon->PlayImpactEffects(*Hit);
				}
			}
		}

		if (CurrentActorInfo->IsNetAuthority())
		{
			if (!Shot)
			{
				ApplyHits(LocalData);
			}
			Weapon->MulticastFired(Shot ? *Shot : WDWeaponAbilities::MakeShot(LocalData));
			if (Character && Weapon->NoiseRange > 0.f)
			{
				UAISense_Hearing::ReportNoiseEvent(GetWorld(), Character->GetActorLocation(), 1.f, Character, Weapon->NoiseRange);
			}
		}
	}

	AbilitySystem->ConsumeClientReplicatedTargetData(CurrentSpecHandle, CurrentActivationInfo.GetActivationPredictionKey());
	EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, false);
}

void UWDGameplayAbility_FireWeapon::ApplyHits(const FGameplayAbilityTargetDataHandle& Data)
{
	AWDCharacter* Character = GetCharacter(CurrentActorInfo);
	const AWDWeapon* Weapon = GetWeapon();
	for (int32 Index = 0; Index < Data.Num(); ++Index)
	{
		const FGameplayAbilityTargetData* TargetData = Data.Get(Index);
		const FHitResult* Hit = TargetData ? TargetData->GetHitResult() : nullptr;
		if (Hit && Hit->GetActor() && IsHitPlausible(*Hit) && WDWeaponHits::IsTargetWhereShooterSawIt(Character, *Hit))
		{
			WDWeaponHits::ApplyHit(Character, Weapon, *Hit);
		}
	}
}

bool UWDGameplayAbility_FireWeapon::IsHitPlausible(const FHitResult& Hit) const
{
	const AWDCharacter* Character = GetCharacter(CurrentActorInfo);
	const AWDWeapon* Weapon = GetWeapon();
	const FVector Eye = Character->GetFirstPersonCamera()->GetComponentLocation();

	if (FVector::Dist(Eye, Hit.ImpactPoint) > Weapon->MaxRange + WDWeaponAbilities::RangeTolerance)
	{
		return false;
	}

	// Not behind level geometry from where the server has the shooter
	FCollisionQueryParams Params(SCENE_QUERY_STAT(WDWeaponHitCheck), true, Character);
	Params.AddIgnoredActor(Hit.GetActor());
	const FCollisionObjectQueryParams WorldOnly(FCollisionObjectQueryParams::InitType::AllStaticObjects);
	return !GetWorld()->LineTraceTestByObjectType(Eye, Hit.ImpactPoint, WorldOnly, Params);
}

UWDGameplayAbility_LaunchProjectile::UWDGameplayAbility_LaunchProjectile()
{
	SetAssetTags(FGameplayTagContainer(WDGameplayTags::Ability_Weapon_Launch));
	ActivationBlockedTags.AddTag(WDGameplayTags::State_Reloading);
}

bool UWDGameplayAbility_LaunchProjectile::CanActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayTagContainer* SourceTags, const FGameplayTagContainer* TargetTags, FGameplayTagContainer* OptionalRelevantTags) const
{
	if (!Super::CanActivateAbility(Handle, ActorInfo, SourceTags, TargetTags, OptionalRelevantTags))
	{
		return false;
	}

	const AWDProjectileWeapon* Weapon = Cast<AWDProjectileWeapon>(GetWeapon(ActorInfo));
	const bool bServerCheck = ActorInfo->IsNetAuthority() && !ActorInfo->IsLocallyControlled();
	return Weapon && Weapon->ProjectileClass && Weapon->CanFire(ActorInfo->AvatarActor->GetWorld()->GetTimeSeconds(), bServerCheck);
}

void UWDGameplayAbility_LaunchProjectile::ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData)
{
	Super::ActivateAbility(Handle, ActorInfo, ActivationInfo, TriggerEventData);

	if (!CommitAbility(Handle, ActorInfo, ActivationInfo))
	{
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	AWDProjectileWeapon* Weapon = Cast<AWDProjectileWeapon>(GetWeapon());
	// Spread grows with the shot, so read it first
	const float SpreadAngle = Weapon->GetCurrentSpreadAngle();
	Weapon->RecordShot(GetWorld()->GetTimeSeconds());

	if (Weapon->IsHeldByLocalPlayer())
	{
		Weapon->PlayFireEffects();
	}

	if (ActorInfo->IsNetAuthority())
	{
		AWDCharacter* Character = GetCharacter(ActorInfo);
		SpawnProjectile(Character, Weapon, SpreadAngle);
		Weapon->MulticastFired(FWDShot());
		if (Weapon->NoiseRange > 0.f)
		{
			UAISense_Hearing::ReportNoiseEvent(GetWorld(), Character->GetActorLocation(), 1.f, Character, Weapon->NoiseRange);
		}
	}

	if (Weapon->LaunchRecoveryTime <= 0.f)
	{
		OnLaunchFinished();
		return;
	}
	UAbilityTask_WaitDelay* Wait = UAbilityTask_WaitDelay::WaitDelay(this, Weapon->LaunchRecoveryTime);
	Wait->OnFinish.AddDynamic(this, &ThisClass::OnLaunchFinished);
	Wait->ReadyForActivation();
}

void UWDGameplayAbility_LaunchProjectile::SpawnProjectile(AWDCharacter* Character, const AWDProjectileWeapon* Weapon, float SpreadAngle)
{
	// Base aim rotation, not the camera's: on the server the camera of a remote player is not turned to its view
	FRotator AimRotation = Character->GetBaseAimRotation();
	// A remote player's pitch arrives as 0-360: looking down would read as steeply up
	AimRotation.Pitch = FMath::Min(FRotator::NormalizeAxis(AimRotation.Pitch) + Weapon->LaunchLoftAngle, 89.f);
	const FVector Direction = FMath::VRandCone(AimRotation.Vector(), FMath::DegreesToRadians(SpreadAngle));
	const FRotator LaunchRotation = Direction.Rotation();

	const FVector Eye = Character->GetFirstPersonCamera()->GetComponentLocation();
	FVector SpawnLocation = Eye + Direction * WDWeaponAbilities::LaunchSpawnDistance;
	FHitResult Blocked;
	const AActor* Vehicle = Character->GetVehicleSeats() ? Character->GetVehicleSeats()->GetOwner() : nullptr;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(WDLaunchSpawn), false, Character);
	Params.AddIgnoredActor(Vehicle);
	if (GetWorld()->LineTraceSingleByChannel(Blocked, Eye, SpawnLocation, ECC_Visibility, Params))
	{
		SpawnLocation = Blocked.Location - Direction * 10.f;
	}

	AWDProjectile* Projectile = GetWorld()->SpawnActorDeferred<AWDProjectile>(Weapon->ProjectileClass,
		FTransform(LaunchRotation, SpawnLocation), Character, Character, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (!Projectile)
	{
		return;
	}

	// Never hits the one who launched it, nor the vehicle it left, rather than bouncing off the inside
	if (UPrimitiveComponent* ProjectileRoot = Cast<UPrimitiveComponent>(Projectile->GetRootComponent()))
	{
		ProjectileRoot->IgnoreActorWhenMoving(Character, true);
		if (Vehicle)
		{
			ProjectileRoot->IgnoreActorWhenMoving(const_cast<AActor*>(Vehicle), true);
		}
	}
	// Launched from a moving body, the projectile keeps its speed
	Projectile->InitLaunch(GetAbilitySystemComponentFromActorInfo(), Weapon,
		Direction * Weapon->LaunchSpeed + (Vehicle ? Vehicle->GetVelocity() : Character->GetVelocity()));
	Projectile->FinishSpawning(FTransform(LaunchRotation, SpawnLocation));
}

void UWDGameplayAbility_LaunchProjectile::OnLaunchFinished()
{
	const AWDWeapon* Weapon = GetWeapon();
	if (CurrentActorInfo->IsLocallyControlled() && Weapon && !Weapon->HasAnyAmmo())
	{
		GetCharacter(CurrentActorInfo)->GetEquipment()->EquipPreviousWeapon();
	}
	EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, false);
}

UWDGameplayAbility_Reload::UWDGameplayAbility_Reload()
{
	SetAssetTags(FGameplayTagContainer(WDGameplayTags::Ability_Weapon_Reload));
	ActivationOwnedTags.AddTag(WDGameplayTags::State_Reloading);
}

bool UWDGameplayAbility_Reload::CanActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayTagContainer* SourceTags, const FGameplayTagContainer* TargetTags, FGameplayTagContainer* OptionalRelevantTags) const
{
	return Super::CanActivateAbility(Handle, ActorInfo, SourceTags, TargetTags, OptionalRelevantTags)
		&& GetWeapon(ActorInfo)->CanReload();
}

void UWDGameplayAbility_Reload::ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData)
{
	Super::ActivateAbility(Handle, ActorInfo, ActivationInfo, TriggerEventData);

	if (!CommitAbility(Handle, ActorInfo, ActivationInfo))
	{
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	AWDWeapon* Weapon = GetWeapon();
	if (Weapon->IsHeldByLocalPlayer())
	{
		Weapon->PlayReloadEffects();
	}
	if (ActorInfo->IsNetAuthority())
	{
		Weapon->MulticastReloaded();
	}

	UAbilityTask_WaitDelay* Wait = UAbilityTask_WaitDelay::WaitDelay(this, Weapon->ReloadTime);
	Wait->OnFinish.AddDynamic(this, &ThisClass::OnReloadFinished);
	Wait->ReadyForActivation();
}

void UWDGameplayAbility_Reload::OnReloadFinished()
{
	// Both sides refill; the owning client's copy is overwritten by the server's count when it arrives
	if (AWDWeapon* Weapon = GetWeapon())
	{
		Weapon->Reload();
	}
	EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, false);
}
