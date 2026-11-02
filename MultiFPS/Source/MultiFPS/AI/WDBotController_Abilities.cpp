// Copyright Epic Games, Inc. All Rights Reserved.

#include "AI/WDBotController.h"
#include "Character/WDAgentDefinition.h"
#include "Character/WDCharacter.h"
#include "Comms/WDPingSubsystem.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerStart.h"
#include "Game/WDBomb.h"
#include "Game/WDBombSite.h"
#include "Game/WDGameMode.h"
#include "Game/WDGameState.h"
#include "GameFramework/ProjectileMovementComponent.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "Navigation/PathFollowingComponent.h"
#include "NavigationSystem.h"
#include "Perception/AIPerceptionComponent.h"
#include "Perception/AISense_Damage.h"
#include "Perception/AISense_Hearing.h"
#include "Perception/AISense_Sight.h"
#include "Perception/AISenseConfig_Damage.h"
#include "Perception/AISenseConfig_Hearing.h"
#include "Perception/AISenseConfig_Sight.h"
#include "Player/WDPlayerState.h"
#include "TimerManager.h"
#include "AbilitySystem/WDAttributeSet.h"
#include "Weapon/WDAgentDevices.h"
#include "Weapon/WDEquipmentComponent.h"
#include "Weapon/WDExplosiveProjectile.h"
#include "Weapon/WDFlashProjectile.h"
#include "Weapon/WDSmokeProjectile.h"
#include "Weapon/WDSlowProjectile.h"
#include "Weapon/WDSmokeSubsystem.h"
#include "Weapon/WDProjectileWeapon.h"
#include "Weapon/WDWeapon.h"
#include "Weapon/WDWeaponCatalog.h"
#include "MultiFPS.h"

namespace WDBot
{
	// 능력을 쓰기 전 꺼내는 데 드는 시간
	constexpr double AbilityDrawTime = 0.4;
	// 손에 들어오지 않는 능력은 포기한다
	constexpr double AbilityGiveUpTime = 2.0;
	// 사용 후 총으로 돌아가기까지의 시간. 던지는 동작이나 장치 회복용
	constexpr double AbilityRecoveryTime = 1.0;
	// 이 체력 비율 아래에서 치유한다
	constexpr float HurtFraction = 0.6f;
	// 섬광이나 연막은 이보다 가까이 던지지 않으며, 이 이내에서만 지점으로 가서 쓴다
	constexpr float MinThrowDistance = 700.f;
	constexpr float SiteThrowDistance = 2500.f;
	// 공격의 연막이 지점 중앙에서 수비 쪽으로 얼마나 더 넘어가는지
	constexpr float SiteSmokeDepth = 800.f;
	// 던질 때 지점 위 지면에서 이만큼 높이 겨눈다
	constexpr float ThrowSpotHeight = 60.f;
	// 이보다 가까울 때만 지점이나 폭탄으로 돌진하고, 이 거리부터 속도를 높인다
	constexpr float DashDistance = 1500.f;
	constexpr float BoostDistance = 3000.f;
	// 섬광은 신관이 터진 뒤 이 시간까지 시선을 돌린다
	constexpr double FlashLookAwayMargin = 0.3;

	/** Location 아래 지면에 ThrowSpotHeight를 더한 위치. 아래가 비어 있으면 Location 그대로. */
	FVector GetThrowSpot(const UWorld& World, const FVector& Location)
	{
		FHitResult Ground;
		if (World.LineTraceSingleByChannel(Ground, Location + FVector(0.f, 0.f, 300.f), Location - FVector(0.f, 0.f, 1000.f), ECC_Visibility))
		{
			return Ground.Location + FVector(0.f, 0.f, ThrowSpotHeight);
		}
		return Location;
	}
}

bool AWDBotController::UpdateAbilities()
{
	AWDCharacter* BotCharacter = GetBotCharacter();
	UWDEquipmentComponent* Equipment = BotCharacter->GetEquipment();
	const AWDWeapon* Held = Equipment->GetCurrentWeapon();
	const double Now = GetWorld()->GetTimeSeconds();

	if (PendingAbility.IsSet())
	{
		// 움직일 수 있으므로 판단마다 던질 지점을 다시 겨눈다
		const AWDProjectileWeapon* Thrown = Cast<AWDProjectileWeapon>(Held);
		FVector AimPoint;
		if (PendingAbilitySpot.IsSet() && Thrown && Held->Slot == PendingAbility.GetValue() && GetThrowAim(*Thrown, PendingAbilitySpot.GetValue(), AimPoint))
		{
			ThrowAimPoint = AimPoint;
			SetFocalPoint(AimPoint, EAIFocusPriority::Gameplay);
		}
		if (!Held || Held->Slot != PendingAbility.GetValue())
		{
			// 아직 손에 없다
			if (Now - PendingAbilityTime > WDBot::AbilityGiveUpTime)
			{
				PendingAbility.Reset();
				PendingAbilitySpot.Reset();
				ThrowAimPoint.Reset();
			}
			return PendingAbility.IsSet();
		}
		if (Now - Held->GetLastEquipTime() >= WDBot::AbilityDrawTime)
		{
			UE_LOGF(LogMultiFPS, Verbose, "%ls uses %ls", *GetNameSafe(GetPlayerState<APlayerState>()), *Held->GetName());
			// 조준해 치료하는 장치로는 자기 치유만 한다(우클릭)
			const AWDHealDevice* AimedHeal = Cast<AWDHealDevice>(Held);
			if (AimedHeal && AimedHeal->TargetRange > 0.f && AimedHeal->CanUseAlternate(*BotCharacter))
			{
				Equipment->GetCurrentWeapon()->HandleAltInput(*BotCharacter);
			}
			else
			{
				BotCharacter->StartFiring();
				BotCharacter->StopFiring();
			}
			if (Thrown && Thrown->ProjectileClass && Thrown->ProjectileClass->IsChildOf<AWDFlashProjectile>() && PendingAbilitySpot.IsSet())
			{
				FlashSpot = PendingAbilitySpot.GetValue();
				LookAwayEndTime = Now + GetDefault<AWDProjectile>(Thrown->ProjectileClass)->FuseTime + WDBot::FlashLookAwayMargin;
			}
			PendingAbility.Reset();
			PendingAbilitySpot.Reset();
			ThrowAimPoint.Reset();
			ReturnToArmsTime = Now + WDBot::AbilityRecoveryTime;
			NextAbilityTime = Now + AbilityPause;
		}
		return true;
	}

	// 쏠 대상이 없으면 자기 섬광이 터질 때까지 등을 돌린다
	if (LookAwayEndTime >= 0.0)
	{
		if (Now >= LookAwayEndTime)
		{
			LookAwayEndTime = -1.0;
		}
		else if (!Target.IsValid())
		{
			const FVector Location = BotCharacter->GetActorLocation();
			SetFocalPoint(Location + (Location - FlashSpot).GetSafeNormal2D() * 1000.f, EAIFocusPriority::Gameplay);
		}
	}

	// 마지막 충전은 능력이 스스로 집어넣고, 충전이 남은 것은 손에 든 채 둔다
	if (ReturnToArmsTime >= 0.0 && Now >= ReturnToArmsTime)
	{
		ReturnToArmsTime = -1.0;
		if (Held && WDWeaponSlots::IsAbility(Held->Slot))
		{
			Equipment->EquipPreviousWeapon();
		}
	}

	// 라운드가 결정된 뒤에는 쓰지 않는다. 낭비일 뿐이다
	const AWDGameState* WDGameState = GetWDGameState();
	const bool bCombat = WDGameState && WDGameState->GetRound().Phase == EWDRoundPhase::Combat;
	if (!bCombat || !BotCharacter->CanUseWeapons() || Now < NextAbilityTime || ReturnToArmsTime >= 0.0)
	{
		return false;
	}
	const FAbilitySituation Situation = GetAbilitySituation();
	for (const AWDWeapon* Ability : Equipment->GetWeapons())
	{
		TOptional<FVector> Spot;
		if (Ability && WDWeaponSlots::IsAbility(Ability->Slot) && Ability->GetAmmo() > 0 && WantsToUse(*Ability, Situation, Spot))
		{
			// 즉시 사용 능력은 손에 들지 않는다. 꺼내기도 총으로 복귀도 없다
			if (const AWDDeviceWeapon* AtOnce = Cast<AWDDeviceWeapon>(Ability); AtOnce && AtOnce->bUseAtOnce)
			{
				if (BotCharacter->UseDeviceAtOnce(*AtOnce))
				{
					UE_LOGF(LogMultiFPS, Verbose, "%ls uses %ls", *GetNameSafe(GetPlayerState<APlayerState>()), *Ability->GetName());
					NextAbilityTime = Now + AbilityPause;
				}
				return false;
			}
			SetTriggerHeld(false);
			Equipment->EquipSlot(static_cast<int32>(Ability->Slot));
			PendingAbility = Ability->Slot;
			PendingAbilitySpot = Spot;
			PendingAbilityTime = Now;
			return true;
		}
	}
	return false;
}

AWDBotController::FAbilitySituation AWDBotController::GetAbilitySituation() const
{
	FAbilitySituation Situation;
	Situation.Location = GetBotCharacter()->GetActorLocation();
	Situation.TargetCharacter = Target.Get();
	Situation.TargetDistance = Situation.TargetCharacter ? FVector::Dist(Situation.Location, Situation.TargetCharacter->GetActorLocation()) : 0.f;
	const AWDGameState* WDGameState = GetWDGameState();
	const AWDPlayerState* WDPlayerState = GetPlayerState<AWDPlayerState>();
	Situation.bAttacker = WDGameState && WDPlayerState && WDGameState->IsAttacking(WDPlayerState->GetTeamIndex());
	Situation.Bomb = WDGameState ? WDGameState->GetBomb() : nullptr;
	const bool bPlanted = Situation.Bomb && Situation.Bomb->GetState() == EWDBombState::Planted;
	Situation.SiteAhead = Situation.bAttacker && !bPlanted ? GetAttackSite() : nullptr;
	Situation.SiteDistance = Situation.SiteAhead ? FVector::Dist2D(Situation.Location, Situation.SiteAhead->GetActorLocation()) : 0.f;
	if (Situation.SiteAhead && (Situation.SiteDistance <= SiteRadius || AWDBombSite::FindAt(GetWorld(), Situation.Location)))
	{
		Situation.SiteAhead = nullptr;
	}
	Situation.BombDistance = Situation.Bomb ? FVector::Dist(Situation.Location, Situation.Bomb->GetActorLocation()) : 0.f;
	Situation.bGoingToDefuse = bPlanted && !Situation.bAttacker && Situation.BombDistance > Situation.Bomb->DefuseRange;
	return Situation;
}

bool AWDBotController::WantsToUse(const AWDWeapon& Weapon, const FAbilitySituation& Situation, TOptional<FVector>& OutSpot) const
{
	if (const AWDDeviceWeapon* Device = Cast<AWDDeviceWeapon>(&Weapon))
	{
		return WantsToUseDevice(*Device, Situation);
	}
	const AWDProjectileWeapon* Thrown = Cast<AWDProjectileWeapon>(&Weapon);
	return Thrown && Thrown->ProjectileClass && WantsToThrow(*Thrown, Situation, OutSpot);
}

bool AWDBotController::WantsToUseDevice(const AWDDeviceWeapon& Device, const FAbilitySituation& Situation) const
{
	const AWDCharacter* BotCharacter = GetBotCharacter();
	const AWDCharacter* TargetCharacter = Situation.TargetCharacter;
	const float TargetDistance = Situation.TargetDistance;
	if (!Device.CanUse(*BotCharacter) && !Device.CanUseAlternate(*BotCharacter))
	{
		return false;
	}
	if (const AWDHealDevice* Heal = Cast<AWDHealDevice>(&Device))
	{
		if (GetHealthFraction(*BotCharacter) < WDBot::HurtFraction)
		{
			// 전투 중에는 쓰지 않는다. 궁극기는 예외
			return !TargetCharacter || Heal->Slot == EWDWeaponSlot::Ultimate;
		}
		// 팀 치유: 범위 안의 팀원이 다쳤을 때
		for (TActorIterator<AWDCharacter> It(GetWorld()); Heal->Radius > 0.f && It; ++It)
		{
			const AWDCharacter* Teammate = *It;
			if (Teammate != BotCharacter && !Teammate->IsDead() && Teammate->GetGenericTeamId() == BotCharacter->GetGenericTeamId()
				&& FVector::Dist(Teammate->GetActorLocation(), Situation.Location) <= Heal->Radius
				&& GetHealthFraction(*Teammate) < WDBot::HurtFraction)
			{
				return true;
			}
		}
		return false;
	}
	if (const AWDScanDevice* Scan = Cast<AWDScanDevice>(&Device))
	{
		if (TargetCharacter)
		{
			return false;
		}
		if (Scan->Radius <= 0.f || HasAlert())
		{
			return true;
		}
		// 공격이 지점에 들어서기 전
		const AWDBombSite* Site = Situation.bAttacker ? GetAttackSite() : nullptr;
		return Site && FVector::Dist(Site->GetActorLocation(), Situation.Location) <= Scan->Radius;
	}
	if (const AWDBarrageDevice* Barrage = Cast<AWDBarrageDevice>(&Device))
	{
		return TargetCharacter && TargetDistance >= 1500.f && TargetDistance <= Barrage->Range;
	}
	if (Cast<AWDShieldDevice>(&Device))
	{
		// 지점을 지키는 상대에 대한 엄폐
		return TargetCharacter && !Situation.bAttacker && TargetDistance >= 800.f;
	}
	// 가는 길에 지점이나 폭탄으로 돌진한다. 대시보다 먼 거리에서 가속한다
	const float MoveAbilityDistance = Cast<AWDBoostDevice>(&Device) ? WDBot::BoostDistance : Cast<AWDDashDevice>(&Device) ? WDBot::DashDistance : 0.f;
	if (MoveAbilityDistance > 0.f)
	{
		return !TargetCharacter && bMoving
			&& ((Situation.SiteAhead && Situation.SiteDistance <= MoveAbilityDistance) || (Situation.bGoingToDefuse && Situation.BombDistance <= MoveAbilityDistance));
	}
	return false;
}

bool AWDBotController::WantsToThrow(const AWDProjectileWeapon& Thrown, const FAbilitySituation& Situation, TOptional<FVector>& OutSpot) const
{
	// 목표에는 수류탄 · 냉기 구체만 쓴다. 섬광이나 연막은 봇을 눈멀게 하거나 목표를 가린다
	if (Thrown.ProjectileClass->IsChildOf<AWDExplosiveProjectile>() || Thrown.ProjectileClass->IsChildOf<AWDSlowProjectile>())
	{
		return Situation.TargetCharacter && Situation.TargetDistance >= 700.f && Situation.TargetDistance <= 2000.f;
	}
	if (Situation.TargetCharacter)
	{
		return false;
	}

	const AWDBombSite* SiteAhead = Situation.SiteAhead;
	const bool bSiteInReach = SiteAhead && Situation.SiteDistance <= WDBot::SiteThrowDistance;
	TOptional<FVector> Spot;
	if (Thrown.ProjectileClass->IsChildOf<AWDFlashProjectile>())
	{
		// 들었거나 피격당한 적, 또는 올라서기 전의 지점
		if (HasAlert())
		{
			Spot = AlertLocation;
		}
		else if (bSiteInReach)
		{
			Spot = SiteAhead->GetActorLocation();
		}
	}
	else if (Thrown.ProjectileClass->IsChildOf<AWDSmokeProjectile>())
	{
		// 수비가 지켜보는 지점의 먼 쪽, 또는 해체할 폭탄 위 엄폐
		FVector DefendersCenter;
		if (bSiteInReach && GetStartsCenter(AWDGameState::DefenseStartTag, DefendersCenter))
		{
			const FVector SiteLocation = SiteAhead->GetActorLocation();
			Spot = SiteLocation + (DefendersCenter - SiteLocation).GetSafeNormal2D() * WDBot::SiteSmokeDepth;
		}
		else if (Situation.bGoingToDefuse && Situation.BombDistance <= WDBot::SiteThrowDistance)
		{
			Spot = Situation.Bomb->GetActorLocation();
		}
	}
	if (!Spot.IsSet())
	{
		return false;
	}
	const FVector ThrowSpot = WDBot::GetThrowSpot(*GetWorld(), Spot.GetValue());
	const UWDSmokeSubsystem* Smoke = GetWorld()->GetSubsystem<UWDSmokeSubsystem>();
	// 이미 연막이 있는 곳은 제외
	if (FVector::Dist(Situation.Location, ThrowSpot) < WDBot::MinThrowDistance
		|| (Thrown.ProjectileClass->IsChildOf<AWDSmokeProjectile>() && Smoke && Smoke->BlocksSight(ThrowSpot, ThrowSpot)))
	{
		return false;
	}
	FVector AimPoint;
	if (!GetThrowAim(Thrown, ThrowSpot, AimPoint))
	{
		return false;
	}
	OutSpot = ThrowSpot;
	return true;
}

bool AWDBotController::GetThrowAim(const AWDProjectileWeapon& Weapon, const FVector& Spot, FVector& OutAimPoint) const
{
	const APawn* BotPawn = GetPawn();
	const AWDProjectile* Projectile = Weapon.ProjectileClass ? GetDefault<AWDProjectile>(Weapon.ProjectileClass) : nullptr;
	if (!BotPawn || !Projectile)
	{
		return false;
	}
	const float GravityScale = Projectile->GetProjectileMovement() ? Projectile->GetProjectileMovement()->ProjectileGravityScale : 1.f;

	// 막는 것이 없으면 직선 투척, 있으면 포물선
	UGameplayStatics::FSuggestProjectileVelocityParameters Params(this, BotPawn->GetPawnViewLocation(), Spot, Weapon.LaunchSpeed);
	Params.OverrideGravityZ = GetWorld()->GetGravityZ() * GravityScale;
	Params.CollisionRadius = 10.f;
	Params.ActorsToIgnore.Add(const_cast<APawn*>(BotPawn));
	FVector Velocity;
	bool bFound = UGameplayStatics::SuggestProjectileVelocity(Params, Velocity);
	if (!bFound)
	{
		Params.bFavorHighArc = true;
		bFound = UGameplayStatics::SuggestProjectileVelocity(Params, Velocity);
	}
	if (!bFound)
	{
		return false;
	}

	// 발사는 무기의 각도만큼 조준을 위로 올리므로 그만큼 낮춰 겨눈다
	FRotator Aim = Velocity.Rotation();
	Aim.Pitch -= Weapon.LaunchLoftAngle;
	OutAimPoint = BotPawn->GetPawnViewLocation() + Aim.Vector() * 1000.f;
	return true;
}
