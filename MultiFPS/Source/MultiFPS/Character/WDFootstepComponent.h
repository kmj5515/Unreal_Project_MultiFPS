// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "WDFootstepComponent.generated.h"

class ACharacter;
class USoundAttenuation;
class USoundBase;

/**
 * Footsteps of the character it sits on. Only running is heard: walking (slow walk) and crouching are silent, which
 * the speed alone tells on every machine. A step falls every StrideLength of ground covered, and a landing is always
 * one. Every machine plays the steps it sees; the server also reports them to bots' hearing (NoiseRange).
 *
 * Speed is a continuous value, so it is sampled on a low-rate timer rather than every frame.
 */
UCLASS(ClassGroup = (MultiFPS), meta = (BlueprintSpawnableComponent))
class MULTIFPS_API UWDFootstepComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UWDFootstepComponent();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	/** One is picked at random for each step, never the same twice in a row. None: steps are silent but still heard by bots. */
	UPROPERTY(EditDefaultsOnly, Category = "Footsteps")
	TArray<TObjectPtr<USoundBase>> Sounds;

	/** How far steps carry for players. None: the sounds' own. */
	UPROPERTY(EditDefaultsOnly, Category = "Footsteps")
	TObjectPtr<USoundAttenuation> Attenuation;

	/** Ground speed above which steps are heard, between the slow walk and the run. */
	UPROPERTY(EditDefaultsOnly, Category = "Footsteps", meta = (ClampMin = "0", Units = "cm/s"))
	float AudibleSpeed = 380.f;

	/** Ground covered per step. */
	UPROPERTY(EditDefaultsOnly, Category = "Footsteps", meta = (ClampMin = "1", Units = "cm"))
	float StrideLength = 190.f;

	/** How far bots hear a step. */
	UPROPERTY(EditDefaultsOnly, Category = "Footsteps", meta = (ClampMin = "0", Units = "cm"))
	float NoiseRange = 2500.f;

	/** Volume of your own steps. */
	UPROPERTY(EditDefaultsOnly, Category = "Footsteps", meta = (ClampMin = "0"))
	float OwnVolume = 0.5f;

	/** Seconds between speed samples. */
	UPROPERTY(EditDefaultsOnly, Category = "Footsteps", meta = (ClampMin = "0.02", Units = "s"))
	float SampleInterval = 0.1f;

private:
	UFUNCTION()
	void HandleLanded(const FHitResult& Hit);

	void Sample();
	void Step();

	TWeakObjectPtr<ACharacter> Character;
	FTimerHandle SampleTimer;
	/** Ground covered since the last step. */
	float Stride = 0.f;
	int32 LastSound = INDEX_NONE;
};
