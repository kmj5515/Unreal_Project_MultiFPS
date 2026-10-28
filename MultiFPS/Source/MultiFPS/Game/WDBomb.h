// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "WDBomb.generated.h"

class AWDBombSite;
class AWDCharacter;
class AWDWeapon;
class UAudioComponent;
class UParticleSystem;
class UPointLightComponent;
class USoundBase;
class USphereComponent;
class UStaticMeshComponent;

UENUM(BlueprintType)
enum class EWDBombState : uint8
{
	/** An attacker carries it, out of sight. */
	Carried,
	/** On the ground where its carrier died; the first attacker to touch it takes it. */
	Dropped,
	/** At a bomb site, counting down until it goes off. */
	Planted,
	Defused,
	Detonated,
};

/**
 * The round's bomb. The game mode gives it to an attacker at the start of each round, and the carrier gets
 * CarriedWeaponClass in the bomb slot. Holding the fire input with it out at a bomb site (AWDBombSite), standing
 * still, plants it after PlantTime; FuseTime later it goes off and wins the round for the attackers, unless a
 * defender holds the use key next to it for DefuseTime first. A carrier who dies drops it. The server runs it; every machine sees its state, and AWDGameState::OnBombChanged fires on each change.
 */
UCLASS()
class MULTIFPS_API AWDBomb : public AActor
{
	GENERATED_BODY()

public:
	AWDBomb();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	UPROPERTY(EditDefaultsOnly, Category = "Bomb", meta = (ClampMin = "0", Units = "s"))
	float PlantTime = 4.f;

	UPROPERTY(EditDefaultsOnly, Category = "Bomb", meta = (ClampMin = "0", Units = "s"))
	float DefuseTime = 7.f;

	/** A defuse cut off past this fraction is kept: the next one, by anyone, starts there. 0 keeps nothing. */
	UPROPERTY(EditDefaultsOnly, Category = "Bomb", meta = (ClampMin = "0", ClampMax = "1"))
	float DefuseCheckpoint = 0.5f;

	/** From the plant to the blast. */
	UPROPERTY(EditDefaultsOnly, Category = "Bomb", meta = (ClampMin = "1", Units = "s"))
	float FuseTime = 45.f;

	/** How close to the bomb a defender has to stand to defuse it, from the middle of their body. */
	UPROPERTY(EditDefaultsOnly, Category = "Bomb", meta = (ClampMin = "0", Units = "cm"))
	float DefuseRange = 200.f;

	/** The killfeed's name for it. */
	UPROPERTY(EditDefaultsOnly, Category = "Bomb")
	FText DisplayName;

	/** Put in the carrier's bomb slot while they carry it (AWDBombWeapon by default). */
	UPROPERTY(EditDefaultsOnly, Category = "Bomb")
	TSubclassOf<AWDWeapon> CarriedWeaponClass;

	/** Damage at the centre of the blast, which spares nobody. */
	UPROPERTY(EditDefaultsOnly, Category = "Bomb|Explosion", meta = (ClampMin = "0"))
	float ExplosionDamage = 500.f;

	UPROPERTY(EditDefaultsOnly, Category = "Bomb|Explosion", meta = (ClampMin = "0", Units = "cm"))
	float ExplosionRadius = 2000.f;

	/** Fraction of the damage left at the edge of the radius. */
	UPROPERTY(EditDefaultsOnly, Category = "Bomb|Explosion", meta = (ClampMin = "0", ClampMax = "1"))
	float MinDamageFraction = 0.2f;

	UPROPERTY(EditDefaultsOnly, Category = "Bomb|Explosion")
	TObjectPtr<UParticleSystem> DetonationEffect;

	UPROPERTY(EditDefaultsOnly, Category = "Bomb|Explosion", meta = (ClampMin = "0"))
	float DetonationEffectScale = 3.f;

	UPROPERTY(EditDefaultsOnly, Category = "Bomb|Explosion")
	TObjectPtr<USoundBase> DetonationSound;

	/** Seconds between beeps right after the plant and with DefuseTime left; they speed up in between. */
	UPROPERTY(EditDefaultsOnly, Category = "Bomb|Warning", meta = (ClampMin = "0.05", Units = "s"))
	FVector2D BeepInterval = FVector2D(1.f, 0.35f);

	/** Seconds between beeps once too little time is left to defuse it. */
	UPROPERTY(EditDefaultsOnly, Category = "Bomb|Warning", meta = (ClampMin = "0.05", Units = "s"))
	float LastBeepInterval = 0.15f;

	/** How long the light stays lit on each beep. */
	UPROPERTY(EditDefaultsOnly, Category = "Bomb|Warning", meta = (ClampMin = "0", Units = "s"))
	float BlinkTime = 0.06f;

	EWDBombState GetState() const { return State; }
	/** While Carried. */
	AWDCharacter* GetCarrier() const { return Carrier; }
	/** Where it was planted, once it is. */
	AWDBombSite* GetSite() const { return Site; }
	/** Who is planting or defusing it now; null when nobody is. */
	AWDCharacter* GetActionCharacter() const { return ActionCharacter; }
	/** How far the plant or defuse under way is, 0 to 1. */
	float GetActionProgress() const;
	/** Server world time it goes off at, while Planted. */
	double GetDetonateTime() const { return DetonateTime; }

	// Server

	/** Character carries it from now on. */
	void GiveTo(AWDCharacter& Character);
	/** Character starts planting it, if they can now. False when they cannot. */
	bool StartPlant(AWDCharacter& Character);
	/** Character starts defusing it, if they can now. False when they cannot. */
	bool StartDefuse(AWDCharacter& Character);
	/** Character starts planting or defusing it, whichever they can now. False when neither. */
	bool StartAction(AWDCharacter& Character);
	/** Character lets go: the plant or defuse they had under way stops. */
	void StopAction(const AWDCharacter& Character);
	/** Server: Character, who carries it, drops it in front of them. False when they do not carry it. */
	bool DropFrom(AWDCharacter& Character);
	/** Character died: stops what they were doing with it, and drops it if they carried it. */
	void HandleCharacterDied(const AWDCharacter& Character);
	/** The round is over: stops the plant or defuse under way and the fuse. */
	void Freeze();

protected:
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	/** ActionCharacter starts the plant or defuse that takes Duration, StartFraction of it already done. */
	void BeginAction(AWDCharacter& Character, float Duration, float StartFraction = 0.f);
	bool CanPlant(const AWDCharacter& Character) const;
	bool CanDefuse(const AWDCharacter& Character) const;
	/** Alive, on the ground, in the round's combat, and attacking when bAttacker, defending otherwise. */
	bool CanAct(const AWDCharacter& Character, bool bAttacker) const;
	void CompleteAction();
	void CancelAction();
	void Plant(AWDCharacter& Planter, AWDBombSite& PlantSite);
	void Defuse(AWDCharacter& Defuser);
	void Detonate();
	void Drop(const FVector& Location);
	/** Server: who dropped it last, who does not take it back by walking over it right away. */
	TWeakObjectPtr<const AActor> LastDropper;
	double DropTime = 0.0;
	/** Stops following the carrier and takes the bomb out of their hands. */
	void ReleaseCarrier();
	/** The ground under Location, or Location itself over nothing. */
	FVector FindGround(const FVector& Location, const AActor* Ignored) const;
	double GetServerTime() const;
	void NotifyChanged();

	UFUNCTION()
	void OnRep_Changed();

	UFUNCTION()
	void OnPickupOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor, UPrimitiveComponent* OtherComp,
		int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult);

	UFUNCTION()
	void OnCarrierDestroyed(AActor* DestroyedActor);

	/** Plays the blast's effects on every machine. */
	UFUNCTION(NetMulticast, Reliable)
	void MulticastDetonated(FVector_NetQuantize Origin);

	/** Every machine but a dedicated server: beeps and blinks while Planted, more often as the blast nears. */
	void UpdateWarning();
	void Beep();
	void EndBlink();

	UPROPERTY(VisibleAnywhere, Category = "Bomb")
	TObjectPtr<UAudioComponent> BeepAudio;

	UPROPERTY(VisibleAnywhere, Category = "Bomb")
	TObjectPtr<UPointLightComponent> BlinkLight;

	FTimerHandle BeepTimer;
	FTimerHandle BlinkTimer;

	/** Takes the bomb for an attacker who touches it while Dropped. */
	UPROPERTY(VisibleAnywhere, Category = "Bomb")
	TObjectPtr<USphereComponent> PickupArea;

	UPROPERTY(VisibleAnywhere, Category = "Bomb")
	TObjectPtr<UStaticMeshComponent> Mesh;

	UPROPERTY(ReplicatedUsing = OnRep_Changed)
	EWDBombState State = EWDBombState::Carried;

	UPROPERTY(ReplicatedUsing = OnRep_Changed)
	TObjectPtr<AWDCharacter> Carrier;

	UPROPERTY(ReplicatedUsing = OnRep_Changed)
	TObjectPtr<AWDBombSite> Site;

	UPROPERTY(ReplicatedUsing = OnRep_Changed)
	TObjectPtr<AWDCharacter> ActionCharacter;

	/** Server world times the plant or defuse under way started and ends at. */
	UPROPERTY(ReplicatedUsing = OnRep_Changed)
	double ActionStartTime = 0.0;

	UPROPERTY(ReplicatedUsing = OnRep_Changed)
	double ActionEndTime = 0.0;

	UPROPERTY(ReplicatedUsing = OnRep_Changed)
	double DetonateTime = 0.0;

	/** Whose blast it is: the planter's ability system applies the damage. */
	TWeakObjectPtr<AWDCharacter> Planter;

	/** Server: a defuse got past DefuseCheckpoint before it was cut off. */
	bool bDefuseCheckpointReached = false;

	FTimerHandle ActionTimer;
	FTimerHandle FuseTimer;
};
