// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "AbilitySystemInterface.h"
#include "GameFramework/Actor.h"
#include "GameplayEffectTypes.h"
#include "WorldPartition/HLOD/HLODDestruction.h"
#include "WDDestructible.generated.h"

class UAbilitySystemComponent;
class UGeometryCollection;
class UGeometryCollectionComponent;
class UParticleSystem;
class USoundBase;
class UStaticMeshComponent;
class UWDAttributeSet;

/** One break of a destructible, replayed by every machine on its own copy of the pieces. */
USTRUCT()
struct FWDDestructionBreak
{
	GENERATED_BODY()

	/** Where the pieces break around (the hit point, or an explosion's centre). */
	UPROPERTY()
	FVector_NetQuantize Location = FVector::ZeroVector;

	/** Pieces within this of Location come off. 0 breaks everything: the object is destroyed. */
	UPROPERTY()
	float Radius = 0.f;

	/** What the loose pieces fly away from (an explosion's centre), and how fast. */
	UPROPERTY()
	FVector_NetQuantize PushOrigin = FVector::ZeroVector;

	UPROPERTY()
	float Push = 0.f;

	/** Server world time it broke, so a machine seeing it long after skips the show. */
	UPROPERTY()
	float Time = 0.f;

	bool IsFull() const { return Radius <= 0.f; }
};

/**
 * A static mesh that breaks: crates, barrels, sandbags, fences and walls. Whole, it is an ordinary static mesh (cheap,
 * and part of the World Partition HLODs). The first break swaps it for its fractured geometry collection (Pieces),
 * built from the same mesh. Props break apart all at once when out of health; walls (bBreaksInPlace) also lose the
 * pieces around each hit strong enough, so explosives make holes before they bring it down. What holds a wall up is
 * in its Pieces: the pieces anchored there (those touching the ground) stay put along with whatever still joins them.
 *
 * Takes damage like everything else, through its ability system (bullets, explosions, vehicles driving into it).
 * Only the server decides what breaks: it adds each break to Breaks, and every machine applies the breaks to its own
 * pieces, which fall and fade on their own (the asset's removal settings). Loose pieces are cosmetic; what is left
 * standing is the same everywhere. A machine that first sees the object already destroyed just hides it. Dormant
 * until something breaks, so untouched objects cost nothing on the network.
 *
 * A destroyed object is also hidden from the distant HLOD (needs the HLOD layer's MeshDestruction modifier).
 */
UCLASS()
class MULTIFPS_API AWDDestructible : public AActor, public IAbilitySystemInterface, public IWorldPartitionDestructibleInHLODInterface
{
	GENERATED_BODY()

public:
	AWDDestructible();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void BeginPlay() override;
	virtual UAbilitySystemComponent* GetAbilitySystemComponent() const override;

	//~ IWorldPartitionDestructibleInHLODInterface
	virtual void SetHLODDestructionTag_Implementation(const FWorldPartitionHLODDestructionTag& InDestructionTag) override { HLODDestructionTag = InDestructionTag; }
	virtual FWorldPartitionHLODDestructionTag GetHLODDestructionTag_Implementation() const override { return HLODDestructionTag; }

	bool IsDestroyed() const { return !Breaks.IsEmpty() && Breaks.Last().IsFull(); }

	/** Where to aim at it: the middle of the whole mesh. */
	FVector GetAimPoint() const;

protected:
	/** The object while whole. Its mesh is what Pieces was fractured from. */
	UPROPERTY(VisibleAnywhere, Category = "Destruction")
	TObjectPtr<UStaticMeshComponent> Mesh;

	UPROPERTY(VisibleAnywhere, Category = "Destruction")
	TObjectPtr<UAbilitySystemComponent> AbilitySystem;

	/** Receives the damage effects; Health below is what counts. */
	UPROPERTY()
	TObjectPtr<UWDAttributeSet> DamageReceiver;

	/** The fractured Mesh, in the same space. Without it the object just disappears when destroyed. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Destruction")
	TObjectPtr<UGeometryCollection> Pieces;

	UPROPERTY(EditAnywhere, Category = "Destruction", meta = (ClampMin = "1"))
	float MaxHealth = 100.f;

	/** Hits weaker than this do nothing at all, so a wall shrugs off bullets. */
	UPROPERTY(EditAnywhere, Category = "Destruction", meta = (ClampMin = "0"))
	float MinDamage = 0.f;

	/** Each hit of at least MinDamage also breaks off the pieces around it (a wall), not only the last one (a crate). */
	UPROPERTY(EditAnywhere, Category = "Destruction")
	bool bBreaksInPlace = false;

	/** With bBreaksInPlace: radius of the hole per point of damage, and its limits. */
	UPROPERTY(EditAnywhere, Category = "Destruction", meta = (ClampMin = "0", EditCondition = "bBreaksInPlace"))
	float HoleRadiusPerDamage = 1.5f;

	UPROPERTY(EditAnywhere, Category = "Destruction", meta = (ClampMin = "1", Units = "cm", EditCondition = "bBreaksInPlace"))
	FVector2D HoleRadiusRange = FVector2D(60.f, 300.f);

	/** Speed the pieces fly at from an explosion's centre, or from a hit when destroyed by one. */
	UPROPERTY(EditAnywhere, Category = "Destruction", meta = (ClampMin = "0", Units = "cm/s"))
	float ExplosionPush = 700.f;

	UPROPERTY(EditAnywhere, Category = "Destruction", meta = (ClampMin = "0", Units = "cm/s"))
	float HitPush = 150.f;

	/** Played where it breaks, on every machine. */
	UPROPERTY(EditAnywhere, Category = "Destruction|Effects")
	TObjectPtr<UParticleSystem> BreakEffect;

	UPROPERTY(EditAnywhere, Category = "Destruction|Effects")
	TObjectPtr<USoundBase> BreakSound;

	/** After being destroyed the server removes the actor, once the pieces are gone. */
	UPROPERTY(EditAnywhere, Category = "Destruction", meta = (ClampMin = "1", Units = "s"))
	float DestroyedLifeSpan = 15.f;

private:
	/** Server: one damage effect landed. */
	void HandleDamage(const FGameplayEffectContextHandle& Context, float Damage);
	void AddBreak(const FWDDestructionBreak& Break);

	UFUNCTION()
	void OnRep_Breaks();

	/** Applies the breaks this machine has not yet. Ones from a while ago (seen late) quietly. */
	void ApplyNewBreaks();
	void ApplyBreak(const FWDDestructionBreak& Break, bool bEffects);
	/** Swaps the whole mesh for the pieces, the first time. Null without Pieces. */
	UGeometryCollectionComponent* GetOrCreatePiecesComponent();
	void PushLoosePieces(FVector Location, float Speed, float Radius);
	float GetServerTime() const;

	/** Every break so far, the full one last. Capped: past the cap the next break destroys it. */
	UPROPERTY(ReplicatedUsing = OnRep_Breaks)
	TArray<FWDDestructionBreak> Breaks;

	UPROPERTY(Transient)
	TObjectPtr<UGeometryCollectionComponent> PiecesComponent;

	UPROPERTY(Transient)
	FWorldPartitionHLODDestructionTag HLODDestructionTag;

	float Health = 0.f;
	int32 AppliedBreaks = 0;
};
