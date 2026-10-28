// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "GenericTeamAgentInterface.h"
#include "WDVehicleSeatComponent.generated.h"

class AController;
class AWDCharacter;

UENUM(BlueprintType)
enum class EWDSeatRole : uint8
{
	/** Possesses the vehicle and drives or flies it. One per vehicle. */
	Driver,
	/** Will operate a mounted weapon once vehicles carry one; until then fires its own weapons like a passenger. */
	Gunner,
	Passenger,
};

USTRUCT(BlueprintType)
struct FWDVehicleSeat
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Seat")
	EWDSeatRole Role = EWDSeatRole::Passenger;

	/** Occupant capsule centre (about hip height) relative to the vehicle root. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Seat")
	FVector Location = FVector::ZeroVector;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Seat")
	FRotator Rotation = FRotator::ZeroRotator;

	/** Preferred exit point relative to the vehicle root. The mirrored side, the rear and the roof are tried when it is blocked. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Seat")
	FVector ExitLocation = FVector::ZeroVector;

	/** Hides the occupant, for enclosed seats. A hidden occupant cannot be shot either. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Seat")
	bool bHideOccupant = false;

	/** The occupant can fire, aim and throw its own weapons from the seat. Never from the Driver seat. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Seat")
	bool bCanUseWeapons = true;
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FWDOnSeatsChanged, UWDVehicleSeatComponent*, SeatComponent);

/**
 * Seats of a vehicle or aircraft. The server assigns seats and moves possession; clients receive the
 * occupant list here and each character's own seat through AWDCharacter.
 *
 * The Driver seat possesses the vehicle pawn. Other occupants keep possessing their character, attached to the seat.
 */
UCLASS(ClassGroup = (MultiFPS), meta = (BlueprintSpawnableComponent))
class MULTIFPS_API UWDVehicleSeatComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UWDVehicleSeatComponent();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	/** Server: seats Character in SeatIndex, or in the first free seat when SeatIndex is INDEX_NONE. */
	bool EnterSeat(AWDCharacter* Character, int32 SeatIndex = INDEX_NONE);

	/** Server: moves a seated Character to a free seat, handing vehicle control over when the Driver seat is involved. */
	bool SwitchSeat(AWDCharacter* Character, int32 NewSeatIndex);

	/** Server: puts Character outside the vehicle. A driver's controller goes back to the character. */
	void ExitSeat(AWDCharacter* Character);

	/** Server: frees Character's seat without moving it or changing possession, for a character being destroyed. */
	void ReleaseSeat(AWDCharacter* Character);

	/** Server: a locked vehicle, such as a wreck, takes nobody in. Those aboard stay until they leave. */
	void SetLocked(bool bInLocked);
	bool IsLocked() const { return bLocked; }

	/** INDEX_NONE when every seat is taken or the vehicle is locked. Without bAllowDriver the Driver seat counts as taken. */
	int32 FindFreeSeat(bool bAllowDriver = true) const;
	bool HasFreeSeat() const { return FindFreeSeat() != INDEX_NONE; }
	int32 GetSeatIndexOf(const AWDCharacter* Character) const;
	AWDCharacter* GetOccupant(int32 SeatIndex) const;
	AWDCharacter* GetDriver() const { return GetOccupant(GetDriverSeatIndex()); }
	int32 GetDriverSeatIndex() const;
	const FWDVehicleSeat* GetSeat(int32 SeatIndex) const;
	int32 GetNumSeats() const { return SeatLayout.Num(); }

	/** Eye position of a seated character, relative to the vehicle root. */
	FVector GetSeatEyeLocation(int32 SeatIndex) const;

	APawn* GetVehiclePawn() const;

	/** The driver's team, or the first occupant's without a driver. NoTeam when empty, so anyone may attack it. */
	FGenericTeamId GetOccupantTeam() const;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Seats")
	TArray<FWDVehicleSeat> SeatLayout;

	UPROPERTY(BlueprintAssignable, Category = "Seats")
	FWDOnSeatsChanged OnSeatsChanged;

protected:
	UFUNCTION()
	void OnRep_Occupants();

	bool IsDriverSeat(int32 SeatIndex) const;

	/** The controller steering Character: the vehicle's own while Character is in the Driver seat. */
	AController* GetControllerOf(const AWDCharacter* Character, int32 SeatIndex) const;

	/** First unblocked spot for Character's capsule around the seat's exit point, falling back to the roof. */
	FVector FindExitLocation(int32 SeatIndex, const AWDCharacter* Character) const;

	/** One entry per SeatLayout entry; null when free. */
	UPROPERTY(ReplicatedUsing = OnRep_Occupants)
	TArray<TObjectPtr<AWDCharacter>> Occupants;

	UPROPERTY(Replicated)
	bool bLocked = false;

	/** Server: where each occupant took their seat, parallel to Occupants, for the transport reward. */
	TArray<FVector> SeatedFrom;
};
