// Copyright Epic Games, Inc. All Rights Reserved.

#include "Character/WDCharacterMovementComponent.h"
#include "Character/WDCharacter.h"
#include "Game/WDGameState.h"
#include "GameFramework/Character.h"
#include "Player/WDPlayerState.h"
#include "Weapon/WDEquipmentComponent.h"
#include "Weapon/WDSlowZone.h"
#include "Weapon/WDSlowZoneSubsystem.h"
#include "Weapon/WDWeapon.h"

class FWDSavedMove : public FSavedMove_Character
{
public:
	using Super = FSavedMove_Character;

	virtual void Clear() override
	{
		Super::Clear();
		bSavedWantsToSlowWalk = false;
		SavedSpeedBoostScale = 1.f;
		SavedSpeedBoostTimeLeft = 0.f;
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
		const FWDSavedMove* Other = static_cast<const FWDSavedMove*>(NewMove.Get());
		if (bSavedWantsToSlowWalk != Other->bSavedWantsToSlowWalk || (SavedSpeedBoostTimeLeft > 0.f) != (Other->SavedSpeedBoostTimeLeft > 0.f))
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
			SavedSpeedBoostScale = Movement->SpeedBoostScale;
			SavedSpeedBoostTimeLeft = Movement->SpeedBoostTimeLeft;
		}
	}

	virtual void PrepMoveFor(ACharacter* C) override
	{
		Super::PrepMoveFor(C);

		if (UWDCharacterMovementComponent* Movement = Cast<UWDCharacterMovementComponent>(C->GetCharacterMovement()))
		{
			Movement->SetWantsToSlowWalk(bSavedWantsToSlowWalk);
			Movement->SpeedBoostScale = SavedSpeedBoostScale;
			Movement->SpeedBoostTimeLeft = SavedSpeedBoostTimeLeft;
		}
	}

	bool bSavedWantsToSlowWalk = false;
	float SavedSpeedBoostScale = 1.f;
	float SavedSpeedBoostTimeLeft = 0.f;
};

namespace
{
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

void UWDCharacterMovementComponent::StartSpeedBoost(float Scale, float Duration)
{
	SpeedBoostScale = Scale;
	SpeedBoostTimeLeft = Duration;
}

float UWDCharacterMovementComponent::GetMaxSpeed() const
{
	if (IsHeldInPlace())
	{
		return 0.f;
	}
	const AWDSlowZone* SlowZone = GetSlowZone();
	const AWDCharacter* Character = Cast<AWDCharacter>(CharacterOwner);
	// 무기 전환은 소유 클라이언트가 먼저 하고 서버에 알리므로 예측과 서버가 거의 같은 무기로 계산한다
	const AWDWeapon* Weapon = Character && Character->GetEquipment() ? Character->GetEquipment()->GetCurrentWeapon() : nullptr;
	const float Boost = (IsSpeedBoosted() ? SpeedBoostScale : 1.f) * (SlowZone ? SlowZone->MoveSpeedScale : 1.f)
		* (Character ? Character->GetSurgeMoveSpeedScale() * Character->GetSmokeStealthMoveSpeedScale() : 1.f)
		* (Weapon ? Weapon->HeldMoveSpeedScale : 1.f);
	if (IsSlowWalking())
	{
		return FMath::Min(MaxSlowWalkSpeed, Super::GetMaxSpeed()) * Boost;
	}
	return Super::GetMaxSpeed() * Boost;
}

bool UWDCharacterMovementComponent::CanAttemptJump() const
{
	return !IsHeldInPlace() && Super::CanAttemptJump();
}

bool UWDCharacterMovementComponent::DoJump(bool bReplayingMoves, float DeltaTime)
{
	const AWDSlowZone* SlowZone = GetSlowZone();
	if (!SlowZone)
	{
		return Super::DoJump(bReplayingMoves, DeltaTime);
	}
	const float FullJumpZVelocity = JumpZVelocity;
	JumpZVelocity *= SlowZone->JumpScale;
	const bool bJumped = Super::DoJump(bReplayingMoves, DeltaTime);
	JumpZVelocity = FullJumpZVelocity;
	return bJumped;
}

const AWDSlowZone* UWDCharacterMovementComponent::GetSlowZone() const
{
	const UWDSlowZoneSubsystem* Zones = GetWorld() ? GetWorld()->GetSubsystem<UWDSlowZoneSubsystem>() : nullptr;
	if (!Zones || !UpdatedComponent || !CharacterOwner)
	{
		return nullptr;
	}
	return Zones->FindStrongest(UpdatedComponent->GetComponentLocation(), FGenericTeamId::GetTeamIdentifier(CharacterOwner));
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

void UWDCharacterMovementComponent::UpdateCharacterStateBeforeMovement(float DeltaSeconds)
{
	// 저장된 이동(서버로 보내는 앉기 플래그)은 이 함수 전에 기록되므로, 잠깐 바꿨다 되돌리면 플레이어 입력만 오간다.
	// 서버도 같은 판정(폭탄의 ActionCharacter)으로 앉혀 둘이 맞는다
	const bool bPlayerWantsToCrouch = bWantsToCrouch;
	bWantsToCrouch = bWantsToCrouch || IsHeldInPlace();
	Super::UpdateCharacterStateBeforeMovement(DeltaSeconds);
	bWantsToCrouch = bPlayerWantsToCrouch;
}

bool UWDCharacterMovementComponent::IsHeldInPlace() const
{
	const AWDCharacter* Character = Cast<AWDCharacter>(CharacterOwner);
	return Character && Character->IsHeldInPlace();
}

void UWDCharacterMovementComponent::OnMovementUpdated(float DeltaSeconds, const FVector& OldLocation, const FVector& OldVelocity)
{
	Super::OnMovementUpdated(DeltaSeconds, OldLocation, OldVelocity);
	KeepInSpawnArea();
	SpeedBoostTimeLeft = FMath::Max(SpeedBoostTimeLeft - DeltaSeconds, 0.f);
}

void UWDCharacterMovementComponent::KeepInSpawnArea()
{
	const AWDGameState* WDGameState = GetWorld()->GetGameState<AWDGameState>();
	const AWDPlayerState* WDPlayerState = CharacterOwner ? CharacterOwner->GetPlayerState<AWDPlayerState>() : nullptr;
	FBox Area;
	if (!UpdatedComponent || !WDGameState || !WDPlayerState || !WDGameState->IsBuyPhase() || !WDGameState->GetSpawnArea(WDPlayerState->GetTeamIndex(), Area))
	{
		return;
	}

	// 지상 평면에서 가장 가까운 안쪽 지점으로 돌려보내며 벽에 부딪힌 것처럼 처리한다
	const FVector Location = UpdatedComponent->GetComponentLocation();
	const FVector Inside(FMath::Clamp(Location.X, Area.Min.X, Area.Max.X), FMath::Clamp(Location.Y, Area.Min.Y, Area.Max.Y), Location.Z);
	if (Inside.Equals(Location))
	{
		return;
	}
	FHitResult Hit;
	SafeMoveUpdatedComponent(Inside - Location, UpdatedComponent->GetComponentQuat(), true, Hit);
	if (Inside.X != Location.X)
	{
		Velocity.X = 0.f;
	}
	if (Inside.Y != Location.Y)
	{
		Velocity.Y = 0.f;
	}
}

