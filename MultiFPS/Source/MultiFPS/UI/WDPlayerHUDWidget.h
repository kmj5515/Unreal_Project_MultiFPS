// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "WDPlayerHUDWidget.generated.h"

class AGameStateBase;
class AWDGameState;
class UCanvasPanel;
class UWDHUDElementWidget;

/**
 * The local player's HUD, put on screen by AWDHUD. Stacks the ElementClasses over the whole screen and keeps them
 * up to date with the local player's context: the game state (which can replicate after the HUD exists), the
 * PlayerState (which arrives with the local team), the character controlled on foot, and whether the scoreboard
 * is up (held, or always after the match).
 */
UCLASS(meta = (DisableNativeTick))
class MULTIFPS_API UWDPlayerHUDWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	UWDPlayerHUDWidget(const FObjectInitializer& ObjectInitializer);

protected:
	virtual void NativeOnInitialized() override;
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;

	/** Created in order; later ones draw over earlier ones. */
	UPROPERTY(EditDefaultsOnly, Category = "HUD")
	TArray<TSubclassOf<UWDHUDElementWidget>> ElementClasses;

private:
	/** Hands the elements the current game state, PlayerState and character. */
	void RefreshContext();
	void RefreshScoreboard();

	void BindGameState(AGameStateBase* NewGameState);
	void UnbindGameState();

	UFUNCTION()
	void HandlePossessedPawnChanged(APawn* OldPawn, APawn* NewPawn);
	void HandleScoreboardRequested(bool bVisible);
	void HandleLocalTeamChanged(AWDGameState* GameState);
	void HandlePhaseChanged(AWDGameState* GameState);

	UPROPERTY(Transient)
	TArray<TObjectPtr<UWDHUDElementWidget>> Elements;

	TWeakObjectPtr<AWDGameState> BoundGameState;
	FDelegateHandle GameStateSetHandle;
	bool bScoreboardRequested = false;
};
