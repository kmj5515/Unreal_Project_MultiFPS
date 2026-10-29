// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "AIController.h"
#include "Perception/AIPerceptionTypes.h"
#include "WDBotController.generated.h"

class AWDBomb;
class AWDBombSite;
class AWDDeviceWeapon;
class AWDProjectileWeapon;
class AWDWeapon;
class APlayerStart;
enum class EWDWeaponSlot : uint8;
class AWDCharacter;
class AWDGameState;
class UAISenseConfig_Damage;
class UAISenseConfig_Hearing;
class UAISenseConfig_Sight;

/**
 * A server-side teammate that plays as a soldier: it has a PlayerState and a team like a player, and the
 * game mode spawns it, scores it and respawns it the same way.
 *
 * It thinks on a ThinkInterval timer while it has a living character and the match is on, and stops otherwise:
 * - Target: the nearest enemy it can see. Sight reports every pawn; the team check happens here
 *   against live PlayerState teams, as a pawn's team is set after it spawns.
 * - Weapon: after ReactionTime on a target it fires in bursts. Its aim wanders in a cone that narrows from
 *   AimErrorAngle to SettledAimErrorAngle the longer it keeps the same target. It reloads when out of targets and switches weapon when the held one is empty.
 * - Abilities: now and then it takes out one of its agent's abilities that suits the moment (WantsToUse) and uses
 *   it once in hand, then goes back to its gun: heals when hurt, scans for enemies it heard or near the site it
 *   takes, a shield or a frag or the barrage at a target, the ultimate when it is charged. With no target in sight it
 *   lobs a flash at an enemy it heard or onto the site it is about to take, and looks away until it goes off; smokes
 *   the far side of the site it takes, or the planted bomb it goes to defuse; and dashes onto that site or to the bomb.
 * - Alerts: an enemy that hurts it, or gunfire and blasts it hears, it cannot see turn it toward where they came
 *   from for AlertMemory, so its sight can pick the enemy up. Getting hurt sends it there unless a player leads
 *   it; a noise does too when within InvestigateDistance.
 * - Movement: with a target it holds and shoots. Otherwise it plays the bomb (UpdateBombObjective), follows an alert
 *   as above, or keeps to its post (GetPost): defenders spread over the bomb sites and hold theirs, attackers take the
 *   round's site, where Entry and Recon agents go ahead and the rest stay with the bomb's carrier, and guard the bomb
 *   once it is planted. It moves to another spot of its post after each WanderPause; holding a site or guarding the
 *   planted bomb it picks a spot in cover from where the enemy comes (PickCoverSpot).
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
	/** Lets a throw at a spot pitch the view, which the engine keeps level for anything but a pawn. */
	virtual void UpdateControlRotation(float DeltaTime, bool bUpdatePawn = true) override;

	virtual void OnMoveCompleted(FAIRequestID RequestID, const FPathFollowingResult& Result) override;

	/** Its soldier. */
	AWDCharacter* GetBotCharacter() const { return OwnedCharacter.Get(); }

	/** Buy phase: buys the dearest primary weapon it can afford, unless it already carries one, then armor with the rest. */
	void BuyWeapons();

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

	/** For this long after it is hurt, the noises it hears do not draw it away from where the damage came from. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Bot|Senses")
	float UnderFireTime = 3.f;

	/** How long an automatic weapon's trigger stays down, and the pause after. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Bot|Combat")
	float BurstDuration = 0.5f;

	UPROPERTY(Config, EditDefaultsOnly, Category = "Bot|Combat")
	float BurstPause = 0.4f;

	/** Least time between two abilities. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Bot|Combat", meta = (ClampMin = "0", Units = "s"))
	float AbilityPause = 4.f;

	/** How long it waits at a spot before moving to another. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Bot|Movement")
	FVector2D WanderPause = FVector2D(2.f, 6.f);

	/** How far from a defender spawn it picks the next spot, on a level without bomb sites. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Bot|Movement", meta = (ClampMin = "0", Units = "cm"))
	float WanderRadius = 1500.f;

	/** How far around a bomb site its spots are, when holding the site or taking it. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Bot|Movement", meta = (ClampMin = "0", Units = "cm"))
	float SiteRadius = 700.f;

	/** How close to the bomb's carrier an escort keeps, and to the planted bomb a guard. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Bot|Movement", meta = (ClampMin = "0", Units = "cm"))
	float EscortRadius = 600.f;

	/**
	 * Navmesh is built only around navigation invokers: the pawn a bot controls and the active
	 * zone. A path to somewhere farther ends at the edge of what is built and goes on as the bot moves (repaths).
	 */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Bot|Navigation", meta = (Units = "cm"))
	float NavigationRadius = 6000.f;

	/** Built navmesh is dropped once the bot is this far away. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Bot|Navigation", meta = (Units = "cm"))
	float NavigationRemovalRadius = 8000.f;

	UPROPERTY(VisibleAnywhere, Category = "Bot")
	TObjectPtr<UAISenseConfig_Sight> SightConfig;

	UPROPERTY(VisibleAnywhere, Category = "Bot")
	TObjectPtr<UAISenseConfig_Hearing> HearingConfig;

	UPROPERTY(VisibleAnywhere, Category = "Bot")
	TObjectPtr<UAISenseConfig_Damage> DamageConfig;

private:
	AWDGameState* GetWDGameState() const;

	/** Tracks the soldier it possesses. */
	void SetOwnedCharacter(AWDCharacter* NewCharacter);

	/** Thinks while it has a living character in a running match. */
	void UpdateThinking();
	void Think();
	void StopActing();

	void UpdateTarget();
	void UpdateWeapon();
	/** Takes out and uses an ability that suits the moment, then puts it away. True while busy with one. */
	bool UpdateAbilities();

	/** What the abilities are weighed against, worked out once for all of them. */
	struct FAbilitySituation
	{
		FVector Location = FVector::ZeroVector;
		const AWDCharacter* TargetCharacter = nullptr;
		float TargetDistance = 0.f;
		bool bAttacker = false;
		const AWDBomb* Bomb = nullptr;
		/** The site attackers are about to step onto, not yet on it. */
		const AWDBombSite* SiteAhead = nullptr;
		float SiteDistance = 0.f;
		float BombDistance = 0.f;
		/** On the way to the planted bomb to defuse it. */
		bool bGoingToDefuse = false;
	};
	FAbilitySituation GetAbilitySituation() const;
	/** Whether the ability Weapon would do any good now, and the spot to throw it at when it is thrown at one. */
	bool WantsToUse(const AWDWeapon& Weapon, const FAbilitySituation& Situation, TOptional<FVector>& OutSpot) const;
	bool WantsToUseDevice(const AWDDeviceWeapon& Device, const FAbilitySituation& Situation) const;
	bool WantsToThrow(const AWDProjectileWeapon& Thrown, const FAbilitySituation& Situation, TOptional<FVector>& OutSpot) const;
	/** A point to look at so Weapon's projectile lands on Spot, lobbed over what is in the way. False when out of reach. */
	bool GetThrowAim(const AWDProjectileWeapon& Weapon, const FVector& Spot, FVector& OutAimPoint) const;
	void UpdateMovement();

	/** Turns toward and goes to look at an alert's source. False when it has no alert to act on. */
	bool UpdateInvestigation();
	/**
	 * Goes for the bomb: its carrier to a site to plant it, attackers to it when dropped, defenders to it when planted
	 * to defuse it. False when the bomb gives this bot nothing to do.
	 */
	bool UpdateBombObjective();

	/**
	 * Where it should be when the bomb gives it nothing to do, as described on the class, how far from there it may
	 * roam and, when it holds the place, where the enemy comes from. False on a level without bomb sites.
	 */
	bool GetPost(FVector& OutLocation, float& OutRadius, TOptional<FVector>& OutThreatFrom) const;
	/** The PlayerStarts tagged Tag. */
	TArray<const APlayerStart*> GetStarts(FName Tag) const;
	/** The middle of the PlayerStarts tagged Tag. False when there are none. */
	bool GetStartsCenter(FName Tag, FVector& OutCenter) const;
	/**
	 * Of a few spots on the navmesh within Radius of Center, the one best in cover from ThreatFrom: something chest
	 * high close by toward it, with a clear view over it. False when there is no navmesh there.
	 */
	bool PickCoverSpot(const FVector& Center, float Radius, const FVector& ThreatFrom, FVector& OutSpot) const;
	/** The site the attackers take this round: the bomb's carrier's, or the one nearest the bomb. */
	AWDBombSite* GetAttackSite() const;
	bool HasAlert() const;
	/** Remembers where an enemy it cannot see was hurting it from, or a noise came from. */
	void Alert(const FVector& Location, bool bFromDamage);

	bool IsEnemy(const AWDCharacter* Other) const;
	/** The soldier behind a stimulus: the character itself or a projectile's thrower. */
	static AWDCharacter* GetSoldierBehind(AActor* Actor);
	/** Half-angle of its aim's cone now, narrowing the longer it keeps its target. */
	float GetAimErrorAngle() const;
	/**
	 * Sets out for Goal as MoveNear does, unless already on the way there (its goal within Radius + Slack of Goal) or
	 * still waiting out the pause after a path that failed.
	 */
	void HeadFor(const FVector& Goal, float Radius, float Slack, const TOptional<FVector>& ThreatFrom = TOptional<FVector>());
	/** Stops where it is. */
	void HaltMovement();
	/** Goes to a random spot within Radius of Location, or one in cover from ThreatFrom when given. */
	void MoveNear(const FVector& Location, float Radius, const TOptional<FVector>& ThreatFrom = TOptional<FVector>());
	void SetTriggerHeld(bool bHeld);

	UFUNCTION()
	void HandleTargetPerceptionUpdated(AActor* Actor, FAIStimulus Stimulus);

	void HandleCharacterDied(AWDCharacter* DeadCharacter);
	void HandlePhaseChanged(AWDGameState* GameState);

	/** Characters sight currently reports. */
	TArray<TWeakObjectPtr<AWDCharacter>> SeenCharacters;

	TWeakObjectPtr<AWDCharacter> Target;
	double TargetTime = 0.0;
	FVector AimErrorDirection = FVector::ZeroVector;

	FVector AlertLocation = FVector::ZeroVector;
	double AlertTime = -UE_BIG_NUMBER;
	bool bAlertFromDamage = false;
	/** The alert location it last set out for, so a failed path is not retried every think. */
	TOptional<FVector> InvestigateGoal;

	bool bTriggerHeld = false;
	double BurstEndTime = 0.0;
	double NextBurstTime = 0.0;

	/** The ability slot it took out to use, until it has used it. */
	TOptional<EWDWeaponSlot> PendingAbility;
	double PendingAbilityTime = 0.0;
	/** Where the pending ability is thrown, and the point it looks at for that; UpdateControlRotation follows it. */
	TOptional<FVector> PendingAbilitySpot;
	TOptional<FVector> ThrowAimPoint;
	/** A flash it threw, which it looks away from until it goes off. */
	FVector FlashSpot = FVector::ZeroVector;
	double LookAwayEndTime = -1.0;
	/** When it goes back to its gun after an ability that has charges left; negative for no return pending. */
	double ReturnToArmsTime = -1.0;
	double NextAbilityTime = 0.0;

	bool bMoving = false;
	FVector MoveGoal = FVector::ZeroVector;
	double NextWanderTime = 0.0;

	/** The site this round's carrier heads for, picked once a round. */
	TWeakObjectPtr<AWDBombSite> ObjectiveSite;

	TWeakObjectPtr<AWDCharacter> OwnedCharacter;

	FTimerHandle ThinkTimer;
	FDelegateHandle DiedHandle;
	FDelegateHandle PhaseChangedHandle;
};
