// Copyright Epic Games, Inc. All Rights Reserved.

#include "Vehicle/WDVehicleSeatComponent.h"
#include "Character/WDCharacter.h"
#include "Components/CapsuleComponent.h"
#include "Engine/World.h"
#include "Game/WDGameMode.h"
#include "GameFramework/PlayerController.h"
#include "Net/UnrealNetwork.h"
#include "MultiFPS.h"

UWDVehicleSeatComponent::UWDVehicleSeatComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	SetIsReplicatedByDefault(true);
}

void UWDVehicleSeatComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(UWDVehicleSeatComponent, Occupants);
	DOREPLIFETIME(UWDVehicleSeatComponent, bLocked);
}

void UWDVehicleSeatComponent::BeginPlay()
{
	Super::BeginPlay();

	if (GetOwner()->HasAuthority())
	{
		Occupants.SetNum(SeatLayout.Num());
		SeatedFrom.SetNum(SeatLayout.Num());
	}
}

void UWDVehicleSeatComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	// A destroyed vehicle drops everyone off where they are
	if (EndPlayReason == EEndPlayReason::Destroyed && GetOwner()->HasAuthority())
	{
		for (AWDCharacter* Occupant : TArray<AWDCharacter*>(Occupants))
		{
			if (Occupant)
			{
				ExitSeat(Occupant);
			}
		}
	}

	Super::EndPlay(EndPlayReason);
}

bool UWDVehicleSeatComponent::EnterSeat(AWDCharacter* Character, int32 SeatIndex)
{
	if (!GetOwner()->HasAuthority() || !Character || Character->IsSeated() || bLocked)
	{
		return false;
	}

	if (SeatIndex == INDEX_NONE)
	{
		SeatIndex = FindFreeSeat();
	}
	if (!Occupants.IsValidIndex(SeatIndex) || Occupants[SeatIndex])
	{
		return false;
	}

	AController* Controller = Character->GetController();

	Occupants[SeatIndex] = Character;
	SeatedFrom[SeatIndex] = Character->GetActorLocation();
	Character->SetSeatAssignment(this, SeatIndex);

	if (Controller && IsDriverSeat(SeatIndex))
	{
		Controller->Possess(GetVehiclePawn());
	}

	UE_LOGF(LogMultiFPS, Log, "%ls entered %ls seat %d", *Character->GetName(), *GetOwner()->GetName(), SeatIndex);
	OnSeatsChanged.Broadcast(this);
	return true;
}

bool UWDVehicleSeatComponent::SwitchSeat(AWDCharacter* Character, int32 NewSeatIndex)
{
	const int32 OldSeatIndex = GetSeatIndexOf(Character);
	if (!GetOwner()->HasAuthority() || bLocked || OldSeatIndex == INDEX_NONE || !Occupants.IsValidIndex(NewSeatIndex) || Occupants[NewSeatIndex])
	{
		return false;
	}

	AController* Controller = GetControllerOf(Character, OldSeatIndex);
	if (Controller && IsDriverSeat(OldSeatIndex))
	{
		Controller->Possess(Character);
	}

	Occupants[OldSeatIndex] = nullptr;
	Occupants[NewSeatIndex] = Character;
	// A ride counts from the seat it is made in, so a driver moving over is not paid for their own driving
	SeatedFrom[NewSeatIndex] = Character->GetActorLocation();
	// After the possession change, since restarting a pawn resets its movement mode
	Character->SetSeatAssignment(this, NewSeatIndex);

	if (Controller && IsDriverSeat(NewSeatIndex))
	{
		Controller->Possess(GetVehiclePawn());
	}

	OnSeatsChanged.Broadcast(this);
	return true;
}

void UWDVehicleSeatComponent::ExitSeat(AWDCharacter* Character)
{
	const int32 SeatIndex = GetSeatIndexOf(Character);
	if (!GetOwner()->HasAuthority() || SeatIndex == INDEX_NONE)
	{
		return;
	}

	AController* DriverController = IsDriverSeat(SeatIndex) ? GetControllerOf(Character, SeatIndex) : nullptr;
	const FVector ExitLocation = FindExitLocation(SeatIndex, Character);

	Occupants[SeatIndex] = nullptr;
	Character->ClearSeatAssignment(ExitLocation, GetOwner()->GetVelocity());

	// A wreck is locked, and those still aboard died with it
	AWDGameMode* GameMode = GetWorld()->GetAuthGameMode<AWDGameMode>();
	if (GameMode && !bLocked && !IsDriverSeat(SeatIndex))
	{
		GameMode->PassengerDelivered(Character, GetDriver(), FVector::Dist(SeatedFrom[SeatIndex], ExitLocation));
	}

	if (DriverController)
	{
		DriverController->Possess(Character);

		// Control rotation stayed where it was on entry; face the way the vehicle points instead
		const FRotator ExitRotation(0.f, GetOwner()->GetActorRotation().Yaw, 0.f);
		if (APlayerController* PlayerController = Cast<APlayerController>(DriverController))
		{
			PlayerController->ClientSetRotation(ExitRotation);
		}
		else
		{
			DriverController->SetControlRotation(ExitRotation);
		}
	}

	UE_LOGF(LogMultiFPS, Log, "%ls left %ls seat %d", *Character->GetName(), *GetOwner()->GetName(), SeatIndex);
	OnSeatsChanged.Broadcast(this);
}

void UWDVehicleSeatComponent::ReleaseSeat(AWDCharacter* Character)
{
	const int32 SeatIndex = GetSeatIndexOf(Character);
	if (!GetOwner()->HasAuthority() || SeatIndex == INDEX_NONE)
	{
		return;
	}

	Occupants[SeatIndex] = nullptr;
	OnSeatsChanged.Broadcast(this);
}

void UWDVehicleSeatComponent::SetLocked(bool bInLocked)
{
	if (GetOwner()->HasAuthority())
	{
		bLocked = bInLocked;
	}
}

int32 UWDVehicleSeatComponent::FindFreeSeat(bool bAllowDriver) const
{
	if (bLocked)
	{
		return INDEX_NONE;
	}
	for (int32 SeatIndex = 0; SeatIndex < Occupants.Num(); ++SeatIndex)
	{
		if (!Occupants[SeatIndex] && (bAllowDriver || !IsDriverSeat(SeatIndex)))
		{
			return SeatIndex;
		}
	}
	return INDEX_NONE;
}

FGenericTeamId UWDVehicleSeatComponent::GetOccupantTeam() const
{
	if (const AWDCharacter* Driver = GetDriver())
	{
		return Driver->GetGenericTeamId();
	}
	for (const AWDCharacter* Occupant : Occupants)
	{
		if (Occupant)
		{
			return Occupant->GetGenericTeamId();
		}
	}
	return FGenericTeamId::NoTeam;
}

int32 UWDVehicleSeatComponent::GetSeatIndexOf(const AWDCharacter* Character) const
{
	return Character ? Occupants.IndexOfByKey(Character) : INDEX_NONE;
}

AWDCharacter* UWDVehicleSeatComponent::GetOccupant(int32 SeatIndex) const
{
	return Occupants.IsValidIndex(SeatIndex) ? Occupants[SeatIndex].Get() : nullptr;
}

int32 UWDVehicleSeatComponent::GetDriverSeatIndex() const
{
	return SeatLayout.IndexOfByPredicate([](const FWDVehicleSeat& Seat) { return Seat.Role == EWDSeatRole::Driver; });
}

const FWDVehicleSeat* UWDVehicleSeatComponent::GetSeat(int32 SeatIndex) const
{
	return SeatLayout.IsValidIndex(SeatIndex) ? &SeatLayout[SeatIndex] : nullptr;
}

FVector UWDVehicleSeatComponent::GetSeatEyeLocation(int32 SeatIndex) const
{
	const FWDVehicleSeat* Seat = GetSeat(SeatIndex);
	if (!Seat)
	{
		return FVector::ZeroVector;
	}
	return Seat->Location + Seat->Rotation.RotateVector(FVector(0.f, 0.f, GetDefault<AWDCharacter>()->BaseEyeHeight));
}

APawn* UWDVehicleSeatComponent::GetVehiclePawn() const
{
	return Cast<APawn>(GetOwner());
}

void UWDVehicleSeatComponent::OnRep_Occupants()
{
	OnSeatsChanged.Broadcast(this);
}

bool UWDVehicleSeatComponent::IsDriverSeat(int32 SeatIndex) const
{
	const FWDVehicleSeat* Seat = GetSeat(SeatIndex);
	return Seat && Seat->Role == EWDSeatRole::Driver;
}

AController* UWDVehicleSeatComponent::GetControllerOf(const AWDCharacter* Character, int32 SeatIndex) const
{
	if (IsDriverSeat(SeatIndex))
	{
		const APawn* Vehicle = GetVehiclePawn();
		return Vehicle ? Vehicle->GetController() : nullptr;
	}
	return Character->GetController();
}

FVector UWDVehicleSeatComponent::FindExitLocation(int32 SeatIndex, const AWDCharacter* Character) const
{
	const FTransform VehicleTransform = GetOwner()->GetActorTransform();
	const FVector Exit = SeatLayout[SeatIndex].ExitLocation;

	FVector BoundsOrigin;
	FVector BoundsExtent;
	GetOwner()->GetActorBounds(true, BoundsOrigin, BoundsExtent);

	float CapsuleRadius = 0.f;
	float CapsuleHalfHeight = 0.f;
	Character->GetCapsuleComponent()->GetScaledCapsuleSize(CapsuleRadius, CapsuleHalfHeight);

	const FVector Roof = BoundsOrigin + FVector(0.f, 0.f, BoundsExtent.Z + CapsuleHalfHeight + 10.f);

	const FVector Candidates[] =
	{
		VehicleTransform.TransformPosition(Exit),
		VehicleTransform.TransformPosition(FVector(Exit.X, -Exit.Y, Exit.Z)),
		VehicleTransform.TransformPosition(FVector(-BoundsExtent.Size2D() - CapsuleRadius, 0.f, Exit.Z)),
	};

	const FCollisionShape Capsule = FCollisionShape::MakeCapsule(CapsuleRadius, CapsuleHalfHeight);
	const FCollisionQueryParams Params(SCENE_QUERY_STAT(WDSeatExit), false, Character);
	for (const FVector& Candidate : Candidates)
	{
		if (!GetWorld()->OverlapBlockingTestByChannel(Candidate, FQuat::Identity, ECC_Pawn, Capsule, Params))
		{
			return Candidate;
		}
	}
	return Roof;
}
