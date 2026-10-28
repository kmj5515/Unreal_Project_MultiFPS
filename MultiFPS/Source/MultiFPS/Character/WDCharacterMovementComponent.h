// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "WDCharacterMovementComponent.generated.h"

/**
 * Adds a client-predicted walk: slower and silent, for moving without being heard. The walk request travels with
 * each saved move (FLAG_Custom_0), so the server replays the same speed the client used and does not correct it.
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
};
