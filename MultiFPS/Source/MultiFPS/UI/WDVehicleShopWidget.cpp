// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/WDVehicleShopWidget.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Engine/World.h"
#include "Game/WDGameState.h"
#include "Input/WDInputConfig.h"
#include "Player/WDPlayerController.h"
#include "Player/WDPlayerState.h"
#include "TimerManager.h"
#include "UI/WDUIStyle.h"

namespace WDVehicleShopStyle
{
	using namespace WDUIStyle;

	constexpr float PanelWidth = 620.f;
	constexpr float PriceWidth = 90.f;
	constexpr float StockWidth = 60.f;
	constexpr float StatusWidth = 90.f;
	constexpr float ButtonWidth = 90.f;
}

// ---- Entry

void UWDVehicleShopEntryWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();

	// A Blueprint subclass with its own layout already has a root
	if (WidgetTree && !WidgetTree->RootWidget)
	{
		BuildDefaultLayout();
	}
	if (BuyButton)
	{
		BuyButton->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleBuyButtonClicked);
	}
}

void UWDVehicleShopEntryWidget::BuildDefaultLayout()
{
	using namespace WDVehicleShopStyle;

	UBorder* Background = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("Root"));
	Background->SetBrushColor(Row);
	Background->SetPadding(FMargin(RowPadding));
	WidgetTree->RootWidget = Background;

	UHorizontalBox* Columns = WidgetTree->ConstructWidget<UHorizontalBox>();
	Background->SetContent(Columns);

	NameText = MakeText(*WidgetTree, 14, Text);
	if (UHorizontalBoxSlot* NameSlot = Columns->AddChildToHorizontalBox(NameText))
	{
		NameSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		NameSlot->SetVerticalAlignment(VAlign_Center);
	}
	PriceText = MakeText(*WidgetTree, 14, Money);
	AddColumn(*WidgetTree, Columns, PriceText, PriceWidth);
	StockText = MakeText(*WidgetTree, 12, DimText);
	AddColumn(*WidgetTree, Columns, StockText, StockWidth);
	StatusText = MakeText(*WidgetTree, 12, DimText);
	AddColumn(*WidgetTree, Columns, StatusText, StatusWidth);

	BuyButton = MakeButton(*WidgetTree, NSLOCTEXT("WDVehicleShop", "Buy", "BUY"));
	AddColumn(*WidgetTree, Columns, BuyButton, ButtonWidth);
}

void UWDVehicleShopEntryWidget::SetItem(int32 InItemIndex, const FText& DisplayName, int32 Price)
{
	ItemIndex = InItemIndex;
	bStateShown = false;

	if (NameText)
	{
		NameText->SetText(DisplayName);
	}
	if (PriceText)
	{
		PriceText->SetText(FText::Format(NSLOCTEXT("WDVehicleShop", "Price", "${0}"), FText::AsNumber(Price)));
	}
}

void UWDVehicleShopEntryWidget::SetState(const FWDVehicleShopEntryState& State)
{
	using namespace WDVehicleShopStyle;

	if (bStateShown && State == ShownState)
	{
		return;
	}
	bStateShown = true;
	ShownState = State;

	if (PriceText)
	{
		PriceText->SetColorAndOpacity(FSlateColor(State.bAffordable ? Money : Bad));
	}
	if (StockText)
	{
		StockText->SetText(State.MaxPerTeam > 0
			? FText::Format(NSLOCTEXT("WDVehicleShop", "StockOfMax", "{0}/{1}"), FText::AsNumber(State.ActiveCount), FText::AsNumber(State.MaxPerTeam))
			: FText::AsNumber(State.ActiveCount));
	}
	if (StatusText)
	{
		FText Status;
		FLinearColor Color = DimText;
		if (State.CooldownSeconds > 0)
		{
			Status = FText::Format(NSLOCTEXT("WDVehicleShop", "Cooldown", "{0}s"), FText::AsNumber(State.CooldownSeconds));
			Color = Warning;
		}
		else if (State.MaxPerTeam > 0 && State.ActiveCount >= State.MaxPerTeam)
		{
			Status = NSLOCTEXT("WDVehicleShop", "Limit", "LIMIT");
			Color = Bad;
		}
		else if (State.bAffordable)
		{
			Status = NSLOCTEXT("WDVehicleShop", "Ready", "READY");
			Color = Money;
		}
		StatusText->SetText(Status);
		StatusText->SetColorAndOpacity(FSlateColor(Color));
	}
	if (BuyButton)
	{
		BuyButton->SetIsEnabled(State.bCanBuy);
	}

	OnStateChanged(State.ActiveCount, State.MaxPerTeam, State.CooldownSeconds, State.bAffordable, State.bCanBuy);
}

void UWDVehicleShopEntryWidget::HandleBuyButtonClicked()
{
	OnBuyClicked.ExecuteIfBound(ItemIndex);
}

// ---- Shop

UWDVehicleShopWidget::UWDVehicleShopWidget(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	EntryClass = UWDVehicleShopEntryWidget::StaticClass();
}

const UInputAction* UWDVehicleShopWidget::GetToggleAction(const UWDPlayerInputConfig& Config) const
{
	return Config.ShopAction;
}

void UWDVehicleShopWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();

	// A Blueprint subclass with its own layout already has a root
	if (WidgetTree && !WidgetTree->RootWidget)
	{
		BuildDefaultLayout();
	}
}

void UWDVehicleShopWidget::BuildDefaultLayout()
{
	using namespace WDVehicleShopStyle;

	// Dims the game behind and catches clicks beside the panel
	UBorder* Root = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("Root"));
	Root->SetBrushColor(Backdrop);
	Root->SetHorizontalAlignment(HAlign_Center);
	Root->SetVerticalAlignment(VAlign_Center);
	WidgetTree->RootWidget = Root;

	UBorder* Background = WidgetTree->ConstructWidget<UBorder>();
	Background->SetBrushColor(Panel);
	Background->SetPadding(FMargin(PanelPadding));
	Root->SetContent(Background);

	// Fixed width so the panel does not shift as the readouts change
	USizeBox* Width = WidgetTree->ConstructWidget<USizeBox>();
	Width->SetWidthOverride(PanelWidth);
	Background->SetContent(Width);

	UVerticalBox* Rows = WidgetTree->ConstructWidget<UVerticalBox>();
	Width->SetContent(Rows);

	// Title and balance
	UHorizontalBox* Header = WidgetTree->ConstructWidget<UHorizontalBox>();
	UTextBlock* Title = MakeText(*WidgetTree, 20, Text);
	Title->SetText(NSLOCTEXT("WDVehicleShop", "Title", "VEHICLES"));
	if (UHorizontalBoxSlot* TitleSlot = Header->AddChildToHorizontalBox(Title))
	{
		TitleSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		TitleSlot->SetVerticalAlignment(VAlign_Center);
	}
	MoneyText = MakeText(*WidgetTree, 18, Money);
	if (UHorizontalBoxSlot* MoneySlot = Header->AddChildToHorizontalBox(MoneyText))
	{
		MoneySlot->SetVerticalAlignment(VAlign_Center);
	}
	Rows->AddChildToVerticalBox(Header);

	CloseHintText = MakeText(*WidgetTree, 11, DimText);
	Rows->AddChildToVerticalBox(CloseHintText);

	UVerticalBox* List = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("EntryList"));
	if (UVerticalBoxSlot* ListSlot = Rows->AddChildToVerticalBox(List))
	{
		ListSlot->SetPadding(FMargin(0.f, PanelPadding * 0.5f));
	}
	EntryList = List;

	MessageText = MakeText(*WidgetTree, 12, Text);
	Rows->AddChildToVerticalBox(MessageText);
}

void UWDVehicleShopWidget::NativeOnActivated()
{
	// Set up before activating, which moves focus to NativeGetDesiredFocusTarget
	Bind();
	PendingItemIndex = INDEX_NONE;
	ShowMessage(FText::GetEmpty(), WDVehicleShopStyle::Text);
	RebuildEntries();
	RefreshEntries();

	Super::NativeOnActivated();
}

void UWDVehicleShopWidget::NativeOnDeactivated()
{
	Unbind();
	PendingItemIndex = INDEX_NONE;

	Super::NativeOnDeactivated();
}

UWidget* UWDVehicleShopWidget::NativeGetDesiredFocusTarget() const
{
	// The first item that can be bought, for gamepad navigation; without one the shop focuses itself
	for (const UWDVehicleShopEntryWidget* Entry : Entries)
	{
		UButton* Button = Entry ? Entry->GetBuyButton() : nullptr;
		if (Button && Button->GetIsEnabled())
		{
			return Button;
		}
	}
	return Super::NativeGetDesiredFocusTarget();
}

void UWDVehicleShopWidget::Bind()
{
	if (bBound)
	{
		return;
	}
	bBound = true;

	Controller = GetOwningPlayer<AWDPlayerController>();
	PlayerState = GetOwningPlayerState<AWDPlayerState>();
	const UWorld* World = GetWorld();
	GameState = World ? World->GetGameState<AWDGameState>() : nullptr;

	if (AWDGameState* WDGameState = GameState.Get())
	{
		WDGameState->OnVehicleShopChanged.AddUObject(this, &ThisClass::HandleShopChanged);
	}
	if (AWDPlayerState* WDPlayerState = PlayerState.Get())
	{
		WDPlayerState->OnMoneyChanged.AddUObject(this, &ThisClass::HandleMoneyChanged);
		WDPlayerState->OnTeamChanged.AddUniqueDynamic(this, &ThisClass::HandleTeamChanged);
	}
	if (AWDPlayerController* WDController = Controller.Get())
	{
		WDController->OnVehiclePurchaseResult.AddUObject(this, &ThisClass::HandlePurchaseResult);
	}
}

void UWDVehicleShopWidget::Unbind()
{
	if (!bBound)
	{
		return;
	}
	bBound = false;

	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(CooldownTimer);
	}
	if (AWDGameState* WDGameState = GameState.Get())
	{
		WDGameState->OnVehicleShopChanged.RemoveAll(this);
	}
	if (AWDPlayerState* WDPlayerState = PlayerState.Get())
	{
		WDPlayerState->OnMoneyChanged.RemoveAll(this);
		WDPlayerState->OnTeamChanged.RemoveDynamic(this, &ThisClass::HandleTeamChanged);
	}
	if (AWDPlayerController* WDController = Controller.Get())
	{
		WDController->OnVehiclePurchaseResult.RemoveAll(this);
	}
}

void UWDVehicleShopWidget::HandleShopChanged(AWDGameState* InGameState)
{
	RebuildEntries();
	RefreshEntries();
}

void UWDVehicleShopWidget::HandleMoneyChanged(AWDPlayerState* InPlayerState)
{
	RefreshEntries();
}

void UWDVehicleShopWidget::HandleTeamChanged(AWDPlayerState* InPlayerState, FGenericTeamId NewTeamId)
{
	RefreshEntries();
}

void UWDVehicleShopWidget::HandleBuyClicked(int32 ItemIndex)
{
	AWDPlayerController* WDController = Controller.Get();
	if (!WDController || PendingItemIndex != INDEX_NONE)
	{
		return;
	}

	PendingItemIndex = ItemIndex;
	WDController->ServerPurchaseVehicle(ItemIndex);

	const UWDVehicleCatalog* Catalog = ListedCatalog.Get();
	ShowMessage(FText::Format(NSLOCTEXT("WDVehicleShop", "Buying", "Buying {0}..."), Catalog ? Catalog->GetItemDisplayName(ItemIndex) : FText::GetEmpty()),
		WDVehicleShopStyle::DimText);
	RefreshEntries();
}

void UWDVehicleShopWidget::HandlePurchaseResult(int32 ItemIndex, EWDVehiclePurchaseResult Result)
{
	if (ItemIndex == PendingItemIndex)
	{
		PendingItemIndex = INDEX_NONE;
	}

	const UWDVehicleCatalog* Catalog = ListedCatalog.Get();
	const bool bPurchased = Result == EWDVehiclePurchaseResult::Purchased;
	ShowMessage(DescribeResult(Result, Catalog ? Catalog->GetItemDisplayName(ItemIndex) : FText::GetEmpty()),
		bPurchased ? WDVehicleShopStyle::Money : WDVehicleShopStyle::Bad);
	OnPurchaseResult(ItemIndex, Result);

	if (bPurchased && bCloseOnPurchase)
	{
		DeactivateWidget();
		return;
	}
	RefreshEntries();
}

void UWDVehicleShopWidget::RebuildEntries()
{
	const AWDGameState* WDGameState = GameState.Get();
	const UWDVehicleCatalog* Catalog = WDGameState ? WDGameState->GetVehicleCatalog() : nullptr;
	const int32 NumItems = Catalog ? Catalog->GetNumItems() : 0;
	if (Catalog == ListedCatalog.Get() && Entries.Num() == NumItems)
	{
		return;
	}
	ListedCatalog = Catalog;

	for (UWDVehicleShopEntryWidget* Entry : Entries)
	{
		if (Entry)
		{
			Entry->OnBuyClicked.Unbind();
			Entry->RemoveFromParent();
		}
	}
	Entries.Reset();

	if (!EntryList || !EntryClass)
	{
		return;
	}
	for (int32 ItemIndex = 0; ItemIndex < NumItems; ++ItemIndex)
	{
		UWDVehicleShopEntryWidget* Entry = CreateWidget<UWDVehicleShopEntryWidget>(this, EntryClass);
		if (!Entry)
		{
			continue;
		}
		Entry->SetItem(ItemIndex, Catalog->GetItemDisplayName(ItemIndex), Catalog->GetItem(ItemIndex)->Price);
		Entry->OnBuyClicked.BindUObject(this, &ThisClass::HandleBuyClicked);
		if (UVerticalBoxSlot* EntrySlot = Cast<UVerticalBoxSlot>(EntryList->AddChild(Entry)))
		{
			EntrySlot->SetPadding(FMargin(0.f, 0.f, 0.f, WDVehicleShopStyle::RowSpacing));
		}
		Entries.Add(Entry);
	}
}

void UWDVehicleShopWidget::RefreshEntries()
{
	const AWDGameState* WDGameState = GameState.Get();
	const AWDPlayerState* WDPlayerState = PlayerState.Get();
	const UWDVehicleCatalog* Catalog = ListedCatalog.Get();

	const int32 Money = WDPlayerState ? WDPlayerState->GetMoney() : 0;
	if (MoneyText && Money != ShownMoney)
	{
		ShownMoney = Money;
		MoneyText->SetText(FText::Format(NSLOCTEXT("WDVehicleShop", "Money", "${0}"), FText::AsNumber(Money)));
	}

	const int32 Team = WDPlayerState ? WDPlayerState->GetTeamIndex() : INDEX_NONE;
	bool bCoolingDown = false;
	for (UWDVehicleShopEntryWidget* Entry : Entries)
	{
		if (!Entry)
		{
			continue;
		}
		const int32 ItemIndex = Entry->GetItemIndex();
		const FWDVehicleShopItem* Item = Catalog ? Catalog->GetItem(ItemIndex) : nullptr;

		FWDVehicleShopEntryState State;
		if (Item && WDGameState && Team != INDEX_NONE)
		{
			const float Cooldown = WDGameState->GetVehicleCooldownRemaining(Team, ItemIndex);
			bCoolingDown |= Cooldown > 0.f;

			State.ActiveCount = WDGameState->GetVehicleStock(Team, ItemIndex).ActiveCount;
			State.MaxPerTeam = Item->MaxPerTeam;
			State.CooldownSeconds = FMath::CeilToInt(Cooldown);
			State.bAffordable = Money >= Item->Price;
			State.bCanBuy = State.bAffordable && State.CooldownSeconds == 0
				&& (State.MaxPerTeam == 0 || State.ActiveCount < State.MaxPerTeam)
				&& PendingItemIndex == INDEX_NONE;
		}
		Entry->SetState(State);
	}

	// Count down only while something is cooling down and the shop is open
	if (UWorld* World = GetWorld())
	{
		FTimerManager& TimerManager = World->GetTimerManager();
		if (bCoolingDown && IsActivated())
		{
			if (!TimerManager.IsTimerActive(CooldownTimer))
			{
				TimerManager.SetTimer(CooldownTimer, this, &ThisClass::RefreshEntries, CooldownUpdateInterval, true);
			}
		}
		else
		{
			TimerManager.ClearTimer(CooldownTimer);
		}
	}
}

void UWDVehicleShopWidget::ShowMessage(const FText& Message, const FLinearColor& Color)
{
	if (MessageText)
	{
		MessageText->SetText(Message);
		MessageText->SetColorAndOpacity(FSlateColor(Color));
	}
}

FText UWDVehicleShopWidget::DescribeResult(EWDVehiclePurchaseResult Result, const FText& ItemName)
{
	switch (Result)
	{
	case EWDVehiclePurchaseResult::Purchased:
		return FText::Format(NSLOCTEXT("WDVehicleShop", "Purchased", "{0} is waiting on your team's pad."), ItemName);
	case EWDVehiclePurchaseResult::Unavailable:
		return NSLOCTEXT("WDVehicleShop", "Unavailable", "Vehicles cannot be bought right now.");
	case EWDVehiclePurchaseResult::NotEnoughMoney:
		return NSLOCTEXT("WDVehicleShop", "NotEnoughMoney", "Not enough money.");
	case EWDVehiclePurchaseResult::CoolingDown:
		return FText::Format(NSLOCTEXT("WDVehicleShop", "CoolingDown", "Your team bought a {0} too recently."), ItemName);
	case EWDVehiclePurchaseResult::TeamLimitReached:
		return FText::Format(NSLOCTEXT("WDVehicleShop", "TeamLimitReached", "Your team already has as many of the {0} as it may."), ItemName);
	case EWDVehiclePurchaseResult::NoFreePad:
		return FText::Format(NSLOCTEXT("WDVehicleShop", "NoFreePad", "No free pad for the {0}; clear one and try again."), ItemName);
	}
	return FText::GetEmpty();
}
