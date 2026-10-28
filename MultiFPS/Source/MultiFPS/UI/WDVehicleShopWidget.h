// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Game/WDVehicleShopTypes.h"
#include "UI/WDMenuWidget.h"
#include "GenericTeamAgentInterface.h"
#include "WDVehicleShopWidget.generated.h"

class AWDGameState;
class AWDPlayerController;
class AWDPlayerState;
class UButton;
class UPanelWidget;
class UTextBlock;

DECLARE_DELEGATE_OneParam(FWDOnShopEntryBuyClicked, int32 /*ItemIndex*/);

/** What one row of the shop shows besides the item itself. */
struct FWDVehicleShopEntryState
{
	/** Bought vehicles of the item the local team still has. */
	int32 ActiveCount = 0;
	/** 0 for no limit. */
	int32 MaxPerTeam = 0;
	/** Whole seconds until the team can buy it again; 0 when it can. */
	int32 CooldownSeconds = 0;
	bool bAffordable = false;
	/** Buyable as far as this client knows. The server decides. */
	bool bCanBuy = false;

	bool operator==(const FWDVehicleShopEntryState& Other) const
	{
		return ActiveCount == Other.ActiveCount && MaxPerTeam == Other.MaxPerTeam && CooldownSeconds == Other.CooldownSeconds
			&& bAffordable == Other.bAffordable && bCanBuy == Other.bCanBuy;
	}
};

/**
 * One catalog item in the shop: name, price, how many the team has out, why it cannot be bought and a buy button.
 * Created and kept up to date by UWDVehicleShopWidget.
 *
 * Without a designer layout the widget builds a default one in code. A Blueprint subclass can supply its own
 * layout instead and bind any of the BindWidgetOptional widgets by name.
 */
UCLASS(meta = (DisableNativeTick))
class MULTIFPS_API UWDVehicleShopEntryWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	void SetItem(int32 InItemIndex, const FText& DisplayName, int32 Price);
	/** Only touches the widgets when State differs from the one shown. */
	void SetState(const FWDVehicleShopEntryState& State);

	int32 GetItemIndex() const { return ItemIndex; }
	UButton* GetBuyButton() const { return BuyButton; }

	FWDOnShopEntryBuyClicked OnBuyClicked;

protected:
	virtual void NativeOnInitialized() override;

	/** The state changed, for Blueprint layouts. */
	UFUNCTION(BlueprintImplementableEvent, Category = "Vehicle Shop")
	void OnStateChanged(int32 ActiveCount, int32 MaxPerTeam, int32 CooldownSeconds, bool bAffordable, bool bCanBuy);

	UPROPERTY(BlueprintReadOnly, Category = "Vehicle Shop", meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> NameText;

	UPROPERTY(BlueprintReadOnly, Category = "Vehicle Shop", meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> PriceText;

	/** Bought vehicles out, against the team limit. */
	UPROPERTY(BlueprintReadOnly, Category = "Vehicle Shop", meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> StockText;

	/** Cooldown countdown, or why the item cannot be bought. */
	UPROPERTY(BlueprintReadOnly, Category = "Vehicle Shop", meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> StatusText;

	UPROPERTY(BlueprintReadOnly, Category = "Vehicle Shop", meta = (BindWidgetOptional))
	TObjectPtr<UButton> BuyButton;

private:
	void BuildDefaultLayout();

	UFUNCTION()
	void HandleBuyButtonClicked();

	int32 ItemIndex = INDEX_NONE;
	FWDVehicleShopEntryState ShownState;
	bool bStateShown = false;
};

/**
 * The vehicle shop, opened with the shop key on AWDHUD's menu layer. Lists the game state's vehicle catalog with
 * what the local team may buy and sends purchases to the server, which spawns the vehicle on a team pad.
 *
 * Nothing here ticks. The list follows the shop stock, the balance, the team and purchase results through their
 * events while the shop is open. Only cooldowns count down by themselves; they are re-read on a timer at
 * CooldownUpdateInterval that runs only while one is counting.
 *
 * Takes the cursor and stops game input while open. The shop key and CloseKeys close it (UWDMenuWidget).
 *
 * Without a designer layout the widget builds a default one in code. A Blueprint subclass can supply its own
 * layout instead and bind any of the BindWidgetOptional widgets by name; entries go into EntryList.
 */
UCLASS(meta = (DisableNativeTick))
class MULTIFPS_API UWDVehicleShopWidget : public UWDMenuWidget
{
	GENERATED_BODY()

public:
	UWDVehicleShopWidget(const FObjectInitializer& ObjectInitializer);

protected:
	virtual void NativeOnInitialized() override;
	virtual void NativeOnActivated() override;
	virtual void NativeOnDeactivated() override;
	virtual UWidget* NativeGetDesiredFocusTarget() const override;
	virtual const UInputAction* GetToggleAction(const UWDPlayerInputConfig& Config) const override;

	/** The server answered a purchase from this shop, for Blueprint layouts. */
	UFUNCTION(BlueprintImplementableEvent, Category = "Vehicle Shop")
	void OnPurchaseResult(int32 ItemIndex, EWDVehiclePurchaseResult Result);

	/** Created for each catalog item. */
	UPROPERTY(EditDefaultsOnly, Category = "Vehicle Shop")
	TSubclassOf<UWDVehicleShopEntryWidget> EntryClass;

	/** Seconds between cooldown reads while a cooldown counts down. */
	UPROPERTY(EditDefaultsOnly, Category = "Vehicle Shop", meta = (ClampMin = "0.05", Units = "s"))
	float CooldownUpdateInterval = 0.25f;

	/** Closes the shop once a purchase goes through. */
	UPROPERTY(EditDefaultsOnly, Category = "Vehicle Shop")
	bool bCloseOnPurchase = true;

	UPROPERTY(BlueprintReadOnly, Category = "Vehicle Shop", meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> MoneyText;

	/** Holds an entry per catalog item. */
	UPROPERTY(BlueprintReadOnly, Category = "Vehicle Shop", meta = (BindWidgetOptional))
	TObjectPtr<UPanelWidget> EntryList;

	/** How the last purchase went. */
	UPROPERTY(BlueprintReadOnly, Category = "Vehicle Shop", meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> MessageText;

private:
	void BuildDefaultLayout();

	void Bind();
	void Unbind();

	void HandleShopChanged(AWDGameState* InGameState);
	void HandleMoneyChanged(AWDPlayerState* InPlayerState);
	UFUNCTION()
	void HandleTeamChanged(AWDPlayerState* InPlayerState, FGenericTeamId NewTeamId);
	void HandlePurchaseResult(int32 ItemIndex, EWDVehiclePurchaseResult Result);
	void HandleBuyClicked(int32 ItemIndex);

	/** Makes an entry per catalog item when the catalog differs from the one listed. */
	void RebuildEntries();
	/** Updates the balance and every entry, and runs the cooldown timer while one counts down. */
	void RefreshEntries();
	void ShowMessage(const FText& Message, const FLinearColor& Color);

	static FText DescribeResult(EWDVehiclePurchaseResult Result, const FText& ItemName);

	TWeakObjectPtr<AWDGameState> GameState;
	TWeakObjectPtr<AWDPlayerState> PlayerState;
	TWeakObjectPtr<AWDPlayerController> Controller;
	TWeakObjectPtr<const UWDVehicleCatalog> ListedCatalog;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UWDVehicleShopEntryWidget>> Entries;

	FTimerHandle CooldownTimer;
	int32 ShownMoney = INDEX_NONE;
	/** Bought and not yet answered; the entries stay disabled meanwhile so one click cannot buy twice. */
	int32 PendingItemIndex = INDEX_NONE;
	bool bBound = false;
};
