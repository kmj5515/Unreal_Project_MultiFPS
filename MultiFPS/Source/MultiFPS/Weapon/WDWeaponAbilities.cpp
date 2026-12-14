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
#include "Weapon/WDDeviceWeapon.h"
#include "Weapon/WDShotEffects.h"
#include "Weapon/WDEquipmentComponent.h"
#include "Weapon/WDWeapon.h"
#include "Weapon/WDProjectile.h"
#include "Weapon/WDProjectileWeapon.h"
#include "Weapon/WDWeaponHits.h"
#include "WDLagCompensation.h"
#include "WDPenetration.h"
#include "MultiFPS.h"

namespace WDWeaponAbilities
{
	static bool bDrawDebug = false;
	static FAutoConsoleVariableRef CVarDrawDebug(TEXT("wd.Weapon.DrawDebug"), bDrawDebug, TEXT("Draws shot traces and hits."));

	constexpr float RangeTolerance = 100.f;

	// 투사체는 눈 앞 이 거리에서 시작하고, 그보다 가까운 벽이 있으면 벽 앞에서 시작한다
	constexpr float LaunchSpawnDistance = 40.f;

	/** 서버가 받아들이는 Data의 명중: 클라이언트가 몇 개를 보내든 무기가 쏘는 탄당 하나. */
	int32 GetNumHits(const FGameplayAbilityTargetDataHandle& Data, const AWDWeapon* Weapon)
	{
		return FMath::Min(Data.Num(), Weapon->BulletsPerShot);
	}

	/** 다른 머신이 착탄 이펙트와 예광을 다시 추적하도록 명중을 사격 형태로 만든다. */
	FWDShot MakeShot(const FGameplayAbilityTargetDataHandle& Data, const AWDWeapon* Weapon, EWDAttack Attack)
	{
		FWDShot Shot;
		Shot.Attack = Attack;
		for (int32 Index = 0; Index < GetNumHits(Data, Weapon); ++Index)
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
	const AWDWeapon* Weapon = GetWeapon(ActorInfo);
	const double Now = ActorInfo->AvatarActor->GetWorld()->GetTimeSeconds();
	const bool bCanFire = Weapon->CanFire(Now, bServerCheck);
	if (!bCanFire && bServerCheck)
	{
		// 클라이언트는 쐈는데 서버가 거부 — 탄 · 발사 간격이 어긋났는지 볼 때
		UE_LOGF(LogMultiFPS, Verbose, "Server rejected fire: %ls ammo %d/%d, %.3f s since last shot",
			*Weapon->GetName(), Weapon->GetAmmo(), Weapon->GetReserveAmmo(), Weapon->GetLastFireTime() < 0.0 ? -1.0 : Now - Weapon->GetLastFireTime());
	}
	return bCanFire;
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
		// 클라이언트의 명중이 이 활성화보다 먼저 도착했을 수 있다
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
	LocalWallHits.Reset();
	for (int32 Bullet = 0; Bullet < Weapon->BulletsPerShot; ++Bullet)
	{
		const FHitResult Hit = WDWeaponHits::TraceBullet(*GetWorld(), Character, *Weapon, Start, FMath::VRandCone(Aim, SpreadRadians), &LocalWallHits, Attack);

		if (WDWeaponAbilities::bDrawDebug)
		{
			DrawDebugLine(GetWorld(), Start, Hit.bBlockingHit ? Hit.ImpactPoint : Hit.TraceEnd, FColor::Yellow, false, 2.f);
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

	// 받은 데이터는 아래에서 소비되므로 사본을 보관한다
	const FGameplayAbilityTargetDataHandle LocalData = Data;

	if (CurrentActorInfo->IsLocallyControlled() && !CurrentActorInfo->IsNetAuthority())
	{
		AbilitySystem->CallServerSetReplicatedTargetData(CurrentSpecHandle, CurrentActivationInfo.GetActivationPredictionKey(),
			LocalData, ApplicationTag, AbilitySystem->ScopedPredictionKey);
	}

	// 서버가 사격을 기다리는 동안 무기를 바꿀 수 있다
	AWDWeapon* Weapon = GetWeapon();
	AWDCharacter* Character = GetCharacter(CurrentActorInfo);
	if (Weapon && Weapon->CanFire(GetWorld()->GetTimeSeconds(), CurrentActorInfo->IsNetAuthority() && !CurrentActorInfo->IsLocallyControlled()))
	{
		// 소유 클라이언트도 탄을 소모해, 서버의 값이 오기 전에 탄창이 맞게 보이게 한다
		Weapon->RecordShot(GetWorld()->GetTimeSeconds(), Attack);

		// 멀티캐스트가 그 외 모든 곳에서 재생한다. 서버의 봇도 포함
		if (Weapon->IsHeldByLocalPlayer())
		{
			Weapon->PlayFireEffects(Attack);
			for (const FHitResult& WallHit : LocalWallHits)
			{
				Weapon->PlayImpactEffects(WallHit);
			}
			UWDShotEffects* ShotEffects = GetWorld()->GetSubsystem<UWDShotEffects>();
			for (int32 Index = 0; Index < LocalData.Num(); ++Index)
			{
				const FGameplayAbilityTargetData* TargetData = LocalData.Get(Index);
				if (const FHitResult* Hit = TargetData ? TargetData->GetHitResult() : nullptr)
				{
					Weapon->PlayImpactEffects(*Hit);
					if (ShotEffects)
					{
						ShotEffects->SpawnTracer(Weapon, Hit->bBlockingHit ? FVector(Hit->ImpactPoint) : FVector(Hit->TraceEnd));
					}
				}
			}
		}

		if (CurrentActorInfo->IsNetAuthority())
		{
			ApplyHits(LocalData);
			Weapon->MulticastFired(WDWeaponAbilities::MakeShot(LocalData, Weapon, Attack));
			if (Character && Weapon->NoiseRange > 0.f)
			{
				UAISense_Hearing::ReportNoiseEvent(GetWorld(), Character->GetActorLocation(), 1.f, Character, Weapon->NoiseRange);
			}
		}
	}

	LocalWallHits.Reset();
	AbilitySystem->ConsumeClientReplicatedTargetData(CurrentSpecHandle, CurrentActivationInfo.GetActivationPredictionKey());
	EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, false);
}

void UWDGameplayAbility_FireWeapon::ApplyHits(const FGameplayAbilityTargetDataHandle& Data)
{
	AWDCharacter* Character = GetCharacter(CurrentActorInfo);
	const AWDWeapon* Weapon = GetWeapon();
	const float AttackDamageScale = Attack == EWDAttack::Alt ? Weapon->AltAttack.DamageScale : 1.f;
	for (int32 Index = 0; Index < WDWeaponAbilities::GetNumHits(Data, Weapon); ++Index)
	{
		const FGameplayAbilityTargetData* TargetData = Data.Get(Index);
		const FHitResult* Hit = TargetData ? TargetData->GetHitResult() : nullptr;
		const float DamageScale = Hit && Hit->GetActor() ? GetHitDamageScale(*Hit) * AttackDamageScale : 0.f;
		if (DamageScale > 0.f && UWDLagCompensation::IsHitWhereShooterSawIt(Character, *Hit))
		{
			WDWeaponHits::ApplyHit(Character, Weapon, *Hit, DamageScale);
		}
	}
}

float UWDGameplayAbility_FireWeapon::GetHitDamageScale(const FHitResult& Hit) const
{
	const AWDCharacter* Character = GetCharacter(CurrentActorInfo);
	const AWDWeapon* Weapon = GetWeapon();
	const FVector Eye = Character->GetFirstPersonCamera()->GetComponentLocation();

	if (FVector::Dist(Eye, Hit.ImpactPoint) > Weapon->GetMaxRange(Attack) + WDWeaponAbilities::RangeTolerance)
	{
		return 0.f;
	}

	// 서버가 아는 사수 위치에서, 무기가 관통하는 수준까지만 레벨 지오메트리를 통과한다
	float Thickness = 0.f;
	if (!WDPenetration::MeasureWalls(*GetWorld(), Character, Hit.GetActor(), Eye, Hit.ImpactPoint, Weapon->PenetrationDepth, Thickness))
	{
		return 0.f;
	}
	return Weapon->GetPenetrationDamageScale(Thickness);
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
	// 산포는 사격에 따라 커지므로 먼저 읽는다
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
	// 카메라가 아니라 기본 조준 회전을 쓴다. 서버에서는 원격 플레이어의 카메라가 시점대로 돌아가 있지 않다
	FRotator AimRotation = Character->GetBaseAimRotation();
	// 원격 플레이어의 pitch는 0~360으로 오므로, 아래를 보면 크게 위로 읽힌다
	AimRotation.Pitch = FMath::Min(FRotator::NormalizeAxis(AimRotation.Pitch) + (bAlternate ? Weapon->AltLaunchLoftAngle : Weapon->LaunchLoftAngle), 89.f);
	const FVector Direction = FMath::VRandCone(AimRotation.Vector(), FMath::DegreesToRadians(SpreadAngle));
	const FRotator LaunchRotation = Direction.Rotation();

	const FVector Eye = Character->GetFirstPersonCamera()->GetComponentLocation();
	FVector SpawnLocation = Eye + Direction * WDWeaponAbilities::LaunchSpawnDistance;
	FHitResult Blocked;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(WDLaunchSpawn), false, Character);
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

	// 발사한 본인은 맞지 않는다. 안쪽에서 튕기는 일이 없도록
	if (UPrimitiveComponent* ProjectileRoot = Cast<UPrimitiveComponent>(Projectile->GetRootComponent()))
	{
		ProjectileRoot->IgnoreActorWhenMoving(Character, true);
	}
	// 움직이는 몸에서 발사하면 투사체가 그 속도를 이어받는다
	Projectile->InitLaunch(GetAbilitySystemComponentFromActorInfo(), Weapon, Direction * (bAlternate ? Weapon->AltLaunchSpeed : Weapon->LaunchSpeed) + Character->GetVelocity());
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

UWDGameplayAbility_UseDevice::UWDGameplayAbility_UseDevice()
{
	SetAssetTags(FGameplayTagContainer(WDGameplayTags::Ability_Weapon_Use));
}

bool UWDGameplayAbility_UseDevice::CanActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayTagContainer* SourceTags, const FGameplayTagContainer* TargetTags, FGameplayTagContainer* OptionalRelevantTags) const
{
	if (!Super::CanActivateAbility(Handle, ActorInfo, SourceTags, TargetTags, OptionalRelevantTags))
	{
		return false;
	}

	const AWDDeviceWeapon* Weapon = GetDevice(Handle, ActorInfo);
	const AWDCharacter* Character = GetCharacter(ActorInfo);
	const bool bServerCheck = ActorInfo->IsNetAuthority() && !ActorInfo->IsLocallyControlled();
	return Weapon && Character && Weapon->CanFire(ActorInfo->AvatarActor->GetWorld()->GetTimeSeconds(), bServerCheck)
		&& (bAlternate ? Weapon->CanUseAlternate(*Character) : Weapon->CanUse(*Character));
}

AWDDeviceWeapon* UWDGameplayAbility_UseDevice::GetDevice(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo) const
{
	return Cast<AWDDeviceWeapon>(GetWeapon(ActorInfo));
}

void UWDGameplayAbility_UseDevice::ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData)
{
	Super::ActivateAbility(Handle, ActorInfo, ActivationInfo, TriggerEventData);

	if (!CommitAbility(Handle, ActorInfo, ActivationInfo))
	{
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	AWDDeviceWeapon* Weapon = GetDevice(Handle, ActorInfo);
	AWDCharacter* Character = GetCharacter(ActorInfo);
	if (Weapon->CastTime > 0.f)
	{
		bCasting = true;
		Character->BeginCast(Weapon->CastTime, Weapon->CastMoveSpeedScale);
		Weapon->BeginCast(*Character);
		Weapon->SetCastSoundPlaying(true);
		UAbilityTask_WaitDelay* Cast = UAbilityTask_WaitDelay::WaitDelay(this, Weapon->CastTime);
		Cast->OnFinish.AddDynamic(this, &ThisClass::OnCastFinished);
		Cast->ReadyForActivation();
		return;
	}
	UseNow();
}

void UWDGameplayAbility_UseDevice::OnCastFinished()
{
	bCasting = false;
	AWDDeviceWeapon* Weapon = GetDevice(CurrentSpecHandle, CurrentActorInfo);
	AWDCharacter* Character = GetCharacter(CurrentActorInfo);
	if (Character)
	{
		Character->EndCast();
	}
	if (Weapon)
	{
		Weapon->SetCastSoundPlaying(false);
	}
	if (!Weapon || !Character || !Weapon->CanFinishCast(*Character, bAlternate))
	{
		// 서버가 자기 판단으로 끝내도록 소유 클라이언트의 끝은 보내지 않는다
		EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, CurrentActorInfo->IsNetAuthority(), true);
		return;
	}
	UseNow();
}

void UWDGameplayAbility_UseDevice::EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled)
{
	if (bCasting)
	{
		bCasting = false;
		if (AWDCharacter* Character = GetCharacter(ActorInfo))
		{
			Character->EndCast();
		}
		if (AWDDeviceWeapon* Weapon = GetDevice(Handle, ActorInfo))
		{
			Weapon->SetCastSoundPlaying(false);
		}
	}
	Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
}

void UWDGameplayAbility_UseDevice::UseNow()
{
	const FGameplayAbilityActorInfo* ActorInfo = CurrentActorInfo;
	AWDDeviceWeapon* Weapon = GetDevice(CurrentSpecHandle, ActorInfo);
	AWDCharacter* Character = GetCharacter(ActorInfo);
	Weapon->RecordShot(GetWorld()->GetTimeSeconds());

	if (Weapon->IsHeldByLocalPlayer())
	{
		Weapon->PlayFireEffects();
	}
	// 리슨 서버의 자기 플레이어는 실제 사용을 한 번만 한다
	if (ActorInfo->IsNetAuthority())
	{
		bAlternate ? Weapon->UseAlternate(*Character, true) : Weapon->Use(*Character, true);
		Weapon->MulticastFired(FWDShot());
	}
	else
	{
		bAlternate ? Weapon->UseAlternate(*Character, false) : Weapon->Use(*Character, false);
	}

	if (Weapon->UseRecoveryTime <= 0.f)
	{
		OnUseFinished();
		return;
	}
	UAbilityTask_WaitDelay* Wait = UAbilityTask_WaitDelay::WaitDelay(this, Weapon->UseRecoveryTime);
	Wait->OnFinish.AddDynamic(this, &ThisClass::OnUseFinished);
	Wait->ReadyForActivation();
}

void UWDGameplayAbility_UseDevice::OnUseFinished()
{
	const AWDWeapon* Weapon = GetDevice(CurrentSpecHandle, CurrentActorInfo);
	if (CurrentActorInfo->IsLocallyControlled() && Weapon && Weapon == GetWeapon() && !Weapon->HasAnyAmmo())
	{
		GetCharacter(CurrentActorInfo)->GetEquipment()->EquipPreviousWeapon();
	}
	// 시전이 있으면 소유 클라이언트가 먼저 끝나므로, 그 끝을 보내면 서버의 시전이 취소된다. 서버는 자기 시간에 끝낸다
	EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, CurrentActorInfo->IsNetAuthority(), false);
}

AWDDeviceWeapon* UWDGameplayAbility_UseDeviceAtOnce::GetDevice(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo) const
{
	const UAbilitySystemComponent* AbilitySystem = ActorInfo ? ActorInfo->AbilitySystemComponent.Get() : nullptr;
	const FGameplayAbilitySpec* Spec = AbilitySystem ? AbilitySystem->FindAbilitySpecFromHandle(Handle) : nullptr;
	return Spec ? Cast<AWDDeviceWeapon>(Spec->SourceObject.Get()) : nullptr;
}

UWDGameplayAbility_Reload::UWDGameplayAbility_Reload()
{
	SetAssetTags(FGameplayTagContainer(WDGameplayTags::Ability_Weapon_Reload));
	ActivationOwnedTags.AddTag(WDGameplayTags::State_Reloading);
}

bool UWDGameplayAbility_Reload::CanActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayTagContainer* SourceTags, const FGameplayTagContainer* TargetTags, FGameplayTagContainer* OptionalRelevantTags) const
{
	if (!Super::CanActivateAbility(Handle, ActorInfo, SourceTags, TargetTags, OptionalRelevantTags))
	{
		return false;
	}
	// 노리쇠를 당기는 손으로 탄창을 갈 수는 없다
	const AWDWeapon* Weapon = GetWeapon(ActorInfo);
	return Weapon->CanReload() && !Weapon->IsCyclingBolt(ActorInfo->AvatarActor->GetWorld()->GetTimeSeconds());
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

	UAbilityTask_WaitDelay* Wait = UAbilityTask_WaitDelay::WaitDelay(this, Weapon->GetReloadTime());
	Wait->OnFinish.AddDynamic(this, &ThisClass::OnReloadFinished);
	Wait->ReadyForActivation();
}

void UWDGameplayAbility_Reload::OnReloadFinished()
{
	// 양쪽 모두 채운다. 소유 클라이언트 값은 서버의 개수가 도착하면 덮어쓴다
	if (AWDWeapon* Weapon = GetWeapon())
	{
		Weapon->Reload();
	}
	// 소유 클라이언트가 지연만큼 먼저 끝나므로, 그 끝을 보내면 서버의 재장전이 채우기 전에 끝나 서버 탄창이 빈 채로 남는다
	// (원격 클라이언트는 재장전 뒤 모든 발사를 거부당함). 서버는 자기 시간에 끝낸다
	EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, CurrentActorInfo->IsNetAuthority(), false);
}
