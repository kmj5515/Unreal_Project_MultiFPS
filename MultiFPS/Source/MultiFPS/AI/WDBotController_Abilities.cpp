// Copyright Epic Games, Inc. All Rights Reserved.

#include "AI/WDBotController.h"
#include "Character/WDAgentDefinition.h"
#include "Character/WDCharacter.h"
#include "Comms/WDPingSubsystem.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerStart.h"
#include "Game/WDBomb.h"
#include "AI/WDBotSquad.h"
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
#include "Weapon/WDAtlasDevices.h"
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
	// 벽은 목표 쪽으로 이 거리에 세운다. 목표까지의 절반을 넘지 않는다
	constexpr float WallDistance = 500.f;
	// 조준으로 고르는 장치는 사거리 끝의 대상을 고르지 않는다. 겨누는 동안 서로 움직인다
	constexpr float AimTargetRangeScale = 0.9f;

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
		// 움직일 수 있으므로 판단마다 던질 지점이나 대상을 다시 겨눈다
		const bool bInHand = Held && Held->Slot == PendingAbility.GetValue();
		const AWDProjectileWeapon* Thrown = Cast<AWDProjectileWeapon>(Held);
		const AWDDeviceWeapon* Device = Cast<AWDDeviceWeapon>(Held);
		FVector AimPoint;
		if (PendingAbilitySpot.IsSet() && Thrown && bInHand && GetThrowAim(*Thrown, PendingAbilitySpot.GetValue(), AimPoint))
		{
			ThrowAimPoint = AimPoint;
			SetFocalPoint(AimPoint, EAIFocusPriority::Gameplay);
		}
		else if (Device && bInHand && (PendingAimTarget.IsValid() || PendingAbilitySpot.IsSet()))
		{
			// 장치는 대상의 캡슐 자리나 바닥 지점을 곧장 겨눈다. 장치도 캡슐 자리로 고른다
			ThrowAimPoint = PendingAimTarget.IsValid() ? PendingAimTarget->GetActorLocation() : PendingAbilitySpot.GetValue();
			SetFocalPoint(ThrowAimPoint.GetValue(), EAIFocusPriority::Gameplay);
		}
		const bool bLostAimTarget = PendingAimTarget.IsStale();
		if (!bInHand || bLostAimTarget)
		{
			// 아직 손에 없거나 겨눌 대상이 사라졌다
			if (Now - PendingAbilityTime > WDBot::AbilityGiveUpTime || bLostAimTarget)
			{
				PendingAbility.Reset();
				PendingAbilitySpot.Reset();
				PendingAimTarget.Reset();
				ThrowAimPoint.Reset();
				if (bInHand)
				{
					Equipment->EquipPreviousWeapon();
				}
			}
			return PendingAbility.IsSet();
		}
		// 조준이 돌아가 장치가 그 대상을 고를 때까지 기다린다. 너무 오래 걸리면 포기한다
		const bool bAimed = !PendingAimTarget.IsValid() || (Device && Device->FindAimTarget(*BotCharacter) == PendingAimTarget.Get());
		if (!bAimed && Now - Held->GetLastEquipTime() > WDBot::AbilityDrawTime + WDBot::AbilityGiveUpTime)
		{
			PendingAbility.Reset();
			PendingAimTarget.Reset();
			ThrowAimPoint.Reset();
			Equipment->EquipPreviousWeapon();
			return false;
		}
		if (bAimed && Now - Held->GetLastEquipTime() >= WDBot::AbilityDrawTime)
		{
			UE_LOGF(LogMultiFPS, Verbose, "%ls uses %ls", *GetNameSafe(GetPlayerState<APlayerState>()), *Held->GetName());
			// 조준해 치료하는 장치는 겨눈 팀원이 없으면 자기 치유(우클릭)
			const AWDHealDevice* AimedHeal = Cast<AWDHealDevice>(Held);
			if (AimedHeal && AimedHeal->TargetRange > 0.f && !PendingAimTarget.IsValid() && AimedHeal->CanUseAlternate(*BotCharacter))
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
			PendingAimTarget.Reset();
			ThrowAimPoint.Reset();
			// 시전하는 동안은 무기를 바꿀 수 없다
			ReturnToArmsTime = Now + (Device ? Device->CastTime : 0.0) + WDBot::AbilityRecoveryTime;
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
		const AWDCharacter* AimTarget = nullptr;
		if (Ability && WDWeaponSlots::IsAbility(Ability->Slot) && Ability->GetAmmo() > 0 && WantsToUse(*Ability, Situation, Spot, AimTarget))
		{
			// 지도 지정 능력은 손에 들지 않고 서버에서 그 자리에 바로 쓴다
			if (AWDDeviceWeapon* AtMap = Cast<AWDDeviceWeapon>(Equipment->GetWeapon(Ability->Slot)); AtMap && AtMap->UsesMapTarget())
			{
				if (Spot.IsSet() && AtMap->UseAtMapTarget(*BotCharacter, FVector2D(Spot.GetValue())))
				{
					UE_LOGF(LogMultiFPS, Verbose, "%ls uses %ls", *GetNameSafe(GetPlayerState<APlayerState>()), *Ability->GetName());
					NextAbilityTime = Now + AbilityPause;
				}
				return false;
			}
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
			PendingAimTarget = AimTarget;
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
	// 모이는 동안은 지점용 연막 · 섬광을 아껴 진입할 때 쓴다. 페이크는 그 지점에 써서 진짜처럼 보이게 한다
	if (const FWDBotOrder* Order = Situation.SiteAhead ? GetOrder() : nullptr)
	{
		if (Order->Role == EWDBotRole::Stage)
		{
			Situation.SiteAhead = nullptr;
		}
		else if (Order->Role == EWDBotRole::Fake)
		{
			Situation.SiteAhead = AWDBombSite::FindAt(GetWorld(), Order->Location);
		}
	}
	Situation.SiteDistance = Situation.SiteAhead ? FVector::Dist2D(Situation.Location, Situation.SiteAhead->GetActorLocation()) : 0.f;
	if (Situation.SiteAhead && (Situation.SiteDistance <= SiteRadius || AWDBombSite::FindAt(GetWorld(), Situation.Location)))
	{
		Situation.SiteAhead = nullptr;
	}
	Situation.BombDistance = Situation.Bomb ? FVector::Dist(Situation.Location, Situation.Bomb->GetActorLocation()) : 0.f;
	Situation.bGoingToDefuse = bPlanted && !Situation.bAttacker && Situation.BombDistance > Situation.Bomb->DefuseRange;
	return Situation;
}

bool AWDBotController::WantsToUse(const AWDWeapon& Weapon, const FAbilitySituation& Situation, TOptional<FVector>& OutSpot, const AWDCharacter*& OutAimTarget) const
{
	if (const AWDDeviceWeapon* Device = Cast<AWDDeviceWeapon>(&Weapon))
	{
		return WantsToUseDevice(*Device, Situation, OutSpot, OutAimTarget);
	}
	const AWDProjectileWeapon* Thrown = Cast<AWDProjectileWeapon>(&Weapon);
	return Thrown && Thrown->ProjectileClass && WantsToThrow(*Thrown, Situation, OutSpot);
}

bool AWDBotController::WantsToUseDevice(const AWDDeviceWeapon& Device, const FAbilitySituation& Situation, TOptional<FVector>& OutSpot,
	const AWDCharacter*& OutAimTarget) const
{
	const AWDCharacter* BotCharacter = GetBotCharacter();
	const AWDCharacter* TargetCharacter = Situation.TargetCharacter;
	const float TargetDistance = Situation.TargetDistance;
	// 조준으로 대상이나 자리를 고르는 장치는 지금 겨눈 곳으로 판단하지 않는다. 쓸 곳을 정해 겨눈다
	const AWDShieldDevice* Shield = Cast<AWDShieldDevice>(&Device);
	const AWDFogZoneDevice* FogZone = Cast<AWDFogZoneDevice>(&Device);
	const bool bAimedUse = Device.UsesAimTarget() || (Shield && Shield->PlaceRange > 0.f) || FogZone;
	if (Device.UsesMapTarget())
	{
		// 지도 지정 연막: 던지는 연막과 같은 자리, 사거리 안이고 아직 연막이 없을 때
		const TOptional<FVector> Spot = TargetCharacter ? TOptional<FVector>() : GetSmokeSpot(Situation);
		const UWDSmokeSubsystem* Smoke = GetWorld()->GetSubsystem<UWDSmokeSubsystem>();
		const float Range = Device.GetMapTargetRange();
		if (!Spot.IsSet() || (Range > 0.f && FVector::Dist2D(Situation.Location, Spot.GetValue()) > Range * WDBot::AimTargetRangeScale)
			|| (Smoke && Smoke->FindCloud(Spot.GetValue())))
		{
			return false;
		}
		OutSpot = Spot;
		return true;
	}
	if (!bAimedUse && !Device.CanUse(*BotCharacter) && !Device.CanUseAlternate(*BotCharacter))
	{
		return false;
	}
	if (FogZone)
	{
		// 공격은 지점에 들어서기 전 지점에, 수비는 싸우는 적 쪽에 깔아 상대의 정보를 끊는다
		const FVector* Where = nullptr;
		FVector SiteLocation;
		FVector TargetLocation;
		if (Situation.SiteAhead && Situation.SiteDistance <= FogZone->PlaceRange * WDBot::AimTargetRangeScale)
		{
			SiteLocation = Situation.SiteAhead->GetActorLocation();
			Where = &SiteLocation;
		}
		else if (!Situation.bAttacker && TargetCharacter && TargetDistance <= FogZone->PlaceRange * WDBot::AimTargetRangeScale)
		{
			TargetLocation = TargetCharacter->GetActorLocation();
			Where = &TargetLocation;
		}
		if (!Where)
		{
			return false;
		}
		FHitResult Ground;
		FCollisionQueryParams Params(SCENE_QUERY_STAT(WDBotFogSpot), false, BotCharacter);
		if (!GetWorld()->LineTraceSingleByChannel(Ground, *Where + FVector(0.f, 0.f, 200.f), *Where - FVector(0.f, 0.f, 500.f), ECC_Visibility, Params))
		{
			return false;
		}
		OutSpot = Ground.Location + FVector(0.f, 0.f, 5.f);
		return true;
	}
	if (const AWDReviveDevice* Revive = Cast<AWDReviveDevice>(&Device))
	{
		// 싸우는 중에는 시전하지 않는다
		OutAimTarget = TargetCharacter ? nullptr : FindTeammateFor(Revive->Range * WDBot::AimTargetRangeScale, true);
		return OutAimTarget != nullptr;
	}
	if (const AWDHealDevice* Heal = Cast<AWDHealDevice>(&Device))
	{
		if (GetHealthFraction(*BotCharacter) < WDBot::HurtFraction)
		{
			// 전투 중에는 쓰지 않는다. 궁극기는 예외
			return (!TargetCharacter || Heal->Slot == EWDWeaponSlot::Ultimate) && (!Heal->UsesAimTarget() || Heal->CanUseAlternate(*BotCharacter));
		}
		// 조준 치유: 보이는 다친 팀원을 겨눠 치료한다
		if (Heal->UsesAimTarget())
		{
			OutAimTarget = TargetCharacter ? nullptr : FindTeammateFor(Heal->TargetRange * WDBot::AimTargetRangeScale, false);
			return OutAimTarget != nullptr;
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
	if (Shield)
	{
		// 지점을 지키는 상대에 대한 엄폐
		if (!TargetCharacter || Situation.bAttacker || TargetDistance < 800.f)
		{
			return false;
		}
		if (Shield->PlaceRange > 0.f)
		{
			// 목표와의 사이 바닥에 시선을 가로질러 세운다
			const FVector Toward = (TargetCharacter->GetActorLocation() - Situation.Location).GetSafeNormal2D();
			const float Distance = FMath::Min3(WDBot::WallDistance, TargetDistance * 0.5f, Shield->PlaceRange * WDBot::AimTargetRangeScale);
			const FVector Above = Situation.Location + Toward * Distance;
			FHitResult Ground;
			FCollisionQueryParams Params(SCENE_QUERY_STAT(WDBotWallSpot), false, BotCharacter);
			if (!GetWorld()->LineTraceSingleByChannel(Ground, Above, Above - FVector(0.f, 0.f, 500.f), ECC_Visibility, Params))
			{
				return false;
			}
			OutSpot = Ground.Location + FVector(0.f, 0.f, 5.f);
		}
		return true;
	}
	// 연막 잠행은 자기 연막 안에서 움직일 때
	if (Cast<AWDSmokeStealthDevice>(&Device))
	{
		const UWDSmokeSubsystem* Smoke = GetWorld()->GetSubsystem<UWDSmokeSubsystem>();
		return bMoving && Smoke && BotCharacter->GetPlayerState() && Smoke->FindCloud(Situation.Location, BotCharacter->GetPlayerState())
			&& !BotCharacter->IsSmokeStealthed();
	}
	// 폭주는 싸움이 붙으면 바로, 아니면 가속처럼 구역으로 가는 길에
	const bool bSurge = Cast<AWDSurgeDevice>(&Device) != nullptr;
	if (bSurge && TargetCharacter)
	{
		return true;
	}
	// 가는 길에 지점이나 폭탄으로 돌진한다. 대시보다 먼 거리에서 가속한다
	const float MoveAbilityDistance = Cast<AWDBoostDevice>(&Device) || bSurge ? WDBot::BoostDistance : Cast<AWDDashDevice>(&Device) ? WDBot::DashDistance : 0.f;
	if (MoveAbilityDistance > 0.f)
	{
		return !TargetCharacter && bMoving
			&& ((Situation.SiteAhead && Situation.SiteDistance <= MoveAbilityDistance) || (Situation.bGoingToDefuse && Situation.BombDistance <= MoveAbilityDistance));
	}
	return false;
}

const AWDCharacter* AWDBotController::FindTeammateFor(float Range, bool bDead) const
{
	const AWDCharacter* BotCharacter = GetBotCharacter();
	const FVector Eye = BotCharacter->GetPawnViewLocation();
	const AWDCharacter* Best = nullptr;
	float BestHealth = WDBot::HurtFraction;
	for (TActorIterator<AWDCharacter> It(GetWorld()); It; ++It)
	{
		// 되살릴 시체는 장치와 같은 기준: 죽었고 플레이어가 붙어 있다
		const AWDCharacter* Teammate = *It;
		if (Teammate == BotCharacter || Teammate->IsDead() != bDead || (bDead && !Teammate->GetPlayerState())
			|| Teammate->GetGenericTeamId() != BotCharacter->GetGenericTeamId() || FVector::Dist(Teammate->GetActorLocation(), Eye) > Range)
		{
			continue;
		}
		const float Health = bDead ? 0.f : GetHealthFraction(*Teammate);
		if (bDead ? Best != nullptr : Health >= BestHealth)
		{
			continue;
		}
		FHitResult Blocked;
		FCollisionQueryParams Params(SCENE_QUERY_STAT(WDBotTeammateSight), false, BotCharacter);
		Params.AddIgnoredActor(Teammate);
		if (!GetWorld()->LineTraceSingleByChannel(Blocked, Eye, Teammate->GetActorLocation(), ECC_Visibility, Params))
		{
			Best = Teammate;
			BestHealth = Health;
		}
	}
	return Best;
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
		Spot = GetSmokeSpot(Situation);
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

TOptional<FVector> AWDBotController::GetSmokeSpot(const FAbilitySituation& Situation) const
{
	const AWDBombSite* SiteAhead = Situation.SiteAhead;
	FVector DefendersCenter;
	if (SiteAhead && Situation.SiteDistance <= WDBot::SiteThrowDistance && GetStartsCenter(AWDGameState::DefenseStartTag, DefendersCenter))
	{
		const FVector SiteLocation = SiteAhead->GetActorLocation();
		return SiteLocation + (DefendersCenter - SiteLocation).GetSafeNormal2D() * WDBot::SiteSmokeDepth;
	}
	if (Situation.bGoingToDefuse && Situation.BombDistance <= WDBot::SiteThrowDistance)
	{
		return Situation.Bomb->GetActorLocation();
	}
	return {};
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
