// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Game/WDEconomyTypes.h"
#include "UI/WDHUDElementWidget.h"
#include "WDHUDPlayerElements.generated.h"

class AWDPlayerController;
class AWDWeapon;
class UAbilitySystemComponent;
class UBorder;
class UHorizontalBox;
class UVerticalBox;
struct FOnAttributeChangeData;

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
