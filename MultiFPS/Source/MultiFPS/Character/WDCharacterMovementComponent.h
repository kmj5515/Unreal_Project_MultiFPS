// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "WDCharacterMovementComponent.generated.h"

/**
 * Adds a client-predicted walk: slower and silent, for moving without being heard. The walk request travels with
 * each saved move (FLAG_Custom_0), so the server replays the same speed the client used and does not correct it.
 * A speed boost (StartSpeedBoost) is started on both by the ability that gives it and runs out with the moves' time,
 * kept in each saved move so a replay after a correction sees what the move first saw.
 * In the buy phase it keeps the character inside its team's spawn area (AWDGameState::GetSpawnArea), on the
 * owning client and the server alike.
 */
UCLASS()
class MULTIFPS_API UWDCharacterMovementComponent : public UCharacterMovementComponent
{
	GENERATED_BODY()

public:
	UWDCharacterMovementComponent();

	void SetWantsToSlowWalk(bool bInWantsToSlowWalk) { bWantsToSlowWalk = bInWantsToSlowWalk; }
	bool WantsToSlowWalk() const { return bWantsToSlowWalk; }

	/** True while walk is requested, standing, on the ground. Walking makes no footsteps. */
	UFUNCTION(BlueprintPure, Category = "Movement|Slow Walk")
	bool IsSlowWalking() const;

	/** Multiplies the top speed by Scale for Duration of movement time. Owning client and server alike. */
	void StartSpeedBoost(float Scale, float Duration);
	bool IsSpeedBoosted() const { return SpeedBoostTimeLeft > 0.f; }

	/** 0 while held in place: planting or defusing. */
	virtual float GetMaxSpeed() const override;
	virtual bool CanAttemptJump() const override;
	virtual void UpdateFromCompressedFlags(uint8 Flags) override;
	virtual FNetworkPredictionData_Client* GetPredictionData_Client() const override;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Movement|Slow Walk", meta = (ClampMin = "0", Units = "cm/s"))
	float MaxSlowWalkSpeed = 300.f;

protected:
	virtual void OnMovementUpdated(float DeltaSeconds, const FVector& OldLocation, const FVector& OldVelocity) override;

	/** The character is kept still (AWDCharacter::IsHeldInPlace). */
	bool IsHeldInPlace() const;

	/** In the buy phase: moves the character back inside its spawn area and stops it going further out. */
	void KeepInSpawnArea();

	bool bWantsToSlowWalk = false;

	float SpeedBoostScale = 1.f;
	float SpeedBoostTimeLeft = 0.f;

	friend class FWDSavedMove;
};
