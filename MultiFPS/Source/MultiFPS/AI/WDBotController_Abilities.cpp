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
#include "Weapon/WDSmokeSubsystem.h"
#include "Weapon/WDProjectileWeapon.h"
#include "Weapon/WDWeapon.h"
#include "Weapon/WDWeaponCatalog.h"
#include "MultiFPS.h"

namespace WDBot
{
	// Time an ability is held before use, for the draw
	constexpr double AbilityDrawTime = 0.4;
	// Gives up on an ability that never came to hand
	constexpr double AbilityGiveUpTime = 2.0;
	// Time after a use before going back to the gun, for the throw or the device's recovery
	constexpr double AbilityRecoveryTime = 1.0;
	// Health fraction below which it heals
	constexpr float HurtFraction = 0.6f;
	// It throws a flash or smoke no nearer than this, and goes for a site with them from no farther
	constexpr float MinThrowDistance = 700.f;
	constexpr float SiteThrowDistance = 2500.f;
	// How far past a site's middle, toward the defenders' side, the attackers' smoke goes
	constexpr float SiteSmokeDepth = 800.f;
	// A throw aims this high above the ground at its spot
	constexpr float ThrowSpotHeight = 60.f;
	// It dashes onto a site or to the bomb from no farther than this, and speeds up from this far
	constexpr float DashDistance = 1500.f;
	constexpr float BoostDistance = 3000.f;
	// Looks away from its flash until this long after the fuse
	constexpr double FlashLookAwayMargin = 0.3;

	/** The ground under Location, raised by ThrowSpotHeight, or Location itself over nothing. */
	FVector GetThrowSpot(const UWorld& World, const FVector& Location)
	{
		FHitResult Ground;
		if (World.LineTraceSingleByChannel(Ground, Location + FVector(0.f, 0.f, 300.f), Location - FVector(0.f, 0.f, 1000.f), ECC_Visibility))
		{
			return Ground.Location + FVector(0.f, 0.f, ThrowSpotHeight);
		}
		return Location;
	}

	float GetHealthFraction(const AWDCharacter& Character)
	{
		const AWDPlayerState* WDPlayerState = Character.GetWDPlayerState();
		const UWDAttributeSet* Attributes = WDPlayerState ? WDPlayerState->GetAttributeSet() : nullptr;
		return Attributes && Attributes->GetMaxHealth() > 0.f ? Attributes->GetHealth() / Attributes->GetMaxHealth() : 1.f;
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
		// Aims a throw at its spot afresh each think, as it may be moving
		const AWDProjectileWeapon* Thrown = Cast<AWDProjectileWeapon>(Held);
		FVector AimPoint;
		if (PendingAbilitySpot.IsSet() && Thrown && Held->Slot == PendingAbility.GetValue() && GetThrowAim(*Thrown, PendingAbilitySpot.GetValue(), AimPoint))
		{
			ThrowAimPoint = AimPoint;
			SetFocalPoint(AimPoint, EAIFocusPriority::Gameplay);
		}
		if (!Held || Held->Slot != PendingAbility.GetValue())
		{
			// Not in hand yet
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
			BotCharacter->StartFiring();
			BotCharacter->StopFiring();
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

	// Turns its back on its own flash until it goes off, unless there is someone to shoot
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

	// The last charge puts the ability away by itself; one with charges left stays in hand
	if (ReturnToArmsTime >= 0.0 && Now >= ReturnToArmsTime)
	{
		ReturnToArmsTime = -1.0;
		if (Held && WDWeaponSlots::IsAbility(Held->Slot))
		{
			Equipment->EquipPreviousWeapon();
		}
	}

	// Nothing new once the round is decided: it would only be wasted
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
			// One used at once stays out of the hands: no drawing, no going back to arms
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
	if (!Device.CanUse(*BotCharacter))
	{
		return false;
	}
	if (const AWDHealDevice* Heal = Cast<AWDHealDevice>(&Device))
	{
		if (WDBot::GetHealthFraction(*BotCharacter) < WDBot::HurtFraction)
		{
			// Not in the middle of a fight, unless it is the ultimate
			return !TargetCharacter || Heal->Slot == EWDWeaponSlot::Ultimate;
		}
		// A heal for the team: when a teammate in reach is hurt
		for (TActorIterator<AWDCharacter> It(GetWorld()); Heal->Radius > 0.f && It; ++It)
		{
			const AWDCharacter* Teammate = *It;
			if (Teammate != BotCharacter && !Teammate->IsDead() && Teammate->GetGenericTeamId() == BotCharacter->GetGenericTeamId()
				&& FVector::Dist(Teammate->GetActorLocation(), Situation.Location) <= Heal->Radius
				&& WDBot::GetHealthFraction(*Teammate) < WDBot::HurtFraction)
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
		// Attackers before walking onto the site
		const AWDBombSite* Site = Situation.bAttacker ? GetAttackSite() : nullptr;
		return Site && FVector::Dist(Site->GetActorLocation(), Situation.Location) <= Scan->Radius;
	}
	if (const AWDBarrageDevice* Barrage = Cast<AWDBarrageDevice>(&Device))
	{
		return TargetCharacter && TargetDistance >= 1500.f && TargetDistance <= Barrage->Range;
	}
	if (Cast<AWDShieldDevice>(&Device))
	{
		// Cover against what it holds the site against
		return TargetCharacter && !Situation.bAttacker && TargetDistance >= 800.f;
	}
	// Onto the site, or to the bomb, along the way it goes: a boost from farther off than a dash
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
	// A frag at the target; a flash or smoke at it would blind the bot or hide the target
	if (Thrown.ProjectileClass->IsChildOf<AWDExplosiveProjectile>())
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
		// At an enemy it heard or was hurt by, or onto the site before stepping on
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
		// The site's far side, where defenders watch it from, or cover over the bomb to defuse it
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
	// Not one already smoked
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

	// A flat throw when nothing is in the way, otherwise a lob over it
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

	// The launch lofts the aim by the weapon's angle, so aim that much lower
	FRotator Aim = Velocity.Rotation();
	Aim.Pitch -= Weapon.LaunchLoftAngle;
	OutAimPoint = BotPawn->GetPawnViewLocation() + Aim.Vector() * 1000.f;
	return true;
}
