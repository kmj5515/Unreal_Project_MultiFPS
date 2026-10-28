// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Game/WDEconomyTypes.h"
#include "Comms/WDChatTypes.h"
#include "Game/WDKillfeedEntry.h"
#include "GenericTeamAgentInterface.h"
#include "UI/WDHUDElementWidget.h"
#include "UI/WDMapImage.h"
#include "WDHUDElements.generated.h"

class AWDPlayerController;
class AWDWeapon;
class UAbilitySystemComponent;
class UBorder;
class UCanvasPanelSlot;
class UHorizontalBox;
class UVerticalBox;
struct FOnAttributeChangeData;
enum class EWDWeaponSlot : uint8;

namespace WDHUD
{
	/** The key of Slot as the player has it bound; the default layout's key otherwise. */
	FText GetSlotKeyName(const AWDPlayerController* Controller, EWDWeaponSlot Slot);
}

/** Health and armor bars, the balance and the rewards that just came in. Bottom left. */
UCLASS(meta = (DisableNativeTick))
class MULTIFPS_API UWDVitalsWidget : public UWDHUDElementWidget
{
	GENERATED_BODY()

protected:
	virtual void BuildDefaultLayout(UCanvasPanel& Root) override;
	virtual void BindController(AWDPlayerController& Controller) override;
	virtual void UnbindController(AWDPlayerController& Controller) override;
	virtual void OnPlayerStateChanged(AWDPlayerState* OldPlayerState, AWDPlayerState* NewPlayerState) override;

	/** Seconds a reward stays above the balance; another of the same kind meanwhile adds to it. */
	UPROPERTY(EditDefaultsOnly, Category = "HUD", meta = (ClampMin = "0", Units = "s"))
	float RewardLifetime = 2.5f;

	UPROPERTY(BlueprintReadOnly, Category = "HUD", meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> HealthText;

	UPROPERTY(BlueprintReadOnly, Category = "HUD", meta = (BindWidgetOptional))
	TObjectPtr<UProgressBar> HealthBar;

	/** Hidden while there is no armor. */
	UPROPERTY(BlueprintReadOnly, Category = "HUD", meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> ArmorText;

	/** Hidden while there is no armor. */
	UPROPERTY(BlueprintReadOnly, Category = "HUD", meta = (BindWidgetOptional))
	TObjectPtr<UProgressBar> ArmorBar;

	UPROPERTY(BlueprintReadOnly, Category = "HUD", meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> MoneyText;

	/** Gets one line per recent reward, newest last. */
	UPROPERTY(BlueprintReadOnly, Category = "HUD", meta = (BindWidgetOptional))
	TObjectPtr<UVerticalBox> RewardBox;

private:
	struct FReward
	{
		EWDRewardReason Reason = EWDRewardReason::Kill;
		int32 Amount = 0;
		int32 Experience = 0;
		double Time = 0.0;
		TWeakObjectPtr<UTextBlock> Text;
	};

	void HandleAttributeChanged(const FOnAttributeChangeData& Data);
	void HandleMoneyChanged(AWDPlayerState* ChangedPlayerState);
	void HandleRewardReceived(EWDRewardReason Reason, int32 Amount, int32 Experience);
	/** Adds a line with the rewards that fades the same way. */
	UTextBlock* AddLine(const FLinearColor& Color);
	/** Fades and removes rewards on RewardTimer. */
	void UpdateRewards();

	void RefreshVitals();
	void RefreshMoney();
	static FText DescribeReward(const FReward& Reward);

	TArray<FReward> Rewards;
	TWeakObjectPtr<UAbilitySystemComponent> BoundAbilitySystem;
	TArray<FDelegateHandle> AttributeHandles;
	FTimerHandle RewardTimer;
	int32 ShownHealth = INDEX_NONE;
	int32 ShownArmor = INDEX_NONE;
	int32 ShownMoney = INDEX_NONE;
};

/** Weapon name, magazine, reserve and reload state while the local player holds a weapon on foot. Bottom right. */
UCLASS(meta = (DisableNativeTick))
class MULTIFPS_API UWDWeaponInfoWidget : public UWDHUDElementWidget
{
	GENERATED_BODY()

protected:
	virtual void BuildDefaultLayout(UCanvasPanel& Root) override;
	virtual void OnCharacterChanged(AWDCharacter* OldCharacter, AWDCharacter* NewCharacter) override;
	virtual void NativeDestruct() override;

	UPROPERTY(BlueprintReadOnly, Category = "HUD", meta = (BindWidgetOptional))
	TObjectPtr<UWidget> WeaponPanel;

	UPROPERTY(BlueprintReadOnly, Category = "HUD", meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> WeaponNameText;

	UPROPERTY(BlueprintReadOnly, Category = "HUD", meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> AmmoText;

	/** " / reserve", and "RELOADING" while a reload runs. */
	UPROPERTY(BlueprintReadOnly, Category = "HUD", meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> ReserveText;

private:
	void BindWeapon(AWDWeapon* NewWeapon);
	void HandleWeaponChanged(AWDWeapon* NewWeapon, AWDWeapon* OldWeapon);
	void HandleAmmoChanged(AWDWeapon* Weapon);
	void HandleReloadStarted(AWDWeapon* Weapon);
	void HandleCharacterStateChanged(AWDCharacter* ChangedCharacter);
	void HandleReloadFinished();

	void Refresh();

	TWeakObjectPtr<AWDWeapon> BoundWeapon;
	FTimerHandle ReloadTimer;
	bool bReloading = false;
};

/**
 * The keys and charges of the agent's abilities, and the bomb while carried: a card for each thing the soldier carries
 * in the bomb and ability slots, lit while in hand, with the seconds until a spent charge comes back and, for an
 * uncharged ultimate, its points. Bottom middle. Counts down on a timer only while a charge is on its way.
 */
UCLASS(meta = (DisableNativeTick))
class MULTIFPS_API UWDAbilitiesWidget : public UWDHUDElementWidget
{
	GENERATED_BODY()

protected:
	virtual void BuildDefaultLayout(UCanvasPanel& Root) override;
	virtual void OnCharacterChanged(AWDCharacter* OldCharacter, AWDCharacter* NewCharacter) override;
	virtual void OnPlayerStateChanged(AWDPlayerState* OldPlayerState, AWDPlayerState* NewPlayerState) override;
	virtual void NativeDestruct() override;

	/** Gets a card per carried ability and the bomb. */
	UPROPERTY(BlueprintReadOnly, Category = "HUD", meta = (BindWidgetOptional))
	TObjectPtr<UHorizontalBox> CardRow;

private:
	struct FCard
	{
		TWeakObjectPtr<AWDWeapon> Weapon;
		TWeakObjectPtr<UBorder> Frame;
		TWeakObjectPtr<UTextBlock> KeyText;
		TWeakObjectPtr<UTextBlock> ChargesText;
		TWeakObjectPtr<UTextBlock> RechargeText;
	};

	void HandleWeaponsChanged();
	void HandleWeaponChanged(AWDWeapon* NewWeapon, AWDWeapon* OldWeapon);
	void HandleAmmoChanged(AWDWeapon* Weapon);
	void HandleCharacterStateChanged(AWDCharacter* ChangedCharacter);
	void HandleUltimatePointsChanged(AWDPlayerState* PlayerState);
	/** A card for each carried thing outside the arms' slots, following its charges. */
	void RebuildCards();
	void UnbindCards();
	void Refresh();

	TArray<FCard> Cards;
	FTimerHandle RechargeTimer;
};

/**
 * Crosshair that opens with the weapon's spread and fades as the sight comes up, a dot for weapons without spread,
 * and hit markers. Drawn in paint. The spread and aim are read on a timer only while they change: after a shot
 * until the bloom has recovered, and while the aim moves.
 */
UCLASS(meta = (DisableNativeTick))
class MULTIFPS_API UWDCrosshairWidget : public UWDHUDElementWidget
{
	GENERATED_BODY()

protected:
	virtual void BindController(AWDPlayerController& Controller) override;
	virtual void UnbindController(AWDPlayerController& Controller) override;
	virtual void OnCharacterChanged(AWDCharacter* OldCharacter, AWDCharacter* NewCharacter) override;
	virtual void OnScoreboardShownChanged() override;
	virtual void NativeDestruct() override;
	virtual int32 NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

	UPROPERTY(EditDefaultsOnly, Category = "HUD", meta = (ClampMin = "0", Units = "s"))
	float HitMarkerLifetime = 0.25f;

	/** How often the spread is read while it changes. */
	UPROPERTY(EditDefaultsOnly, Category = "HUD", meta = (ClampMin = "0.005", Units = "s"))
	float SpreadUpdateInterval = 1.f / 60.f;

private:
	void BindWeapon(AWDWeapon* NewWeapon);
	void HandleWeaponChanged(AWDWeapon* NewWeapon, AWDWeapon* OldWeapon);
	void HandleCharacterStateChanged(AWDCharacter* ChangedCharacter);
	void HandleSpreadMayChange();
	void HandleShotFired(AWDWeapon* Weapon);
	void HandleHitConfirmed(bool bKilled);

	/** Reads the spread, view angle and aim; stops the timer once neither the bloom nor the aim moves. */
	void UpdateSpread();

	TWeakObjectPtr<AWDWeapon> BoundWeapon;
	FDelegateHandle AimMovingHandle;
	FTimerHandle SpreadTimer;

	bool bShowCrosshair = false;
	bool bDot = false;
	float SpreadAngle = 0.f;
	float HalfFOV = 45.f;
	float Opacity = 1.f;

	double LastHitTime = -1.0;
	bool bLastHitKilled = false;
};

/** Arcs around the crosshair pointing where damage came from, turning with the view. Drawn in paint. */
UCLASS(meta = (DisableNativeTick))
class MULTIFPS_API UWDDamageIndicatorWidget : public UWDHUDElementWidget
{
	GENERATED_BODY()

protected:
	virtual void NativeOnInitialized() override;
	virtual void BindController(AWDPlayerController& Controller) override;
	virtual void UnbindController(AWDPlayerController& Controller) override;
	virtual void NativeDestruct() override;
	virtual int32 NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

	UPROPERTY(EditDefaultsOnly, Category = "HUD", meta = (ClampMin = "0", Units = "s"))
	float IndicatorLifetime = 1.5f;

private:
	struct FIndicator
	{
		FVector SourceLocation = FVector::ZeroVector;
		double Time = 0.0;
	};

	void HandleDamageTaken(const FVector& SourceLocation, float Damage);
	/** Drops expired indicators and hides the widget once none are left. */
	void PruneIndicators();

	TArray<FIndicator> Indicators;
	FTimerHandle PruneTimer;
};

/** Recent kills, newest last, fading out after a while. Top right. */
UCLASS(meta = (DisableNativeTick))
class MULTIFPS_API UWDKillfeedWidget : public UWDHUDElementWidget
{
	GENERATED_BODY()

protected:
	virtual void BuildDefaultLayout(UCanvasPanel& Root) override;
	virtual void BindController(AWDPlayerController& Controller) override;
	virtual void UnbindController(AWDPlayerController& Controller) override;
	virtual void NativeDestruct() override;

	UPROPERTY(EditDefaultsOnly, Category = "HUD", meta = (ClampMin = "0", Units = "s"))
	float EntryLifetime = 6.f;

	UPROPERTY(EditDefaultsOnly, Category = "HUD", meta = (ClampMin = "1"))
	int32 MaxEntries = 5;

	/** Gets one row per entry. */
	UPROPERTY(BlueprintReadOnly, Category = "HUD", meta = (BindWidgetOptional))
	TObjectPtr<UVerticalBox> EntryBox;

private:
	struct FEntry
	{
		TWeakObjectPtr<UWidget> Row;
		double Time = 0.0;
	};

	void HandleKillfeedEntry(const FWDKillfeedEntry& Entry);
	/** Fades the last second of each row and removes expired ones. */
	void UpdateEntries();
	UWidget* MakeRow(const FWDKillfeedEntry& Entry);

	TArray<FEntry> Entries;
	FTimerHandle FadeTimer;
};

/**
 * The latest chat messages at the left edge, newest last, each fading out after a while. Hidden while the chat box
 * (UWDChatWidget) is open, as it shows the messages itself in the same place.
 */
UCLASS(meta = (DisableNativeTick))
class MULTIFPS_API UWDChatLogWidget : public UWDHUDElementWidget
{
	GENERATED_BODY()

protected:
	virtual void BuildDefaultLayout(UCanvasPanel& Root) override;
	virtual void BindController(AWDPlayerController& Controller) override;
	virtual void UnbindController(AWDPlayerController& Controller) override;
	virtual void NativeDestruct() override;

	UPROPERTY(EditDefaultsOnly, Category = "HUD", meta = (ClampMin = "0", Units = "s"))
	float LineLifetime = 10.f;

	UPROPERTY(EditDefaultsOnly, Category = "HUD", meta = (ClampMin = "1"))
	int32 MaxLines = 6;

	/** Gets one line per message. */
	UPROPERTY(BlueprintReadOnly, Category = "HUD", meta = (BindWidgetOptional))
	TObjectPtr<UVerticalBox> LineBox;

private:
	struct FLine
	{
		TWeakObjectPtr<UWidget> Row;
		double Time = 0.0;
	};

	void HandleChatReceived(const FWDChatMessage& Message);
	void HandleInputOpenChanged(bool bOpen);
	/** Fades the last second of each line and removes expired ones. */
	void UpdateLines();

	TArray<FLine> Lines;
	FTimerHandle FadeTimer;
};

/**
 * Frame rate, frame time, game, render and GPU times and the ping, beside the minimap, while the player has it on
 * (the debug stats key, F3; remembered in UWDGameUserSettings). Read on a timer only while shown.
 */
UCLASS(meta = (DisableNativeTick))
class MULTIFPS_API UWDDebugStatsWidget : public UWDHUDElementWidget
{
	GENERATED_BODY()

protected:
	virtual void BuildDefaultLayout(UCanvasPanel& Root) override;
	virtual void BindController(AWDPlayerController& Controller) override;
	virtual void UnbindController(AWDPlayerController& Controller) override;
	virtual void NativeDestruct() override;

	/** Also the span the frame rate is averaged over. */
	UPROPERTY(EditDefaultsOnly, Category = "HUD", meta = (ClampMin = "0.05", Units = "s"))
	float UpdateInterval = 0.25f;

	UPROPERTY(BlueprintReadOnly, Category = "HUD", meta = (BindWidgetOptional))
	TObjectPtr<UWidget> StatsPanel;

	/** Frame rate and frame time. */
	UPROPERTY(BlueprintReadOnly, Category = "HUD", meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> FrameText;

	/** Game, render and GPU times. */
	UPROPERTY(BlueprintReadOnly, Category = "HUD", meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> ThreadText;

	UPROPERTY(BlueprintReadOnly, Category = "HUD", meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> NetText;

private:
	/** Shows or hides the overlay as the settings say, and runs the timer only while shown. */
	void HandleDebugStatsToggled();
	void Refresh();

	uint64 LastFrameCounter = 0;
	double LastRefreshTime = 0.0;
	FTimerHandle UpdateTimer;
};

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
 * Markers placed over the world: the team's pings (who placed it, what it marks and how far). They stay on screen when
 * out of view, at the screen edge toward them (behind the player too) with an arrow pointing the way. Drawn in paint,
 * as they follow the view every frame; hidden while there is nothing to mark.
 */
UCLASS(meta = (DisableNativeTick))
class MULTIFPS_API UWDWorldMarkersWidget : public UWDHUDElementWidget
{
	GENERATED_BODY()

protected:
	virtual void NativeConstruct() override;
	virtual void BindController(AWDPlayerController& Controller) override;
	virtual void UnbindController(AWDPlayerController& Controller) override;
	virtual void OnPlayerStateChanged(AWDPlayerState* OldPlayerState, AWDPlayerState* NewPlayerState) override;
	virtual void OnLocalTeamChanged() override;
	virtual int32 NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

private:
	void HandlePingsChanged();

	/** Shown while there are teammates or a ping to mark. */
	void UpdateVisibility();

	/** Each living teammate's name over their head, where they are in view, walls or not. */
	void PaintTeammates(const APlayerController& Controller, const FVector& ViewLocation, const FRotator& ViewRotation, const FGeometry& Geometry,
		FSlateWindowElementList& OutDrawElements, int32 LayerId) const;

	/**
	 * Where on screen a marker for Location goes: where it projects when in view, otherwise on the screen edge toward
	 * it, Inset in from the edge. Returns whether it went to the edge, with OutDirection the way to it on screen.
	 */
	static bool PlaceMarker(const APlayerController& Controller, const FVector& ViewLocation, const FRotator& ViewRotation, const FVector& Location,
		const FVector2f& Size, float Inset, FVector2f& OutCenter, FVector2f& OutDirection);
	/** An arrow just outside a marker of Radius at Center, pointing along Direction. */
	static void DrawEdgeArrow(FSlateWindowElementList& OutDrawElements, int32 LayerId, const FGeometry& Geometry, const FVector2f& Center, float Radius,
		const FVector2f& Direction, const FLinearColor& Color);
};

/**
 * A square minimap in the top left corner: the level's map image around the local player, turned so their view
 * points up, with the local team's players, the team's pings (kept at the edge) and north. Drawn in paint, as it follows the view every frame; empty while there is no living pawn.
 */
UCLASS(meta = (DisableNativeTick))
class MULTIFPS_API UWDMinimapWidget : public UWDHUDElementWidget
{
	GENERATED_BODY()

protected:
	virtual void NativeConstruct() override;
	virtual int32 NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

	UPROPERTY(EditDefaultsOnly, Category = "HUD", meta = (ClampMin = "50"))
	float MinimapSize = 220.f;

	/** World distance from the middle of the minimap to its edge. */
	UPROPERTY(EditDefaultsOnly, Category = "HUD", meta = (ClampMin = "1000", Units = "cm"))
	float MinimapRange = 4000.f;

private:
	UPROPERTY(Transient)
	FWDMapImage Image;
};

/**
 * A compass strip at the bottom centre: the directions and bearings around the local player's view, their heading,
 * and the directions of the team's pings. Drawn in paint; empty while there is no living pawn.
 */
UCLASS(meta = (DisableNativeTick))
class MULTIFPS_API UWDCompassWidget : public UWDHUDElementWidget
{
	GENERATED_BODY()

protected:
	virtual int32 NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

	UPROPERTY(EditDefaultsOnly, Category = "HUD", meta = (ClampMin = "100"))
	float CompassWidth = 480.f;

	UPROPERTY(EditDefaultsOnly, Category = "HUD", meta = (ClampMin = "10"))
	float CompassHeight = 34.f;

	/** How much of the horizon the strip spans. */
	UPROPERTY(EditDefaultsOnly, Category = "HUD", meta = (ClampMin = "30", ClampMax = "360", Units = "deg"))
	float CompassSpan = 180.f;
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

/** Short messages for the player (AWDPlayerController::ShowNotice), the latest one for NoticeDuration. Upper centre. */
UCLASS(meta = (DisableNativeTick))
class MULTIFPS_API UWDNoticeWidget : public UWDHUDElementWidget
{
	GENERATED_BODY()

protected:
	virtual void BuildDefaultLayout(UCanvasPanel& Root) override;
	virtual void BindController(AWDPlayerController& Controller) override;
	virtual void UnbindController(AWDPlayerController& Controller) override;
	virtual void NativeDestruct() override;

	UPROPERTY(EditDefaultsOnly, Category = "HUD", meta = (ClampMin = "0.5", Units = "s"))
	float NoticeDuration = 5.f;

	UPROPERTY(BlueprintReadOnly, Category = "HUD", meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> NoticeText;

private:
	void HandleNotice(const FText& Message);
	void HideNotice();

	FTimerHandle HideTimer;
};
