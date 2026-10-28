// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "WDControlZone.generated.h"

class AGameStateBase;
class AWDControlZone;
class AWDGameState;
class UMaterialInstanceDynamic;
class UStaticMeshComponent;

DECLARE_MULTICAST_DELEGATE_OneParam(FWDOnZoneOccupantsChanged, AWDControlZone* /*Zone*/);

/**
 * A place the teams fight over. The game mode activates one zone at a time and scores the team
 * with the most living players inside it. Only the active zone is shown.
 */
UCLASS()
class MULTIFPS_API AWDControlZone : public AActor
{
	GENERATED_BODY()

public:
	AWDControlZone();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void PostInitializeComponents() override;
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	/** Server. */
	void SetActive(bool bNewActive);
	bool IsActive() const { return bActive; }

	/** Within Radius on the ground and HalfHeight above or below the zone. */
	bool IsInside(const FVector& Location) const;

	/** Server: living players of each team inside, counted by the game mode. */
	void SetTeamOccupants(const TArray<int32>& Counts);
	const TArray<int32>& GetTeamOccupants() const { return TeamOccupants; }

	/** GetTeamOccupants changed. Fires on every machine. */
	FWDOnZoneOccupantsChanged OnOccupantsChanged;

	/** The team with more players inside than any other, or INDEX_NONE. bContested is set when the lead is tied. */
	int32 GetLeadingTeam(bool& bOutContested) const;

	/** Team may spawn around the zone: it is active and Team holds it alone. */
	bool IsSpawnableFor(int32 Team) const;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Zone")
	FText ZoneName;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Zone", meta = (ClampMin = "100", Units = "cm"))
	float Radius = 1000.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Zone", meta = (ClampMin = "100", Units = "cm"))
	float HalfHeight = 600.f;

	/**
	 * While active the server builds navmesh this far beyond Radius (navigation is built only around invokers),
	 * so bots heading for the zone find their way in and around it.
	 */
	UPROPERTY(EditAnywhere, Category = "Zone|Navigation", meta = (ClampMin = "0", Units = "cm"))
	float NavigationMargin = 5000.f;

protected:
	UFUNCTION()
	void OnRep_Active();

	UFUNCTION()
	void OnRep_TeamOccupants();

	/** Shows the zone while active and colours it for the local player's team. */
	void UpdateVisuals();

	/** Server: navmesh around the zone while it is active. */
	void UpdateNavigationInvoker();

	/** Listens for the local team on the game state, which may replicate after the zone. */
	void BindGameState(AGameStateBase* GameState);
	void HandleLocalTeamChanged(AWDGameState* GameState);

	UPROPERTY(VisibleAnywhere, Category = "Zone")
	TObjectPtr<UStaticMeshComponent> PadMesh;

	UPROPERTY(VisibleAnywhere, Category = "Zone")
	TObjectPtr<UStaticMeshComponent> PoleMesh;

private:
	UPROPERTY(ReplicatedUsing = OnRep_Active)
	bool bActive = false;

	UPROPERTY(ReplicatedUsing = OnRep_TeamOccupants)
	TArray<int32> TeamOccupants;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> ZoneMaterial;

	TWeakObjectPtr<AWDGameState> BoundGameState;
	FDelegateHandle GameStateSetHandle;
};
