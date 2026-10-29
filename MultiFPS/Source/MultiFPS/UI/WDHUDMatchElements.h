// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GenericTeamAgentInterface.h"
#include "UI/WDHUDElementWidget.h"
#include "WDHUDMatchElements.generated.h"

class AWDPlayerController;
class UBorder;
class UCanvasPanelSlot;
class UHorizontalBox;
class UVerticalBox;

/**
 * Time left in the round phase, rounds won with progress to the win and players alive per team, and the round with the
 * local side. Top centre.
 */
UCLASS(meta = (DisableNativeTick))
class MULTIFPS_API UWDMatchStatusWidget : public UWDHUDElementWidget
{
	GENERATED_BODY()

protected:
	virtual void BuildDefaultLayout(UCanvasPanel& Root) override;
	virtual void OnGameStateChanged(AWDGameState* OldGameState, AWDGameState* NewGameState) override;
	virtual void OnPlayerStateChanged(AWDPlayerState* OldPlayerState, AWDPlayerState* NewPlayerState) override;
	virtual void OnLocalTeamChanged() override;
	virtual void NativeDestruct() override;

	UPROPERTY(BlueprintReadOnly, Category = "HUD", meta = (BindWidgetOptional))
	TObjectPtr<UWidget> TimePanel;

	UPROPERTY(BlueprintReadOnly, Category = "HUD", meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> TimeText;

	/** Gets one box per team, the local team first. */
	UPROPERTY(BlueprintReadOnly, Category = "HUD", meta = (BindWidgetOptional))
	TObjectPtr<UHorizontalBox> TeamBox;

	UPROPERTY(BlueprintReadOnly, Category = "HUD", meta = (BindWidgetOptional))
	TObjectPtr<UWidget> RoundPanel;

	/** The round number, the local team's side and the buy phase. */
	UPROPERTY(BlueprintReadOnly, Category = "HUD", meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> RoundText;

private:
	struct FTeamCells
	{
		int32 Team = INDEX_NONE;
		TWeakObjectPtr<UBorder> Panel;
		TWeakObjectPtr<UTextBlock> Name;
		TWeakObjectPtr<UTextBlock> Score;
		TWeakObjectPtr<UProgressBar> Bar;
		/** A mark per player, those alive first. */
		TWeakObjectPtr<UHorizontalBox> AliveBox;
		int32 ShownMembers = INDEX_NONE;
		int32 ShownAlive = INDEX_NONE;
	};

	void HandleScoresChanged(AWDGameState* ChangedGameState);
	void HandlePhaseChanged(AWDGameState* ChangedGameState);
	void HandlePlayersChanged(AWDGameState* ChangedGameState);
	void HandleAliveChanged(AWDPlayerState* ChangedPlayerState);
	UFUNCTION()
	void HandleTeamChanged(AWDPlayerState* ChangedPlayerState, FGenericTeamId NewTeamId);

	/** Follows whether each player is alive and on which team. */
	void BindPlayers();
	void UnbindPlayers();

	void RebuildTeams();
	void RefreshScores();
	void RefreshRound();
	void RefreshAlive();
	/** The countdown, on ClockTimer while the match runs. */
	void RefreshClock();

	TArray<FTeamCells> TeamCells;
	TArray<TWeakObjectPtr<AWDPlayerState>> BoundPlayers;
	FTimerHandle ClockTimer;
};

/** The warmup countdown, the buy phase, each round's result and the match's. Upper centre. */
UCLASS(meta = (DisableNativeTick))
class MULTIFPS_API UWDMatchBannerWidget : public UWDHUDElementWidget
{
	GENERATED_BODY()

protected:
	virtual void BuildDefaultLayout(UCanvasPanel& Root) override;
	virtual void OnGameStateChanged(AWDGameState* OldGameState, AWDGameState* NewGameState) override;
	virtual void OnLocalTeamChanged() override;
	virtual void NativeDestruct() override;

	UPROPERTY(BlueprintReadOnly, Category = "HUD", meta = (BindWidgetOptional))
	TObjectPtr<UWidget> BannerPanel;

	UPROPERTY(BlueprintReadOnly, Category = "HUD", meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> TitleText;

	UPROPERTY(BlueprintReadOnly, Category = "HUD", meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> SubtitleText;

	/** After the match: the experience it earned the local player and their level. */
	UPROPERTY(BlueprintReadOnly, Category = "HUD", meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> ExperienceText;

private:
	void HandlePhaseChanged(AWDGameState* ChangedGameState);
	/** Shows the banner for the phase, and counts down on a timer while it is up. */
	void Refresh();

	FTimerHandle CountdownTimer;
};

/**
 * Teams and their players, best first, the local player marked: level, agent, ultimate points, credits (teammates'
 * only), kills, deaths and assists; below them the rounds so far, and after the match the local player's summary.
 * Up while held and after the match.
 */
UCLASS(meta = (DisableNativeTick))
class MULTIFPS_API UWDScoreboardWidget : public UWDHUDElementWidget
{
	GENERATED_BODY()

protected:
	virtual void BuildDefaultLayout(UCanvasPanel& Root) override;
	virtual void OnGameStateChanged(AWDGameState* OldGameState, AWDGameState* NewGameState) override;
	virtual void OnScoreboardShownChanged() override;
	virtual void OnLocalTeamChanged() override;
	virtual void NativeDestruct() override;

	UPROPERTY(EditDefaultsOnly, Category = "HUD", meta = (ClampMin = "0"))
	float BoardWidth = 780.f;

	UPROPERTY(BlueprintReadOnly, Category = "HUD", meta = (BindWidgetOptional))
	TObjectPtr<UWidget> BoardPanel;

	/** Gets the header, then a row per team followed by its players. */
	UPROPERTY(BlueprintReadOnly, Category = "HUD", meta = (BindWidgetOptional))
	TObjectPtr<UVerticalBox> RowBox;

private:
	/** Listens to the game state and every player while shown, and to nothing while hidden. */
	void UpdateBindings();
	void BindPlayers();
	void UnbindPlayers();

	void HandleGameStateChanged(AWDGameState* ChangedGameState);
	void HandlePlayerInfoChanged(AWDPlayerState* ChangedPlayerState);
	UFUNCTION()
	void HandleTeamChanged(AWDPlayerState* ChangedPlayerState, FGenericTeamId NewTeamId);

	/** The columns of a row. */
	struct FScoreRow
	{
		FText Level;
		FText Agent;
		FText Name;
		FText Ultimate;
		FText Credits;
		FText Kills;
		FText Deaths;
		FText Assists;
	};

	void Rebuild();
	void AddRow(const FScoreRow& Columns, const FLinearColor& Color, const FLinearColor& Background);
	/** A square per round played, in the winner's colour, marked with how it was won. */
	void AddRoundHistory(const AWDGameState& WDGameState, int32 LocalTeam);

	TArray<TWeakObjectPtr<AWDPlayerState>> BoundPlayers;
	TWeakObjectPtr<AWDGameState> BoundGameState;
	TWeakObjectPtr<UCanvasPanelSlot> BoardSlot;
};

/**
 * While the local player is dead: whom they watch, that they are out until the next round (with its countdown once
 * the round is decided), and the keys to switch teammates and open the map. The countdown runs on a timer while it
 * counts; the rest follows whom the controller spectates and the round phase.
 */
UCLASS(meta = (DisableNativeTick))
class MULTIFPS_API UWDSpectateWidget : public UWDHUDElementWidget
{
	GENERATED_BODY()

protected:
	virtual void BuildDefaultLayout(UCanvasPanel& Root) override;
	virtual void BindController(AWDPlayerController& Controller) override;
	virtual void UnbindController(AWDPlayerController& Controller) override;
	virtual void OnGameStateChanged(AWDGameState* OldGameState, AWDGameState* NewGameState) override;
	virtual void OnCharacterChanged(AWDCharacter* OldCharacter, AWDCharacter* NewCharacter) override;
	virtual void OnScoreboardShownChanged() override;
	virtual void NativeDestruct() override;

	UPROPERTY(EditDefaultsOnly, Category = "HUD", meta = (ClampMin = "0.05", Units = "s"))
	float CountdownInterval = 0.25f;

	UPROPERTY(BlueprintReadOnly, Category = "HUD", meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> TitleText;

	/** The watched teammate's name. */
	UPROPERTY(BlueprintReadOnly, Category = "HUD", meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> NameText;

	/** Out until the next round, or its countdown. */
	UPROPERTY(BlueprintReadOnly, Category = "HUD", meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> StatusText;

	UPROPERTY(BlueprintReadOnly, Category = "HUD", meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> HintText;

private:
	void HandleCharacterDied(AWDCharacter* DeadCharacter);
	void HandlePhaseChanged(AWDGameState* ChangedGameState);

	void Refresh();
	/** The keys from the player's mappings, so rebound keys show. */
	FText MakeHint() const;

	FTimerHandle CountdownTimer;
};

/** The bomb: how far the local player's plant or defuse is, and what they can do with it now. Lower centre. */
UCLASS(meta = (DisableNativeTick))
class MULTIFPS_API UWDBombWidget : public UWDHUDElementWidget
{
	GENERATED_BODY()

protected:
	virtual void BuildDefaultLayout(UCanvasPanel& Root) override;
	virtual void OnGameStateChanged(AWDGameState* OldGameState, AWDGameState* NewGameState) override;
	virtual void OnCharacterChanged(AWDCharacter* OldCharacter, AWDCharacter* NewCharacter) override;
	virtual void OnLocalTeamChanged() override;
	virtual void NativeDestruct() override;

	/** Up while the local player plants or defuses. */
	UPROPERTY(BlueprintReadOnly, Category = "HUD", meta = (BindWidgetOptional))
	TObjectPtr<UWidget> ActionPanel;

	UPROPERTY(BlueprintReadOnly, Category = "HUD", meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> ActionText;

	UPROPERTY(BlueprintReadOnly, Category = "HUD", meta = (BindWidgetOptional))
	TObjectPtr<UProgressBar> ActionBar;

	/** What the local player can do with the bomb: plant it, pick it up, defuse it. */
	UPROPERTY(BlueprintReadOnly, Category = "HUD", meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> HintText;

private:
	void HandleGameStateEvent(AWDGameState* ChangedGameState);
	void HandleCharacterDied(AWDCharacter* DeadCharacter);
	void Refresh();
	/** The bar, on ProgressTimer while a plant or defuse is under way. */
	void RefreshProgress();
	FText MakeHint() const;

	FTimerHandle ProgressTimer;
};
