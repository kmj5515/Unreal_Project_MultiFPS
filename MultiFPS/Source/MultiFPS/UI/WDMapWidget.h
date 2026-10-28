// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "UI/WDMapImage.h"
#include "UI/WDMenuWidget.h"
#include "WDMapWidget.generated.h"

class APlayerStart;
class AWDControlZone;
class AWDGameState;
class AWDPlayerState;
class UButton;
class UTextBlock;

/** A team spawn point, a squadmate or the active zone was clicked; the others are null. */
DECLARE_DELEGATE_ThreeParams(FWDOnSpawnPicked, APlayerStart* /*Start*/, AWDPlayerState* /*Squadmate*/, AWDControlZone* /*Zone*/);

/**
 * The map itself, drawn in paint: the level's top-down image (AWDMapInfo) or a plain field sized to the spawns and
 * zones, a 1 km grid, the control zones, the local team's base and spawn points (the picked one marked), other
 * teams' bases, and the local team's players. While SetCanPickSpawn is on, clicking near one of the team's spawn
 * points, near a squadmate who can be spawned on, or on the active zone while the team holds it, picks it.
 *
 * +X is up and +Y is right, as in the map image.
 */
UCLASS(meta = (DisableNativeTick))
class MULTIFPS_API UWDMapViewWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	void SetCanPickSpawn(bool bCan) { bCanPickSpawn = bCan; }

	FWDOnSpawnPicked OnSpawnPicked;

protected:
	virtual void NativeConstruct() override;
	virtual int32 NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;
	virtual FReply NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;

	/** Clicks this close to a spawn point or squadmate, in widget units, pick it; the zone takes clicks inside its circle too. */
	UPROPERTY(EditDefaultsOnly, Category = "Map", meta = (ClampMin = "1"))
	float PickRadius = 18.f;

private:
	/** Finds the map image, the spawns and the zones; they are level actors, so once is enough. */
	void GatherWorld();

	/** The local player's squadmates the map offers to spawn on: on foot, alive and not down. */
	TArray<AWDPlayerState*> GetSpawnableSquadmates() const;

	/** The active zone while the map offers to spawn around it, as the local team holds it; else null. */
	AWDControlZone* GetSpawnableZone() const;

	/** The square the map fills inside Geometry. */
	void GetMapSquare(const FGeometry& Geometry, FVector2f& OutOrigin, float& OutSize) const;
	FVector2f WorldToMap(const FVector& Location, const FVector2f& Origin, float Size) const;

	AWDGameState* GetWDGameState() const;
	int32 GetLocalTeam() const;

	UPROPERTY(Transient)
	FWDMapImage Image;

	TArray<TWeakObjectPtr<APlayerStart>> Starts;
	TArray<TWeakObjectPtr<AWDControlZone>> Zones;
	bool bCanPickSpawn = false;
};

/**
 * The map screen: the map, and while the local player is dead the deploy panel beside it: when they can respawn,
 * where (a team spawn point or a squadmate, clicked on the map), the deploy button, which respawns them as soon as
 * the respawn delay allows, and buttons to watch teammates meanwhile (closing the map), for a random spawn and for
 * the loadout. Opened with the map key, and by AWDHUD when the local player dies; a death-opened one closes on respawn.
 *
 * Nothing here ticks. The panel follows the PlayerState's spawn info and the possessed pawn through events; only
 * the respawn countdown runs on a timer, while there is one.
 *
 * Without a designer layout the widget builds a default one in code. A Blueprint subclass can supply its own
 * layout instead and bind any of the BindWidgetOptional widgets by name.
 */
UCLASS(meta = (DisableNativeTick))
class MULTIFPS_API UWDMapWidget : public UWDMenuWidget
{
	GENERATED_BODY()

public:
	UWDMapWidget(const FObjectInitializer& ObjectInitializer);

protected:
	virtual void NativeOnInitialized() override;
	virtual void NativeOnActivated() override;
	virtual void NativeOnDeactivated() override;
	virtual const UInputAction* GetToggleAction(const UWDPlayerInputConfig& Config) const override;

	UPROPERTY(EditDefaultsOnly, Category = "Map", meta = (ClampMin = "0.05", Units = "s"))
	float CountdownInterval = 0.25f;

	UPROPERTY(BlueprintReadOnly, Category = "Map", meta = (BindWidgetOptional))
	TObjectPtr<UWDMapViewWidget> MapView;

	UPROPERTY(BlueprintReadOnly, Category = "Map", meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> TitleText;

	/** The respawn countdown, or how to pick a spawn. */
	UPROPERTY(BlueprintReadOnly, Category = "Map", meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> StatusText;

	/** Which spawn the next life starts at. */
	UPROPERTY(BlueprintReadOnly, Category = "Map", meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> SpawnText;

	/** Holds the deploy controls; shown only while dead. */
	UPROPERTY(BlueprintReadOnly, Category = "Map", meta = (BindWidgetOptional))
	TObjectPtr<UWidget> DeployPanel;

	/** Respawns as soon as the respawn delay is over. A text block as its content is relabelled while deploying. */
	UPROPERTY(BlueprintReadOnly, Category = "Map", meta = (BindWidgetOptional))
	TObjectPtr<UButton> DeployButton;

	/** Closes the map and watches a teammate until deploying. */
	UPROPERTY(BlueprintReadOnly, Category = "Map", meta = (BindWidgetOptional))
	TObjectPtr<UButton> SpectateButton;

	UPROPERTY(BlueprintReadOnly, Category = "Map", meta = (BindWidgetOptional))
	TObjectPtr<UButton> RandomSpawnButton;

	UPROPERTY(BlueprintReadOnly, Category = "Map", meta = (BindWidgetOptional))
	TObjectPtr<UButton> LoadoutButton;

private:
	void BuildDefaultLayout();

	void Bind();
	void Unbind();

	void HandleSpawnInfoChanged(AWDPlayerState* InPlayerState);
	UFUNCTION()
	void HandlePossessedPawnChanged(APawn* OldPawn, APawn* NewPawn);
	void HandleSpawnPicked(APlayerStart* Start, AWDPlayerState* Squadmate, AWDControlZone* Zone);
	void HandleDeployStateChanged();
	UFUNCTION()
	void HandleDeployClicked();
	UFUNCTION()
	void HandleSpectateClicked();
	UFUNCTION()
	void HandleRandomSpawnClicked();
	UFUNCTION()
	void HandleLoadoutClicked();

	/** Dead or not yet spawned: the deploy panel shows and the map takes spawn picks. */
	bool IsDeploying() const;
	/** Updates the panel, and runs the countdown timer while one counts. */
	void Refresh();

	TWeakObjectPtr<AWDPlayerState> PlayerState;
	FTimerHandle CountdownTimer;
	bool bBound = false;
};
