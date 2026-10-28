// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "WDCharacterMovementComponent.generated.h"

/**
 * Adds a client-predicted sprint. The sprint request travels with each saved move (FLAG_Custom_0),
 * so the server replays the same speed the client used and does not correct it.
 */
UCLASS()
class MULTIFPS_API UWDCharacterMovementComponent : public UCharacterMovementComponent
{
	GENERATED_BODY()

public:
	UWDCharacterMovementComponent();

	void SetWantsToSprint(bool bInWantsToSprint) { bWantsToSprint = bInWantsToSprint; }
	bool WantsToSprint() const { return bWantsToSprint; }

	/** True while sprint is requested and the character is moving forward on the ground with stamina left. */
	UFUNCTION(BlueprintPure, Category = "Movement|Sprint")
	bool IsSprinting() const;

	/** 0 in the buy phase, which holds everyone at their spawn. */
	virtual float GetMaxSpeed() const override;
	virtual bool CanAttemptJump() const override;
	virtual void UpdateFromCompressedFlags(uint8 Flags) override;
	virtual FNetworkPredictionData_Client* GetPredictionData_Client() const override;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Movement|Sprint", meta = (ClampMin = "0", Units = "cm/s"))
	float MaxSprintSpeed = 650.f;

	/** Sprint only counts when the move input is within this angle of the facing direction. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Movement|Sprint", meta = (ClampMin = "0", ClampMax = "90", Units = "deg"))
	float MaxSprintAngle = 50.f;

protected:
	bool HasStamina() const;

	/** The character is kept still (AWDCharacter::IsHeldInPlace). */
	bool IsHeldInPlace() const;

	bool bWantsToSprint = false;
};
