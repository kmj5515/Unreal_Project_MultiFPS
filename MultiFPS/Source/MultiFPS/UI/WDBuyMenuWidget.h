// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "UI/WDMenuWidget.h"
#include "Weapon/WDWeapon.h"
#include "WDBuyMenuWidget.generated.h"

class AWDCharacter;
class AWDGameState;
class AWDPlayerController;
class AWDPlayerState;
class UAbilitySystemComponent;
class UButton;
class UPanelWidget;
class UTextBlock;
class UWDEquipmentComponent;
class UWDWeaponCatalog;
struct FOnAttributeChangeData;

/**
 * A button with a name and a detail beside it, such as a weapon and its price. UWDBuyMenuWidget makes one per weapon
 * and listens to OnClicked.
 *
 * Without a designer layout the widget builds a default one in code. A Blueprint subclass can supply its own
 * layout instead and bind any of the BindWidgetOptional widgets by name.
 */
UCLASS(meta = (DisableNativeTick))
class MULTIFPS_API UWDBuyButtonWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	void SetLabel(const FText& Label, const FText& Detail);
	/** Carried weapons are shown at full strength, the rest dimmed. */
	void SetOwned(bool bOwned);
	void SetDetailColor(const FLinearColor& Color);
	void SetClickable(bool bClickable);

	UButton* GetButton() const { return Button; }

	FSimpleDelegate OnClicked;

protected:
	virtual void NativeOnInitialized() override;

	UPROPERTY(BlueprintReadOnly, Category = "Buy", meta = (BindWidgetOptional))
	TObjectPtr<UButton> Button;

	UPROPERTY(BlueprintReadOnly, Category = "Buy", meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> LabelText;

	UPROPERTY(BlueprintReadOnly, Category = "Buy", meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> DetailText;

private:
	void BuildDefaultLayout();

	UFUNCTION()
	void HandleClicked();
};

/**
 * The buy menu: the game state's weapon catalog in a row per slot and its armor in a row of its own, the balance,
 * and what the soldier carries. Clicking a weapon buys it at once in place of the one in its slot
 * (AWDGameMode::BuyWeapon), and armor in place of the armor there is (AWDGameMode::BuyArmor); clicking either again
 * in the same buy phase sells it back. Buying is only open in the buy phase; outside it the menu shows the prices.
 *
 * Opened with the shop key, and closed by itself when the buy phase ends. Nothing here ticks: the screen follows
 * the catalog, the phase, the balance, the soldier's weapons and the armor through their events while open.
 *
 * Without a designer layout the widget builds a default one in code. A Blueprint subclass can supply its own
 * layout instead and bind any of the BindWidgetOptional widgets by name; slot rows go into SlotList.
 */
UCLASS(meta = (DisableNativeTick))
class MULTIFPS_API UWDBuyMenuWidget : public UWDMenuWidget
{
	GENERATED_BODY()

public:
	UWDBuyMenuWidget(const FObjectInitializer& ObjectInitializer);

protected:
	virtual void NativeOnInitialized() override;
	virtual void NativeOnActivated() override;
	virtual void NativeOnDeactivated() override;
	virtual UWidget* NativeGetDesiredFocusTarget() const override;
	virtual const UInputAction* GetToggleAction(const UWDPlayerInputConfig& Config) const override;

	/** Created for every weapon. */
	UPROPERTY(EditDefaultsOnly, Category = "Buy")
	TSubclassOf<UWDBuyButtonWidget> ButtonClass;

	UPROPERTY(BlueprintReadOnly, Category = "Buy", meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> MoneyText;

	/** Whether buying is open, and how selling works. */
	UPROPERTY(BlueprintReadOnly, Category = "Buy", meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> StatusText;

	/** Gets a row per weapon slot with something for sale, then the armor row. */
	UPROPERTY(BlueprintReadOnly, Category = "Buy", meta = (BindWidgetOptional))
	TObjectPtr<UPanelWidget> SlotList;

private:
	struct FWeaponButton
	{
		TWeakObjectPtr<UWDBuyButtonWidget> Widget;
		TSubclassOf<AWDWeapon> WeaponClass;
		int32 Price = 0;
	};

	void BuildDefaultLayout();

	void Bind();
	void Unbind();
	/** Follows the weapons of the soldier the player controls now. */
	void BindEquipment();

	void HandleCatalogChanged(AWDGameState* InGameState);
	void HandlePhaseChanged(AWDGameState* InGameState);
	void HandleMoneyChanged(AWDPlayerState* InPlayerState);
	void HandleWeaponsChanged();
	void HandleArmorChanged(const FOnAttributeChangeData& Data);
	void HandleArmorPurchaseChanged(AWDPlayerState* InPlayerState);

	/** A row of weapon buttons per slot when the catalog differs from the one listed. */
	void RebuildButtons();
	/** Marks what is carried and prices the rest against the balance. */
	void Refresh();

	/** Buys WeaponClass, or sells it back when it was bought this buy phase. */
	void Click(TSubclassOf<AWDWeapon> WeaponClass);
	/** Buys the catalog's Armors[Index], or sells it back when it was bought this buy phase. */
	void ClickArmor(int32 Index);

	bool IsBuyOpen() const;
	UWDBuyButtonWidget* MakeButton(UPanelWidget& Parent, const FText& Label, const FText& Detail, float Width);

	TWeakObjectPtr<AWDGameState> GameState;
	TWeakObjectPtr<AWDPlayerState> PlayerState;
	TWeakObjectPtr<AWDPlayerController> Controller;
	TWeakObjectPtr<UWDEquipmentComponent> Equipment;
	TWeakObjectPtr<const UWDWeaponCatalog> ListedCatalog;

	TWeakObjectPtr<UAbilitySystemComponent> AbilitySystem;
	FDelegateHandle ArmorHandle;

	TArray<FWeaponButton> WeaponButtons;
	/** One per catalog armor, by index. */
	TArray<TWeakObjectPtr<UWDBuyButtonWidget>> ArmorButtons;
	bool bBound = false;
};
