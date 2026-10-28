// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Abilities/GameplayAbilityTargetTypes.h"
#include "Subsystems/WorldSubsystem.h"
#include "WDBallistics.generated.h"

class AWDCharacter;
class AWDPlayerState;
class AWDTracer;
class AWDWeapon;

/** One pull of the trigger: where the bullets leave and the way each one goes. */
USTRUCT()
struct FWDShot
{
	GENERATED_BODY()

	/** The shooter's eye. */
	UPROPERTY()
	FVector_NetQuantize10 Origin;

	/** One per bullet; several for a shotgun. None for a throw. */
	UPROPERTY()
	TArray<FVector_NetQuantizeNormal> Directions;

	/** Numbers the shooter's shots, so the hits reported later find their shot. */
	UPROPERTY()
	uint32 Id = 0;

	/** Most bullets a shot may have, for the server's record of which ones have hit. */
	static constexpr int32 MaxBullets = 32;
};

/** A ballistic shot sent from the owning client to the server through the fire ability's target data. */
USTRUCT()
struct MULTIFPS_API FWDGameplayAbilityTargetData_Shot : public FGameplayAbilityTargetData
{
	GENERATED_BODY()

	UPROPERTY()
	FWDShot Shot;

	virtual UScriptStruct* GetScriptStruct() const override { return StaticStruct(); }
	virtual FString ToString() const override { return TEXT("FWDGameplayAbilityTargetData_Shot"); }

	bool NetSerialize(FArchive& Ar, UPackageMap* Map, bool& bOutSuccess);
};

template<>
struct TStructOpsTypeTraits<FWDGameplayAbilityTargetData_Shot> : public TStructOpsTypeTraitsBase2<FWDGameplayAbilityTargetData_Shot>
{
	enum
	{
		WithNetSerializer = true,
	};
};

/**
 * Bullets in flight. Each one moves at its weapon's MuzzleVelocity, falls with gravity, and traces the path it
 * covers every frame; the subsystem only ticks while bullets fly.
 *
 * Hits are judged by whoever fired, as with the old hitscan: the owning client flies its own bullets against
 * what it sees and reports each hit through AWDPlayerState::ServerReportBulletHit. The server keeps a record of
 * every shot it accepted and checks a reported hit against it: the point has to lie on that bullet's arc, the
 * bullet must have had time to get there, nothing static may block the arc, and the target has to have been
 * there as the shooter saw it (UWDLagCompensation). Bots and a listen server's own player fly their bullets on
 * the server and apply the hits at once. Every other machine flies the bullets again for tracers and impacts.
 *
 * Tuning: wd.Ballistics.PathTolerance, wd.Ballistics.OriginTolerance, wd.Ballistics.TimeSlack.
 */
UCLASS()
class MULTIFPS_API UWDBallistics : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Deinitialize() override;

	// FTickableGameObject; ticking is switched on only while bullets fly
	virtual ETickableTickType GetTickableTickType() const override;
	virtual void Tick(float DeltaSeconds) override;
	virtual TStatId GetStatId() const override;

	/**
	 * Fires the bullets of Shot from Weapon, held by Shooter.
	 * bJudgeHits: this machine decides what they hit (the shooter's own machine).
	 * bCosmetic: shows tracers and impacts (skipped on a dedicated server).
	 */
	void FireShot(AWDCharacter* Shooter, AWDWeapon* Weapon, const FWDShot& Shot, bool bJudgeHits, bool bCosmetic);

	/** Server: remembers a shot a remote shooter fired, to check the hits it reports. False when the shot starts too far from the shooter. */
	bool RecordShot(AWDCharacter* Shooter, AWDWeapon* Weapon, const FWDShot& Shot);

	/** Server: a remote shooter's bullet hit something. Applies the hit when it matches a recorded shot. */
	void ReportHit(AWDPlayerState* ShooterState, uint32 ShotId, uint8 Bullet, const FHitResult& Hit);

	/** A new id for a shot fired on this machine. */
	uint32 MakeShotId() { return ++LastShotId; }

	/** Where a bullet fired from Origin with Velocity is after Time under GravityZ. */
	static FVector GetPositionAt(const FVector& Origin, const FVector& Velocity, float GravityZ, float Time);

private:
	struct FBullet
	{
		TWeakObjectPtr<AWDCharacter> Shooter;
		TWeakObjectPtr<AWDWeapon> Weapon;
		/** The shooter's vehicle, which its own bullets pass through. */
		TWeakObjectPtr<AActor> IgnoredVehicle;
		TWeakObjectPtr<AWDTracer> Tracer;
		FVector Location = FVector::ZeroVector;
		FVector Velocity = FVector::ZeroVector;
		/** World time Location is for. A bullet fired this frame waits for the next, since its subsystem ticks after the shot. */
		double Time = 0.0;
		/** From the tracer's muzzle to the bullet's true path, closing as the bullet flies off. */
		FVector TracerOffset = FVector::ZeroVector;
		float Distance = 0.f;
		float MaxDistance = 0.f;
		float TraceRadius = 0.f;
		uint32 ShotId = 0;
		uint8 Index = 0;
		/** Hitscan bullets fly straight. */
		bool bFalls = true;
		bool bJudgeHits = false;
		bool bCosmetic = false;
	};

	/** Server: a shot from a remote shooter whose hits have not all come in. */
	struct FShotRecord
	{
		TWeakObjectPtr<AWDPlayerState> ShooterState;
		TWeakObjectPtr<AWDCharacter> Shooter;
		TWeakObjectPtr<AWDWeapon> Weapon;
		FWDShot Shot;
		double Time = 0.0;
		/** Bit per bullet already reported. */
		uint32 ReportedBullets = 0;
	};

	/** Moves Bullet on by DeltaSeconds. False once it has hit something or run out of range. */
	bool StepBullet(FBullet& Bullet, float DeltaSeconds);

	/** Bullet hit something: the impact effects, and the hit itself when this machine judges it. */
	void HandleHit(const FBullet& Bullet, const FHitResult& Hit);

	/** Server: whether Hit could have come from bullet Bullet of Record, flying as the server would have it. */
	bool IsHitOnPath(const FShotRecord& Record, uint8 Bullet, const FHitResult& Hit) const;

	void SetTicking(bool bTicking);

	/** Drops records too old for any of their bullets to still be flying. */
	void PruneRecords();

	TArray<FBullet> Bullets;
	TArray<FShotRecord> Records;
	uint32 LastShotId = 0;
};
