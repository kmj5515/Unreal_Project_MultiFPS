// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "AIController.h"
#include "Perception/AIPerceptionTypes.h"
#include "WDBotController.generated.h"

class AWDCharacter;
class AWDGameState;
class AWDVehiclePawn;
class AWDWheeledVehicle;
class UAISenseConfig_Damage;
class UAISenseConfig_Hearing;
class UAISenseConfig_Sight;

/**
 * A server-side squadmate that plays as a soldier: it has a PlayerState, a team and a squad like a player, and the
 * game mode spawns it, scores it and respawns it the same way.
 *
 * It thinks on a ThinkInterval timer while it has a living character and the match is on, and stops otherwise:
 * - Target: the nearest enemy it can see, downed ones last. Sight reports every pawn; the team check happens here
 *   against live PlayerState teams, as a pawn's team is set after it spawns.
 * - Weapon: after ReactionTime on a target it fires in bursts. Its aim leads the target and allows for the
 *   bullet's drop, and wanders in a cone that narrows from AimErrorAngle to SettledAimErrorAngle the longer it
 *   keeps the same target. It reloads when out of targets and switches weapon when the held one is empty.
 * - Alerts: an enemy that hurts it, or gunfire and blasts it hears, it cannot see turn it toward where they came
 *   from for AlertMemory, so its sight can pick the enemy up. Getting hurt sends it there unless a player leads
 *   it; a noise does too when within InvestigateDistance.
 * - Movement: with a target it holds and shoots. Otherwise it follows an alert as above, follows its squad leader
 *   if a player leads, or heads to a random point in the active zone.
 * - Vehicles: it boards the vehicle its squad leader rides when one is near and has a free passenger seat, and gets
 *   out once the leader has. A bot leading its squad, or in none, drives a free team ground vehicle to a zone that
 *   is far away: it waits for squadmates to board, steers along a navmesh path, and gets out at the zone, when an
 *   enemy comes close or when it is hurt. Aircraft are not flown.
 * - Revives: with no enemy within ReviveAbortDistance it walks to the nearest downed teammate within
 *   ReviveSearchRadius that nobody is reviving and holds the revive like a player, breaking off when an enemy
 *   comes that close or it is hurt. Enemies farther off do not stop it.
 */
UCLASS(Config = Game)
class MULTIFPS_API AWDBotController : public AAIController
{
	GENERATED_BODY()

public:
	AWDBotController(const FObjectInitializer& ObjectInitializer = FObjectInitializer::Get());

	/** The bot's PlayerState team, so perception and teams agree with the players. */
	virtual FGenericTeamId GetGenericTeamId() const override;

	virtual FVector GetFocalPointOnActor(const AActor* Actor) const override;

	virtual void OnMoveCompleted(FAIRequestID RequestID, const FPathFollowingResult& Result) override;

	/** Its soldier, also while it drives a vehicle and possesses that instead. */
	AWDCharacter* GetBotCharacter() const { return OwnedCharacter.Get(); }

	/** Server: gets its soldier out of any vehicle, so the vehicle stays when the bot leaves. */
	void LeaveVehicle();

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void OnPossess(APawn* InPawn) override;
	virtual void OnUnPossess() override;

	/** How often the bot picks a target, works its trigger and repaths. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Bot")
	float ThinkInterval = 0.25f;

	/** How long the bot looks at a new target before it shoots. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Bot|Combat")
	float ReactionTime = 0.4f;

	/** Half-angle, in degrees, of the cone its aim wanders in on a new target. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Bot|Combat")
	float AimErrorAngle = 2.5f;

	/** The cone's half-angle after AimSettleTime of shooting at the same target. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Bot|Combat")
	float SettledAimErrorAngle = 0.6f;

	UPROPERTY(Config, EditDefaultsOnly, Category = "Bot|Combat")
	float AimSettleTime = 2.f;

	/** Height above a target's origin it aims at. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Bot|Combat")
	float AimHeight = 30.f;

	/** Farthest target it shoots at. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Bot|Combat")
	float MaxEngageDistance = 15000.f;

	/** How far it sees. Sight is lost a little farther out. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Bot|Senses")
	float SightRadius = 15000.f;

	/** How long it keeps turning toward an enemy it was hurt by or heard but cannot see. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Bot|Senses")
	float AlertMemory = 8.f;

	/** It goes to look at a noise this close; farther ones it only turns toward. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Bot|Senses")
	float InvestigateDistance = 5000.f;

	/** How close to an alert's source it goes. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Bot|Senses")
	float InvestigateRadius = 800.f;

	/** For this long after it is hurt it counts as under fire: it breaks off a revive and a driver gets out. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Bot|Senses")
	float UnderFireTime = 3.f;

	/** How long an automatic weapon's trigger stays down, and the pause after. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Bot|Combat")
	float BurstDuration = 0.5f;

	UPROPERTY(Config, EditDefaultsOnly, Category = "Bot|Combat")
	float BurstPause = 0.4f;

	/** It stays put while its leader is this close, and goes to within FollowRadius of them otherwise. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Bot|Movement")
	float FollowDistance = 1000.f;

	UPROPERTY(Config, EditDefaultsOnly, Category = "Bot|Movement")
	float FollowRadius = 500.f;

	/** How long it waits at a spot in the zone before moving to another. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Bot|Movement")
	FVector2D WanderPause = FVector2D(2.f, 6.f);

	/** How far it goes to revive a downed teammate. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Bot|Revive")
	float ReviveSearchRadius = 3000.f;

	/** An enemy it sees this close comes before a revive, and stops one in progress. Farther ones are ignored until the teammate is up. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Bot|Revive")
	float ReviveAbortDistance = 1500.f;

	/** A zone at least this far away is worth driving to. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Bot|Vehicle")
	float DriveMinDistance = 15000.f;

	/** How far it walks to a vehicle to drive, and how often it looks for one. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Bot|Vehicle")
	float VehicleSearchRadius = 5000.f;

	UPROPERTY(Config, EditDefaultsOnly, Category = "Bot|Vehicle")
	float VehicleSearchInterval = 3.f;

	/** How far it walks to its leader's vehicle to ride along. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Bot|Vehicle")
	float BoardSearchRadius = 3000.f;

	/** It gets in from this close to a vehicle's body, like a player's enter range. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Bot|Vehicle")
	float BoardRange = 300.f;

	/** How long a new driver waits for squadmates walking to the vehicle. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Bot|Vehicle")
	float BoardWaitTime = 10.f;

	/** How often a driver steers, faster than it thinks. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Bot|Vehicle")
	float DriveInterval = 0.1f;

	/** Cruising speed in cm/s, lowered for turns and for the last stretch. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Bot|Vehicle")
	float DriveSpeed = 1500.f;

	/** It steers toward the path point this far ahead. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Bot|Vehicle")
	float DriveLookAhead = 1200.f;

	/** Angle off the nose, in degrees, that takes full steering. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Bot|Vehicle")
	float MaxSteerAngle = 35.f;

	UPROPERTY(Config, EditDefaultsOnly, Category = "Bot|Vehicle")
	float DriveRepathInterval = 3.f;

	/**
	 * Navmesh is built only around navigation invokers: the pawn a bot controls (on foot or driving) and the active
	 * zone. A path to somewhere farther ends at the edge of what is built and goes on as the bot moves (repaths).
	 */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Bot|Navigation", meta = (Units = "cm"))
	float NavigationRadius = 6000.f;

	/** Built navmesh is dropped once the bot is this far away. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Bot|Navigation", meta = (Units = "cm"))
	float NavigationRemovalRadius = 8000.f;

	/** A driver stops and gets out this far outside the zone's radius. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Bot|Vehicle")
	float ArriveDistance = 2000.f;

	/** A driver stops and gets out to fight an enemy it sees this close. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Bot|Vehicle")
	float BailDistance = 4000.f;

	/** It gets out once the vehicle is below this speed in cm/s. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Bot|Vehicle")
	float ExitSpeed = 200.f;

	/** A driver held below walking pace this long backs up for ReverseTime. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Bot|Vehicle")
	float StuckTime = 2.5f;

	UPROPERTY(Config, EditDefaultsOnly, Category = "Bot|Vehicle")
	float ReverseTime = 1.5f;

	/** A driver that gets no closer to the zone for this long gets out and walks. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Bot|Vehicle")
	float GiveUpTime = 15.f;

	UPROPERTY(VisibleAnywhere, Category = "Bot")
	TObjectPtr<UAISenseConfig_Sight> SightConfig;

	UPROPERTY(VisibleAnywhere, Category = "Bot")
	TObjectPtr<UAISenseConfig_Hearing> HearingConfig;

	UPROPERTY(VisibleAnywhere, Category = "Bot")
	TObjectPtr<UAISenseConfig_Damage> DamageConfig;

private:
	AWDGameState* GetWDGameState() const;

	/** Tracks the soldier it possesses, which it keeps while it possesses a vehicle. */
	void SetOwnedCharacter(AWDCharacter* NewCharacter);

	/** Thinks while it has a living character in a running match. */
	void UpdateThinking();
	void Think();
	void StopActing();

	void UpdateTarget();
	void UpdateWeapon();
	void UpdateMovement();

	/** Turns toward and goes to look at an alert's source. False when it has no alert to act on. */
	bool UpdateInvestigation();
	bool HasAlert() const;
	bool IsUnderFire() const;
	/** Remembers where an enemy it cannot see was hurting it from, or a noise came from. */
	void Alert(const FVector& Location, bool bFromDamage);

	/** Walks to a downed teammate and revives them. False when there is nobody to revive or an enemy comes first. */
	bool UpdateRevive();
	/** The closest downed teammate within ReviveSearchRadius that nobody is reviving. */
	AWDCharacter* FindTeammateToRevive() const;

	/** Walks to and gets into a vehicle to ride or drive. False when it has none to board. */
	bool UpdateBoarding();
	/** A passenger gets out once its leader is no longer aboard. */
	void UpdateRiding();

	/** The vehicle it possesses as driver. */
	AWDVehiclePawn* GetDrivenVehicle() const;
	void StartDriving();
	void StopDriving();
	/** Steers a driven ground vehicle on the DriveTimer. */
	void Drive();
	void SetDriveInput(AWDWheeledVehicle* Vehicle, float Throttle, float Brake, float Steering, bool bHandbrake) const;
	void UpdateDrivePath(const FVector& Start, const FVector& Goal);

	/** Its leader's vehicle when that is near and has a free passenger seat. */
	AWDVehiclePawn* FindLeaderVehicle() const;
	/** The closest free team ground vehicle within VehicleSearchRadius. */
	AWDWheeledVehicle* FindVehicleToDrive() const;
	bool CanDrive(const AWDWheeledVehicle* Vehicle) const;
	/** It leads its squad (or has none), follows no player and the active zone is far away. */
	bool ShouldDriveToZone() const;
	/** A squadmate on foot near Vehicle may still get in. */
	bool IsSquadmateComing(const AWDVehiclePawn* Vehicle) const;

	/** Its squad leader's soldier when that is someone else and alive. */
	AWDCharacter* GetSquadLeaderCharacter() const;

	/** The squad leader's character, if a player leads its squad and is alive. */
	AWDCharacter* GetLeaderToFollow() const;

	bool IsEnemy(const AWDCharacter* Other) const;
	/** The soldier behind a stimulus: the character itself, a vehicle's driver or a projectile's thrower. */
	static AWDCharacter* GetSoldierBehind(AActor* Actor);
	/** Half-angle of its aim's cone now, narrowing the longer it keeps its target. */
	float GetAimErrorAngle() const;
	void MoveNear(const FVector& Location, float Radius);
	void SetTriggerHeld(bool bHeld);

	UFUNCTION()
	void HandleTargetPerceptionUpdated(AActor* Actor, FAIStimulus Stimulus);

	void HandleCharacterDied(AWDCharacter* DeadCharacter);
	void HandlePhaseChanged(AWDGameState* GameState);
	void HandleZoneChanged(AWDGameState* GameState);

	/** Characters sight currently reports. */
	TArray<TWeakObjectPtr<AWDCharacter>> SeenCharacters;

	TWeakObjectPtr<AWDCharacter> Target;
	double TargetTime = 0.0;
	FVector AimErrorDirection = FVector::ZeroVector;

	FVector AlertLocation = FVector::ZeroVector;
	double AlertTime = -UE_BIG_NUMBER;
	bool bAlertFromDamage = false;
	double DamagedTime = -UE_BIG_NUMBER;
	/** The alert location it last set out for, so a failed path is not retried every think. */
	TOptional<FVector> InvestigateGoal;

	bool bTriggerHeld = false;
	double BurstEndTime = 0.0;
	double NextBurstTime = 0.0;

	bool bMoving = false;
	FVector MoveGoal = FVector::ZeroVector;
	double NextWanderTime = 0.0;

	TWeakObjectPtr<AWDCharacter> OwnedCharacter;

	/** The downed teammate it walks to. */
	TWeakObjectPtr<AWDCharacter> ReviveGoal;
	/** Earliest time to look for someone to revive again, after a teammate could not be reached. */
	double NextReviveSearchTime = 0.0;

	/** The vehicle it walks to, and whether to drive it. */
	TWeakObjectPtr<AWDVehiclePawn> VehicleToBoard;
	bool bBoardAsDriver = false;
	/** Earliest time to look for a vehicle again, after a search or a failed attempt. */
	double NextVehicleSearchTime = 0.0;

	TArray<FVector> DrivePath;
	int32 DrivePathIndex = 0;
	double NextRepathTime = 0.0;
	double BoardDeadline = 0.0;
	double StuckSince = 0.0;
	double ReverseUntil = 0.0;
	double LastProgressTime = 0.0;
	double BestGoalDistance = 0.0;

	FTimerHandle ThinkTimer;
	FTimerHandle DriveTimer;
	FDelegateHandle DiedHandle;
	FDelegateHandle PhaseChangedHandle;
	FDelegateHandle ZoneChangedHandle;
};
