// Copyright Epic Games, Inc. All Rights Reserved.

#include "Character/WDCharacterMovementComponent.h"
#include "Character/WDCharacter.h"
#include "GameFramework/Character.h"

namespace
{
	class FWDSavedMove : public FSavedMove_Character
	{
	public:
		using Super = FSavedMove_Character;

		virtual void Clear() override
		{
			Super::Clear();
			bSavedWantsToSlowWalk = false;
		}

		virtual uint8 GetCompressedFlags() const override
		{
			uint8 Flags = Super::GetCompressedFlags();
			if (bSavedWantsToSlowWalk)
			{
				Flags |= FLAG_Custom_0;
			}
			return Flags;
		}

		virtual bool CanCombineWith(const FSavedMovePtr& NewMove, ACharacter* InCharacter, float MaxDelta) const override
		{
			if (bSavedWantsToSlowWalk != static_cast<const FWDSavedMove*>(NewMove.Get())->bSavedWantsToSlowWalk)
			{
				return false;
			}
			return Super::CanCombineWith(NewMove, InCharacter, MaxDelta);
		}

		virtual void SetMoveFor(ACharacter* C, float InDeltaTime, FVector const& NewAccel, FNetworkPredictionData_Client_Character& ClientData) override
		{
			Super::SetMoveFor(C, InDeltaTime, NewAccel, ClientData);

			if (const UWDCharacterMovementComponent* Movement = Cast<UWDCharacterMovementComponent>(C->GetCharacterMovement()))
			{
				bSavedWantsToSlowWalk = Movement->WantsToSlowWalk();
			}
		}

		virtual void PrepMoveFor(ACharacter* C) override
		{
			Super::PrepMoveFor(C);

			if (UWDCharacterMovementComponent* Movement = Cast<UWDCharacterMovementComponent>(C->GetCharacterMovement()))
			{
				Movement->SetWantsToSlowWalk(bSavedWantsToSlowWalk);
			}
		}

		bool bSavedWantsToSlowWalk = false;
	};

	class FWDNetworkPredictionData_Client : public FNetworkPredictionData_Client_Character
	{
	public:
		explicit FWDNetworkPredictionData_Client(const UCharacterMovementComponent& ClientMovement)
			: FNetworkPredictionData_Client_Character(ClientMovement)
		{
		}

		virtual FSavedMovePtr AllocateNewMove() override
		{
			return FSavedMovePtr(new FWDSavedMove());
		}
	};
}

UWDCharacterMovementComponent::UWDCharacterMovementComponent()
{
	MaxWalkSpeed = 540.f;
	MaxWalkSpeedCrouched = 180.f;
	JumpZVelocity = 420.f;
	AirControl = 0.2f;
	bOrientRotationToMovement = false;
	NavAgentProps.bCanCrouch = true;
	bCanWalkOffLedgesWhenCrouching = true;
}

bool UWDCharacterMovementComponent::IsSlowWalking() const
{
	return bWantsToSlowWalk && IsMovingOnGround() && !IsCrouching();
}

float UWDCharacterMovementComponent::GetMaxSpeed() const
{
	if (IsHeldInPlace())
	{
		return 0.f;
	}
	if (IsSlowWalking())
	{
		return FMath::Min(MaxSlowWalkSpeed, Super::GetMaxSpeed());
	}
	return Super::GetMaxSpeed();
}

bool UWDCharacterMovementComponent::CanAttemptJump() const
{
	return !IsHeldInPlace() && Super::CanAttemptJump();
}

void UWDCharacterMovementComponent::UpdateFromCompressedFlags(uint8 Flags)
{
	Super::UpdateFromCompressedFlags(Flags);

	bWantsToSlowWalk = (Flags & FSavedMove_Character::FLAG_Custom_0) != 0;
}

FNetworkPredictionData_Client* UWDCharacterMovementComponent::GetPredictionData_Client() const
{
	if (!ClientPredictionData)
	{
		UWDCharacterMovementComponent* MutableThis = const_cast<UWDCharacterMovementComponent*>(this);
		MutableThis->ClientPredictionData = new FWDNetworkPredictionData_Client(*this);
	}
	return ClientPredictionData;
}

bool UWDCharacterMovementComponent::IsHeldInPlace() const
{
	const AWDCharacter* Character = Cast<AWDCharacter>(CharacterOwner);
	return Character && Character->IsHeldInPlace();
}

