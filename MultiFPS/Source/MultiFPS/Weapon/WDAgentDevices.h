// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Weapon/WDDeviceWeapon.h"
#include "WDAgentDevices.generated.h"

class AWDProjectile;
class AWDShieldWall;

/** Throws the user a short way in the direction they are moving, or forward when standing still. */
UCLASS()
class MULTIFPS_API AWDDashDevice : public AWDDeviceWeapon
{
	GENERATED_BODY()

public:
	AWDDashDevice();

	virtual void Use(AWDCharacter& User, bool bAuthority) override;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Device", meta = (ClampMin = "0", Units = "cm/s"))
	float DashSpeed = 1800.f;

	/** Upward speed on top, so the dash clears the ground's bumps. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Device", meta = (ClampMin = "0", Units = "cm/s"))
	float DashLift = 250.f;
};

/** Makes the user faster for Duration (UWDCharacterMovementComponent::StartSpeedBoost). Used at once. */
UCLASS()
class MULTIFPS_API AWDBoostDevice : public AWDDeviceWeapon
{
	GENERATED_BODY()

public:
	AWDBoostDevice();

	virtual void Use(AWDCharacter& User, bool bAuthority) override;

	/** Top speed multiplier. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Device", meta = (ClampMin = "1"))
	float SpeedScale = 1.3f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Device", meta = (ClampMin = "0", Units = "s"))
	float Duration = 4.f;
};

/** Heals the user, or every living teammate in sight within Radius, and can top up their armor too. */
UCLASS()
class MULTIFPS_API AWDHealDevice : public AWDDeviceWeapon
{
	GENERATED_BODY()

public:
	AWDHealDevice();

	virtual bool CanUse(const AWDCharacter& User) const override;
	virtual void Use(AWDCharacter& User, bool bAuthority) override;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Device", meta = (ClampMin = "0"))
	float HealAmount = 60.f;

	/** Teammates this close and in sight are healed with the user. 0 heals only the user. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Device", meta = (ClampMin = "0", Units = "cm"))
	float Radius = 0.f;

	/** Armor each one healed has at least afterwards. 0 leaves armor alone. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Device", meta = (ClampMin = "0"))
	float ArmorAmount = 0.f;

protected:
	/** Server. */
	void Heal(AWDCharacter& Target) const;
};

/** Puts a wall (AWDShieldWall) down on the ground in front of the user, facing them, for Lifetime. */
UCLASS()
class MULTIFPS_API AWDShieldDevice : public AWDDeviceWeapon
{
	GENERATED_BODY()

public:
	AWDShieldDevice();

	virtual void Use(AWDCharacter& User, bool bAuthority) override;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Device")
	TSubclassOf<AWDShieldWall> WallClass;

	/** How far in front of the user the wall stands. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Device", meta = (ClampMin = "0", Units = "cm"))
	float PlaceDistance = 250.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Device", meta = (ClampMin = "0", Units = "s"))
	float Lifetime = 20.f;
};

/**
 * Shows enemies on the user's team's minimaps (AWDCharacter::Reveal): those within Radius of the user, or all of them,
 * through walls, once or in several pulses.
 */
UCLASS()
class MULTIFPS_API AWDScanDevice : public AWDDeviceWeapon
{
	GENERATED_BODY()

public:
	AWDScanDevice();

	virtual void Use(AWDCharacter& User, bool bAuthority) override;

	/** Enemies this close to the user are found. 0 finds them anywhere on the map. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Device", meta = (ClampMin = "0", Units = "cm"))
	float Radius = 3000.f;

	/** How long each pulse shows what it found. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Device", meta = (ClampMin = "0", Units = "s"))
	float RevealDuration = 3.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Device", meta = (ClampMin = "1"))
	int32 Pulses = 1;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Device", meta = (ClampMin = "0", Units = "s"))
	float PulseInterval = 2.f;

protected:
	/** Server: one pulse around User. */
	void Pulse(AWDCharacter& User) const;

	void OnPulseTimer();

	TWeakObjectPtr<AWDCharacter> PulsingUser;
	int32 PulsesLeft = 0;
	FTimerHandle PulseTimer;
};

/**
 * Calls shells (ShellClass, set to go off on impact) down on where the user aims, after Delay, scattered within
 * SpreadRadius. They fall from DropHeight above, or from under the roof when there is one.
 */
UCLASS()
class MULTIFPS_API AWDBarrageDevice : public AWDDeviceWeapon
{
	GENERATED_BODY()

public:
	AWDBarrageDevice();

	virtual bool CanUse(const AWDCharacter& User) const override;
	virtual void Use(AWDCharacter& User, bool bAuthority) override;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Device")
	TSubclassOf<AWDProjectile> ShellClass;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Device", meta = (ClampMin = "0", Units = "cm"))
	float Range = 6000.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Device", meta = (ClampMin = "1"))
	int32 Shells = 3;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Device", meta = (ClampMin = "0", Units = "cm"))
	float SpreadRadius = 350.f;

	/** Time from the call to the shells setting off, for those under them to get out. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Device", meta = (ClampMin = "0", Units = "s"))
	float Delay = 1.5f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Device", meta = (ClampMin = "0", Units = "cm"))
	float DropHeight = 2500.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Device", meta = (ClampMin = "0", Units = "cm/s"))
	float ShellSpeed = 4000.f;

protected:
	/** Server: lets the shells go over Target. */
	void DropShells(FVector Target);

	TWeakObjectPtr<AWDCharacter> Caller;
	FTimerHandle DropTimer;
};
