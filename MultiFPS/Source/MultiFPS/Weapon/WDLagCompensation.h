// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "WDLagCompensation.generated.h"

class AWDCharacter;

/**
 * Server-side history of where each character's capsule was, so a shot can be checked against the target as the
 * shooter saw it rather than where the server has it now.
 *
 * A client fires at what the server sent it about one round trip earlier: the target's state took half the trip
 * to arrive, and the shot half the trip to come back. The server therefore rewinds by the shooter's ping, capped
 * at MaxRewind, and accepts a claimed hit that lies on the capsule then, give or take HitTolerance for limbs and
 * the body outside the capsule. Samples are taken SampleRate times a second and kept for as long as a rewind can
 * reach back.
 *
 * Tuning: wd.LagComp.MaxRewind, wd.LagComp.HitTolerance, wd.LagComp.TimeSlack, wd.LagComp.SampleRate.
 */
UCLASS()
class MULTIFPS_API UWDLagCompensation : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Deinitialize() override;

	/** Server: called by AWDCharacter as it enters and leaves play. */
	void Register(AWDCharacter* Character);
	void Unregister(AWDCharacter* Character);

	/**
	 * Server: whether Point lies on Target's capsule as a shooter with PingSeconds saw it, give or take the
	 * tolerance. Targets without history are checked where they are now.
	 */
	bool IsPointOnTarget(const AWDCharacter* Target, const FVector& Point, float PingSeconds) const;

	/** The rewind for a shooter with PingSeconds, after the cap. */
	static float GetRewindTime(float PingSeconds);

private:
	struct FCapsuleSample
	{
		double Time = 0.0;
		FVector Center = FVector::ZeroVector;
		float Radius = 0.f;
		float HalfHeight = 0.f;
	};

	struct FHistory
	{
		TWeakObjectPtr<AWDCharacter> Character;
		/** Oldest first. */
		TArray<FCapsuleSample> Samples;
	};

	/** Adds a sample for every registered character and drops the ones too old to rewind to. */
	void RecordSamples();

	static FCapsuleSample SampleCharacter(const AWDCharacter& Character, double Time);
	/** Distance from Point to the outside of the capsule; 0 inside. */
	static float DistanceToCapsule(const FCapsuleSample& Sample, const FVector& Point);
	/** The capsule at Time, between the samples either side of it. */
	static FCapsuleSample Interpolate(const TArray<FCapsuleSample>& Samples, double Time);

	TArray<FHistory> Histories;
	FTimerHandle SampleTimer;
};
