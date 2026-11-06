// Copyright Epic Games, Inc. All Rights Reserved.

#include "Weapon/WDWeaponHits.h"
#include "AbilitySystem/WDAttributeSet.h"
#include "AbilitySystem/WDDamageEffect.h"
#include "AbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"
#include "Character/WDCharacter.h"
#include "Components/PrimitiveComponent.h"
#include "Engine/DamageEvents.h"
#include "Engine/World.h"
#include "Game/WDSurfaceSettings.h"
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

	// 캐릭터가 아닌 것에 대한 명중이 서버 위치에서 벗어날 수 있는 거리. 캐릭터만 되감는다
	constexpr float MaxHitDistanceFromTarget = 300.f;

	// 벽 반대쪽 면에서 이만큼 지난 곳에서 탄을 다시 시작해, 같은 면에 다시 맞지 않게 한다
	constexpr float ExitNudge = 0.5f;

	/** Hit이 맞은 표면의 관통 배율(UWDSurfaceSettings). 트레이스가 물리 재질을 돌려줘야 한다. */
	float GetPenetrationScale(const FHitResult& Hit)
	{
		return FMath::Max(UWDSurfaceSettings::GetInfo(Hit.PhysMaterial.Get()).PenetrationScale, 0.05f);
	}

	bool FindWallExit(UPrimitiveComponent& Wall, const FVector& Entry, const FVector& Direction, float MaxThickness, FHitResult& OutExit)
	{
		if (MaxThickness <= 0.f || Wall.ComponentHasTag(ImpenetrableTag))
		{
			return false;
		}
		// 탄이 닿을 수 있는 가장 깊은 지점에서 되짚는다. 벽 안에서 시작하면 면을 못 찾으므로 너무 두껍다고 본다
		FCollisionQueryParams Params(SCENE_QUERY_STAT(WDWallExit), true);
		Params.bReturnPhysicalMaterial = true;
		return Wall.LineTraceComponent(OutExit, Entry + Direction * MaxThickness, Entry, Params);
	}

	FHitResult TraceBullet(const UWorld& World, const AActor* Shooter, const AWDWeapon& Weapon, const FVector& Start, const FVector& Direction,
		TArray<FHitResult>* OutWallHits, EWDAttack Attack)
	{
		const FVector End = Start + Direction * Weapon.GetMaxRange(Attack);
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
				// 빗나감도 보내, 다른 머신이 다시 추적할 수 있게 한다
				Hit = FHitResult(nullptr, nullptr, End, Direction);
				break;
			}

			// 관통력은 재질 배율을 곱한 두께로 줄어든다: 물렁한 재질은 같은 관통력으로 더 두껍게 뚫는다
			FHitResult Exit;
			UPrimitiveComponent* WallComponent = Hit.GetComponent();
			const bool bWall = !Cast<APawn>(Hit.GetActor());
			const float Scale = GetPenetrationScale(Hit);
			if (!bWall || Wall >= MaxWalls || !WallComponent || !FindWallExit(*WallComponent, Hit.ImpactPoint, Direction, DepthLeft / Scale, Exit))
			{
				break;
			}
			if (OutWallHits)
			{
				OutWallHits->Add(Hit);
				OutWallHits->Add(Exit);
			}
			DepthLeft -= FVector::Dist(Hit.ImpactPoint, Exit.ImpactPoint) * Scale;
			From = Exit.ImpactPoint + Direction * ExitNudge;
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
		Params.bReturnPhysicalMaterial = true;
		const FCollisionObjectQueryParams WorldOnly(FCollisionObjectQueryParams::InitType::AllStaticObjects);

		FVector From = Start;
		for (int32 Wall = 0; ; ++Wall)
		{
			FHitResult Hit;
			if (!World.LineTraceSingleByObjectType(Hit, From, End, WorldOnly, Params))
			{
				return true;
			}
			FHitResult Exit;
			UPrimitiveComponent* WallComponent = Hit.GetComponent();
			const float Scale = GetPenetrationScale(Hit);
			if (Wall >= MaxWalls || !WallComponent || !FindWallExit(*WallComponent, Hit.ImpactPoint, Direction, (MaxThickness - OutThickness) / Scale, Exit))
			{
				return false;
			}
			OutThickness += FVector::Dist(Hit.ImpactPoint, Exit.ImpactPoint) * Scale;
			From = Exit.ImpactPoint + Direction * ExitNudge;
		}
	}

	bool IsTargetWhereShooterSawIt(const AWDCharacter* Shooter, const FHitResult& Hit)
	{
		const AActor* Target = Hit.GetActor();
		if (!Shooter || !Target)
		{
			return false;
		}

		// 캐릭터는 사수가 본 대로, 즉 왕복 1회 전에 그 자리에 있었어야 한다
		if (const AWDCharacter* TargetCharacter = Cast<AWDCharacter>(Target))
		{
			const UWDLagCompensation* LagCompensation = Shooter->GetWorld()->GetSubsystem<UWDLagCompensation>();
			const AWDPlayerState* ShooterState = Shooter->GetWDPlayerState();
			const float PingSeconds = ShooterState ? ShooterState->GetPingInMilliseconds() / 1000.f : 0.f;
			return !LagCompensation || LagCompensation->IsPointOnTarget(TargetCharacter, Hit.ImpactPoint, PingSeconds);
		}

		// 그 외에는 서버 위치와 대략 맞으면 된다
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
