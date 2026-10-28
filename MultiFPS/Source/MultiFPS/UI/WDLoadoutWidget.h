// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "UI/WDMenuWidget.h"
#include "Weapon/WDWeapon.h"
#include "WDLoadoutWidget.generated.h"

class AWDGameState;
class AWDPlayerController;
class AWDPlayerState;
class UButton;
class UPanelWidget;
class UTextBlock;
class UWDLoadoutSaveGame;
class UWDWeaponCatalog;

/**
 * A button with a name and a detail beside it, such as a weapon and its price. UWDLoadoutWidget makes one per weapon
 * and preset action and listens to OnClicked.
 *
 * Without a designer layout the widget builds a default one in code. A Blueprint subclass can supply its own
 * layout instead and bind any of the BindWidgetOptional widgets by name.
 */
UCLASS(meta = (DisableNativeTick))
class MULTIFPS_API UWDLoadoutButtonWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	void SetLabel(const FText& Label, const FText& Detail);
	/** Picked buttons are shown at full strength, the rest dimmed. */
	void SetSelected(bool bSelected);
	void SetDetailColor(const FLinearColor& Color);

	UButton* GetButton() const { return Button; }

	FSimpleDelegate OnClicked;

protected:
	virtual void NativeOnInitialized() override;

	UPROPERTY(BlueprintReadOnly, Category = "Loadout", meta = (BindWidgetOptional))
	TObjectPtr<UButton> Button;

	UPROPERTY(BlueprintReadOnly, Category = "Loadout", meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> LabelText;

	UPROPERTY(BlueprintReadOnly, Category = "Loadout", meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> DetailText;

private:
	void BuildDefaultLayout();

	UFUNCTION()
	void HandleClicked();
};

/**
 * The loadout screen: a weapon per slot from the game state's weapon catalog, what the pick costs at the next spawn
 * against the balance, and presets kept on this machine. Each change goes to the server straight away and is
 * remembered as the loadout to send on the next join. The pick is paid at every spawn and lost on death; a player
 * who cannot pay spawns with the free default loadout. Weapons above the player's level are shown with the level
 * that unlocks them and cannot be picked.
 *
 * Opened with the loadout key, and by AWDHUD when the local player dies. Nothing here ticks: the screen follows the
 * catalog, the balance and the server's copy of the pick through their events while open.
 *
 * Without a designer layout the widget builds a default one in code. A Blueprint subclass can supply its own
 * layout instead and bind any of the BindWidgetOptional widgets by name; slot rows go into SlotList and preset
 * buttons into PresetList.
 */
UCLASS(meta = (DisableNativeTick))
class MULTIFPS_API UWDLoadoutWidget : public UWDMenuWidget
{
	GENERATED_BODY()

public:
	UWDLoadoutWidget(const FObjectInitializer& ObjectInitializer);

protected:
	virtual void NativeOnInitialized() override;
	virtual void NativeOnActivated() override;
	virtual void NativeOnDeactivated() override;
	virtual UWidget* NativeGetDesiredFocusTarget() const override;
	virtual const UInputAction* GetToggleAction(const UWDPlayerInputConfig& Config) const override;

	/** Created for every weapon and preset action. */
	UPROPERTY(EditDefaultsOnly, Category = "Loadout")
	TSubclassOf<UWDLoadoutButtonWidget> ButtonClass;

	UPROPERTY(BlueprintReadOnly, Category = "Loadout", meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> MoneyText;

	/** Gets a row per weapon slot. */
	UPROPERTY(BlueprintReadOnly, Category = "Loadout", meta = (BindWidgetOptional))
	TObjectPtr<UPanelWidget> SlotList;

	/** What the pick costs at the next spawn. */
	UPROPERTY(BlueprintReadOnly, Category = "Loadout", meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> TotalText;

	/** Gets the load and save buttons of every preset. */
	UPROPERTY(BlueprintReadOnly, Category = "Loadout", meta = (BindWidgetOptional))
	TObjectPtr<UPanelWidget> PresetList;

	UPROPERTY(BlueprintReadOnly, Category = "Loadout", meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> MessageText;

private:
	struct FWeaponButton
	{
		TWeakObjectPtr<UWDLoadoutButtonWidget> Widget;
		TSubclassOf<AWDWeapon> WeaponClass;
		int32 Price = 0;
		int32 UnlockLevel = 1;
	};

	void BuildDefaultLayout();

	void Bind();
	void Unbind();

	void HandleCatalogChanged(AWDGameState* InGameState);
	void HandleMoneyChanged(AWDPlayerState* InPlayerState);
	void HandleSelectionChanged(AWDPlayerState* InPlayerState);
	/** The level may have changed. */
	void HandleInfoChanged(AWDPlayerState* InPlayerState);

	/** A row of weapon buttons per slot when the catalog differs from the one listed, and the preset buttons. */
	void RebuildButtons();
	/** Highlights the pick, marks what is locked and prices the pick against the balance. */
	void Refresh();

	/** Takes the server's copy of the pick, filling empty slots with the catalog's free weapons. */
	void ReadSelection();
	void Pick(TSubclassOf<AWDWeapon> WeaponClass);
	/** Sends the pick to the server and saves it as the one to send on the next join. */
	void Commit();
	void SavePreset(int32 PresetIndex);
	void LoadPreset(int32 PresetIndex);

	TArray<TSubclassOf<AWDWeapon>> GetPickedWeapons() const;
	int32 GetPlayerLevel() const;
	FText DescribePreset(int32 PresetIndex) const;
	void ShowMessage(const FText& Message, const FLinearColor& Color);
	UWDLoadoutButtonWidget* MakeButton(UPanelWidget& Parent, const FText& Label, const FText& Detail, float Width);

	TWeakObjectPtr<AWDGameState> GameState;
	TWeakObjectPtr<AWDPlayerState> PlayerState;
	TWeakObjectPtr<AWDPlayerController> Controller;
	TWeakObjectPtr<const UWDWeaponCatalog> ListedCatalog;

	UPROPERTY(Transient)
	TObjectPtr<UWDLoadoutSaveGame> SaveGame;

	TArray<FWeaponButton> WeaponButtons;
	TArray<TWeakObjectPtr<UWDLoadoutButtonWidget>> PresetLoadButtons;

	/** The weapon picked for each EWDWeaponSlot, null where nothing is. */
	TArray<TSubclassOf<AWDWeapon>> Picked;
	bool bBound = false;
};
