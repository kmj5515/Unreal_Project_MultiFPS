// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "TimerManager.h"
#include "WDHUDElementWidget.generated.h"

class AWDCharacter;
class AWDGameState;
class AWDPlayerController;
class AWDPlayerState;
class UCanvasPanel;
class UCanvasPanelSlot;
class UProgressBar;
class UTextBlock;

/**
 * One part of the local player's HUD, such as the vitals or the killfeed. UWDPlayerHUDWidget places it over the
 * whole screen and hands it the local player's context as it arrives and changes: the game state, the PlayerState
 * and the character the player controls on foot (null while driving or before spawning).
 *
 * Elements do not tick. They bind to the events of their context in the On...Changed hooks, unbinding from the old
 * one, and update from those. Timers cover what runs on a clock, such as countdowns and fades, and run only while
 * there is something to count or fade.
 *
 * Without a designer layout the element builds a default one in code. A Blueprint subclass can supply its own
 * layout instead and bind the BindWidgetOptional widgets by name.
 */
UCLASS(Abstract, meta = (DisableNativeTick))
class MULTIFPS_API UWDHUDElementWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	/** Called by UWDPlayerHUDWidget; null clears. Each change unbinds from the old object and binds to the new one. */
	void SetGameState(AWDGameState* NewGameState);
	void SetPlayerState(AWDPlayerState* NewPlayerState);
	void SetCharacter(AWDCharacter* NewCharacter);
	void SetScoreboardShown(bool bShown);
	/** The local player's team changed while its PlayerState stayed the same. */
	void NotifyLocalTeamChanged() { OnLocalTeamChanged(); }

protected:
	virtual void NativeOnInitialized() override;
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;

	/** Fills the full-screen Root with this element's default layout. */
	virtual void BuildDefaultLayout(UCanvasPanel& Root) {}

	/** The owning controller's events, bound while the element is on screen. */
	virtual void BindController(AWDPlayerController& Controller) {}
	virtual void UnbindController(AWDPlayerController& Controller) {}

	virtual void OnGameStateChanged(AWDGameState* OldGameState, AWDGameState* NewGameState) {}
	virtual void OnPlayerStateChanged(AWDPlayerState* OldPlayerState, AWDPlayerState* NewPlayerState) {}
	virtual void OnCharacterChanged(AWDCharacter* OldCharacter, AWDCharacter* NewCharacter) {}
	virtual void OnScoreboardShownChanged() {}
	virtual void OnLocalTeamChanged() {}

	AWDGameState* GetWDGameState() const { return CurrentGameState.Get(); }
	AWDPlayerState* GetWDPlayerState() const { return CurrentPlayerState.Get(); }
	AWDCharacter* GetCharacter() const { return CurrentCharacter.Get(); }
	AWDPlayerController* GetWDController() const;
	bool IsScoreboardShown() const { return bScoreboardShown; }

	/** The local player's team, or INDEX_NONE. */
	int32 GetLocalTeam() const;
	double GetWorldTime() const;

	/** Runs Method every Interval seconds until StopTimer, unless Handle already runs. */
	template <typename UserClass>
	void StartTimer(FTimerHandle& Handle, UserClass* Object, void (UserClass::*Method)(), float Interval)
	{
		UWorld* World = GetWorld();
		if (World && !World->GetTimerManager().IsTimerActive(Handle))
		{
			World->GetTimerManager().SetTimer(Handle, Object, Method, Interval, true);
		}
	}
	void StopTimer(FTimerHandle& Handle);

	// Helpers for building the default layout
	UTextBlock* MakeText(int32 FontSize, const FLinearColor& Color);
	UProgressBar* MakeBar(const FLinearColor& Color);
	/** Adds Content to Root at Anchor, its Alignment point Offset from there, sized to its content. */
	static UCanvasPanelSlot* AddToCanvas(UCanvasPanel& Root, UWidget* Content, const FVector2D& Anchor, const FVector2D& Alignment, const FVector2D& Offset);

	/** Sets Text only when it differs from the shown text, so unchanged readouts do no layout work. */
	static void SetTextIfChanged(UTextBlock* TextBlock, const FText& NewText);
	static void SetVisible(UWidget* Widget, bool bVisible);

private:
	void ClearContext();

	TWeakObjectPtr<AWDGameState> CurrentGameState;
	TWeakObjectPtr<AWDPlayerState> CurrentPlayerState;
	TWeakObjectPtr<AWDCharacter> CurrentCharacter;
	TWeakObjectPtr<AWDPlayerController> BoundController;
	bool bScoreboardShown = false;
};
