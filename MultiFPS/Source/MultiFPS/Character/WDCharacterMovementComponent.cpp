// Copyright Epic Games, Inc. All Rights Reserved.

#include "Character/WDCharacterMovementComponent.h"
#include "AbilitySystem/WDAttributeSet.h"
#include "AbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"
#include "Game/WDGameState.h"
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
			bSavedWantsToSprint = false;
		}

		virtual uint8 GetCompressedFlags() const override
		{
			uint8 Flags = Super::GetCompressedFlags();
			if (bSavedWantsToSprint)
			{
				Flags |= FLAG_Custom_0;
			}
			return Flags;
		}

		virtual bool CanCombineWith(const FSavedMovePtr& NewMove, ACharacter* InCharacter, float MaxDelta) const override
		{
			if (bSavedWantsToSprint != static_cast<const FWDSavedMove*>(NewMove.Get())->bSavedWantsToSprint)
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
				bSavedWantsToSprint = Movement->WantsToSprint();
			}
		}

		virtual void PrepMoveFor(ACharacter* C) override
		{
			Super::PrepMoveFor(C);

			if (UWDCharacterMovementComponent* Movement = Cast<UWDCharacterMovementComponent>(C->GetCharacterMovement()))
			{
				Movement->SetWantsToSprint(bSavedWantsToSprint);
			}
		}

		bool bSavedWantsToSprint = false;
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
	MaxWalkSpeed = 400.f;
	MaxWalkSpeedCrouched = 200.f;
	JumpZVelocity = 420.f;
	AirControl = 0.2f;
	bOrientRotationToMovement = false;
	NavAgentProps.bCanCrouch = true;
	bCanWalkOffLedgesWhenCrouching = true;
}

bool UWDCharacterMovementComponent::IsSprinting() const
{
	if (!bWantsToSprint || !IsMovingOnGround() || IsCrouching() || !HasStamina())
	{
		return false;
	}

	const FVector MoveDirection = Acceleration.GetSafeNormal2D();
	if (MoveDirection.IsNearlyZero() || !UpdatedComponent)
	{
		return false;
	}

	const FVector Facing = UpdatedComponent->GetForwardVector().GetSafeNormal2D();
	return FVector::DotProduct(MoveDirection, Facing) >= FMath::Cos(FMath::DegreesToRadians(MaxSprintAngle));
}

namespace
{
	bool IsHeldAtSpawn(const UWorld* World)
	{
		const AWDGameState* GameState = World ? World->GetGameState<AWDGameState>() : nullptr;
		return GameState && GameState->IsBuyPhase();
	}
}

float UWDCharacterMovementComponent::GetMaxSpeed() const
{
	if (IsHeldAtSpawn(GetWorld()))
	{
		return 0.f;
	}
	if (IsSprinting())
	{
		return MaxSprintSpeed;
	}
	return Super::GetMaxSpeed();
}

bool UWDCharacterMovementComponent::CanAttemptJump() const
{
	return !IsHeldAtSpawn(GetWorld()) && Super::CanAttemptJump();
}

void UWDCharacterMovementComponent::UpdateFromCompressedFlags(uint8 Flags)
{
	Super::UpdateFromCompressedFlags(Flags);

	bWantsToSprint = (Flags & FSavedMove_Character::FLAG_Custom_0) != 0;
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

bool UWDCharacterMovementComponent::HasStamina() const
{
	// The owning client reads the replicated value, so it can lag the server by a frame near zero.
	// The resulting small correction at exhaustion is acceptable.
	const UAbilitySystemComponent* AbilitySystem = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(CharacterOwner);
	if (!AbilitySystem)
	{
		return true;
	}
	return AbilitySystem->GetNumericAttribute(UWDAttributeSet::GetStaminaAttribute()) > 0.f;
}
