// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/WDBuyMenuWidget.h"
#include "AbilitySystem/WDAttributeSet.h"
#include "AbilitySystemComponent.h"
#include "Blueprint/WidgetTree.h"
#include "Character/WDCharacter.h"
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
#include "UI/WDUIStyle.h"
#include "Weapon/WDEquipmentComponent.h"
#include "Weapon/WDWeaponCatalog.h"

#define LOCTEXT_NAMESPACE "WDBuyMenu"

namespace WDBuyMenuStyle
{
	using namespace WDUIStyle;

	constexpr float PanelWidth = 760.f;
	constexpr float SlotLabelWidth = 110.f;
	constexpr float WeaponButtonWidth = 190.f;
	// As many as fit across PanelWidth beside the slot's name
	constexpr int32 ButtonsPerRow = 3;
	constexpr float ArmorButtonWidth = 230.f;
	// Weapons not carried are tinted down so what is carried stands out
	const FLinearColor NotOwned(0.35f, 0.35f, 0.35f, 1.f);

	FText GetSlotName(EWDWeaponSlot Slot)
	{
		switch (Slot)
		{
		case EWDWeaponSlot::Primary: return LOCTEXT("Primary", "PRIMARY");
		case EWDWeaponSlot::Secondary: return LOCTEXT("Secondary", "SECONDARY");
		case EWDWeaponSlot::Melee: return LOCTEXT("Melee", "MELEE");
		default: return FText::GetEmpty();
		}
	}

	FText FormatPrice(int32 Price)
	{
		return Price > 0 ? FText::Format(LOCTEXT("Price", "${0}"), FText::AsNumber(Price)) : LOCTEXT("Free", "FREE");
	}
}

// ---- Button

void UWDBuyButtonWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();

	// A Blueprint subclass with its own layout already has a root
	if (WidgetTree && !WidgetTree->RootWidget)
	{
		BuildDefaultLayout();
	}
	if (Button)
	{
		Button->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleClicked);
	}
}

void UWDBuyButtonWidget::BuildDefaultLayout()
{
	using namespace WDBuyMenuStyle;

	Button = MakeButton(*WidgetTree, FText::GetEmpty(), 13);
	WidgetTree->RootWidget = Button;

	// Name on the left, detail on the right, in place of the plain label
	UHorizontalBox* Content = WidgetTree->ConstructWidget<UHorizontalBox>();
	LabelText = MakeText(*WidgetTree, 13, Text);
	if (UHorizontalBoxSlot* LabelSlot = Content->AddChildToHorizontalBox(LabelText))
	{
		LabelSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		LabelSlot->SetVerticalAlignment(VAlign_Center);
	}
	DetailText = MakeText(*WidgetTree, 12, Money);
	if (UHorizontalBoxSlot* DetailSlot = Content->AddChildToHorizontalBox(DetailText))
	{
		DetailSlot->SetPadding(FMargin(8.f, 0.f, 0.f, 0.f));
		DetailSlot->SetVerticalAlignment(VAlign_Center);
	}
	Button->SetContent(Content);
}

void UWDBuyButtonWidget::SetLabel(const FText& Label, const FText& Detail)
{
	if (LabelText)
	{
		LabelText->SetText(Label);
	}
	if (DetailText)
	{
		DetailText->SetText(Detail);
	}
}

void UWDBuyButtonWidget::SetOwned(bool bOwned)
{
	if (Button)
	{
		Button->SetBackgroundColor(bOwned ? FLinearColor::White : WDBuyMenuStyle::NotOwned);
	}
}

void UWDBuyButtonWidget::SetDetailColor(const FLinearColor& Color)
{
	if (DetailText)
	{
		DetailText->SetColorAndOpacity(FSlateColor(Color));
	}
}

void UWDBuyButtonWidget::SetClickable(bool bClickable)
{
	if (Button)
	{
		Button->SetIsEnabled(bClickable);
	}
}

void UWDBuyButtonWidget::HandleClicked()
{
	OnClicked.ExecuteIfBound();
}

// ---- Screen

UWDBuyMenuWidget::UWDBuyMenuWidget(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	ButtonClass = UWDBuyButtonWidget::StaticClass();
}

void UWDBuyMenuWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();

	// A Blueprint subclass with its own layout already has a root
	if (WidgetTree && !WidgetTree->RootWidget)
	{
		BuildDefaultLayout();
	}
}

void UWDBuyMenuWidget::BuildDefaultLayout()
{
	using namespace WDBuyMenuStyle;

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

	USizeBox* Width = WidgetTree->ConstructWidget<USizeBox>();
	Width->SetWidthOverride(PanelWidth);
	Background->SetContent(Width);

	UVerticalBox* Rows = WidgetTree->ConstructWidget<UVerticalBox>();
	Width->SetContent(Rows);

	// Title and balance
	UHorizontalBox* Header = WidgetTree->ConstructWidget<UHorizontalBox>();
	UTextBlock* Title = MakeText(*WidgetTree, 20, Text);
	Title->SetText(LOCTEXT("Title", "BUY"));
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

	StatusText = MakeText(*WidgetTree, 12, DimText);
	Rows->AddChildToVerticalBox(StatusText);
	CloseHintText = MakeText(*WidgetTree, 11, DimText);
	Rows->AddChildToVerticalBox(CloseHintText);

	UVerticalBox* Slots = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("SlotList"));
	if (UVerticalBoxSlot* SlotsSlot = Rows->AddChildToVerticalBox(Slots))
	{
		SlotsSlot->SetPadding(FMargin(0.f, PanelPadding * 0.5f, 0.f, 0.f));
	}
	SlotList = Slots;
}

const UInputAction* UWDBuyMenuWidget::GetToggleAction(const UWDPlayerInputConfig& Config) const
{
	return Config.ShopAction;
}

void UWDBuyMenuWidget::NativeOnActivated()
{
	// Set up before activating, which moves focus to NativeGetDesiredFocusTarget
	Bind();
	RebuildButtons();
	Refresh();

	Super::NativeOnActivated();
}

void UWDBuyMenuWidget::NativeOnDeactivated()
{
	Unbind();
	Super::NativeOnDeactivated();
}

UWidget* UWDBuyMenuWidget::NativeGetDesiredFocusTarget() const
{
	// The first weapon, for gamepad navigation; without one the screen focuses itself
	for (const FWeaponButton& Entry : WeaponButtons)
	{
		if (const UWDBuyButtonWidget* Widget = Entry.Widget.Get())
		{
			return Widget->GetButton();
		}
	}
	return Super::NativeGetDesiredFocusTarget();
}

void UWDBuyMenuWidget::Bind()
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
		WDGameState->OnWeaponCatalogChanged.AddUObject(this, &ThisClass::HandleCatalogChanged);
		WDGameState->OnPhaseChanged.AddUObject(this, &ThisClass::HandlePhaseChanged);
	}
	if (AWDPlayerState* WDPlayerState = PlayerState.Get())
	{
		WDPlayerState->OnMoneyChanged.AddUObject(this, &ThisClass::HandleMoneyChanged);
		WDPlayerState->OnArmorPurchaseChanged.AddUObject(this, &ThisClass::HandleArmorPurchaseChanged);
		AbilitySystem = WDPlayerState->GetAbilitySystemComponent();
		if (UAbilitySystemComponent* ArmorSystem = AbilitySystem.Get())
		{
			ArmorHandle = ArmorSystem->GetGameplayAttributeValueChangeDelegate(UWDAttributeSet::GetArmorAttribute()).AddUObject(this, &ThisClass::HandleArmorChanged);
		}
	}
	BindEquipment();
}

void UWDBuyMenuWidget::Unbind()
{
	if (!bBound)
	{
		return;
	}
	bBound = false;

	if (AWDGameState* WDGameState = GameState.Get())
	{
		WDGameState->OnWeaponCatalogChanged.RemoveAll(this);
		WDGameState->OnPhaseChanged.RemoveAll(this);
	}
	if (AWDPlayerState* WDPlayerState = PlayerState.Get())
	{
		WDPlayerState->OnMoneyChanged.RemoveAll(this);
		WDPlayerState->OnArmorPurchaseChanged.RemoveAll(this);
	}
	if (UAbilitySystemComponent* ArmorSystem = AbilitySystem.Get())
	{
		ArmorSystem->GetGameplayAttributeValueChangeDelegate(UWDAttributeSet::GetArmorAttribute()).Remove(ArmorHandle);
	}
	AbilitySystem.Reset();
	ArmorHandle.Reset();
	if (UWDEquipmentComponent* OldEquipment = Equipment.Get())
	{
		OldEquipment->OnWeaponsChanged.RemoveAll(this);
	}
	Equipment.Reset();
}

void UWDBuyMenuWidget::BindEquipment()
{
	const AWDCharacter* Soldier = Cast<AWDCharacter>(GetOwningPlayerPawn());
	UWDEquipmentComponent* NewEquipment = Soldier ? Soldier->GetEquipment() : nullptr;
	if (NewEquipment == Equipment.Get())
	{
		return;
	}
	if (UWDEquipmentComponent* OldEquipment = Equipment.Get())
	{
		OldEquipment->OnWeaponsChanged.RemoveAll(this);
	}
	Equipment = NewEquipment;
	if (NewEquipment)
	{
		NewEquipment->OnWeaponsChanged.AddUObject(this, &ThisClass::HandleWeaponsChanged);
	}
}

void UWDBuyMenuWidget::HandleCatalogChanged(AWDGameState* InGameState)
{
	RebuildButtons();
	Refresh();
}

void UWDBuyMenuWidget::HandlePhaseChanged(AWDGameState* InGameState)
{
	// The round is on: out of the way
	if (InGameState && InGameState->IsMatchInProgress() && InGameState->GetRound().Phase == EWDRoundPhase::Combat)
	{
		DeactivateWidget();
		return;
	}
	Refresh();
}

void UWDBuyMenuWidget::HandleMoneyChanged(AWDPlayerState* InPlayerState)
{
	Refresh();
}

void UWDBuyMenuWidget::HandleWeaponsChanged()
{
	Refresh();
}

void UWDBuyMenuWidget::HandleArmorChanged(const FOnAttributeChangeData& Data)
{
	Refresh();
}

void UWDBuyMenuWidget::HandleArmorPurchaseChanged(AWDPlayerState* InPlayerState)
{
	Refresh();
}

UWDBuyButtonWidget* UWDBuyMenuWidget::MakeButton(UPanelWidget& Parent, const FText& Label, const FText& Detail, float Width)
{
	UWDBuyButtonWidget* Widget = CreateWidget<UWDBuyButtonWidget>(this, ButtonClass ? ButtonClass.Get() : UWDBuyButtonWidget::StaticClass());
	if (!Widget)
	{
		return nullptr;
	}
	Widget->SetLabel(Label, Detail);

	USizeBox* Box = WidgetTree->ConstructWidget<USizeBox>();
	Box->SetWidthOverride(Width);
	Box->SetContent(Widget);
	if (UHorizontalBoxSlot* BoxSlot = Cast<UHorizontalBoxSlot>(Parent.AddChild(Box)))
	{
		BoxSlot->SetPadding(FMargin(0.f, 0.f, WDBuyMenuStyle::RowSpacing, 0.f));
	}
	return Widget;
}

void UWDBuyMenuWidget::RebuildButtons()
{
	using namespace WDBuyMenuStyle;

	const AWDGameState* WDGameState = GameState.Get();
	const UWDWeaponCatalog* Catalog = WDGameState ? WDGameState->GetWeaponCatalog() : nullptr;
	if (Catalog == ListedCatalog.Get() && (Catalog || !WeaponButtons.IsEmpty()))
	{
		return;
	}
	ListedCatalog = Catalog;
	WeaponButtons.Reset();
	ArmorButtons.Reset();
	if (!SlotList)
	{
		return;
	}

	SlotList->ClearChildren();
	for (int32 SlotIndex = 0; Catalog && SlotIndex < static_cast<int32>(EWDWeaponSlot::MAX); ++SlotIndex)
	{
		const EWDWeaponSlot WeaponSlot = static_cast<EWDWeaponSlot>(SlotIndex);
		UHorizontalBox* SlotRow = nullptr;
		int32 ButtonsInRow = 0;
		for (const FWDWeaponShopItem& Item : Catalog->Items)
		{
			const AWDWeapon* Weapon = Item.WeaponClass ? GetDefault<AWDWeapon>(Item.WeaponClass) : nullptr;
			if (!Weapon || Weapon->Slot != WeaponSlot)
			{
				continue;
			}
			// A row only for slots with something for sale, carried on to more rows when it fills; the slot named on the first
			if (!SlotRow || ButtonsInRow == ButtonsPerRow)
			{
				UTextBlock* SlotName = MakeText(*WidgetTree, 13, DimText);
				if (!SlotRow)
				{
					SlotName->SetText(GetSlotName(WeaponSlot));
				}
				SlotRow = WidgetTree->ConstructWidget<UHorizontalBox>();
				ButtonsInRow = 0;
				AddColumn(*WidgetTree, SlotRow, SlotName, SlotLabelWidth);
				if (UVerticalBoxSlot* RowSlot = Cast<UVerticalBoxSlot>(SlotList->AddChild(SlotRow)))
				{
					RowSlot->SetPadding(FMargin(0.f, 0.f, 0.f, RowSpacing));
				}
			}
			++ButtonsInRow;
			if (UWDBuyButtonWidget* WeaponButton = MakeButton(*SlotRow, Weapon->DisplayName, FormatPrice(Item.Price), WeaponButtonWidth))
			{
				const TSubclassOf<AWDWeapon> WeaponClass = Item.WeaponClass;
				WeaponButton->OnClicked.BindUObject(this, &ThisClass::Click, WeaponClass);
				WeaponButtons.Add({ WeaponButton, WeaponClass, Item.Price });
			}
		}
	}

	if (!Catalog || Catalog->Armors.IsEmpty())
	{
		return;
	}
	UHorizontalBox* ArmorRow = WidgetTree->ConstructWidget<UHorizontalBox>();
	UTextBlock* ArmorName = MakeText(*WidgetTree, 13, DimText);
	ArmorName->SetText(LOCTEXT("Armor", "ARMOR"));
	AddColumn(*WidgetTree, ArmorRow, ArmorName, SlotLabelWidth);
	if (UVerticalBoxSlot* RowSlot = Cast<UVerticalBoxSlot>(SlotList->AddChild(ArmorRow)))
	{
		RowSlot->SetPadding(FMargin(0.f, 0.f, 0.f, RowSpacing));
	}
	for (int32 Index = 0; Index < Catalog->Armors.Num(); ++Index)
	{
		const FWDArmorShopItem& Item = Catalog->Armors[Index];
		UWDBuyButtonWidget* ArmorButton = MakeButton(*ArmorRow, Item.DisplayName, FormatPrice(Item.Price), ArmorButtonWidth);
		if (ArmorButton)
		{
			ArmorButton->OnClicked.BindUObject(this, &ThisClass::ClickArmor, Index);
		}
		ArmorButtons.Add(ArmorButton);
	}
}

bool UWDBuyMenuWidget::IsBuyOpen() const
{
	const AWDGameState* WDGameState = GameState.Get();
	const AWDCharacter* Soldier = Cast<AWDCharacter>(GetOwningPlayerPawn());
	return WDGameState && WDGameState->IsBuyPhase() && Soldier && !Soldier->IsDead();
}

void UWDBuyMenuWidget::Refresh()
{
	using namespace WDBuyMenuStyle;

	// The soldier changes between rounds
	BindEquipment();

	const AWDPlayerState* WDPlayerState = PlayerState.Get();
	const int32 Balance = WDPlayerState ? WDPlayerState->GetMoney() : 0;
	if (MoneyText)
	{
		MoneyText->SetText(FText::Format(LOCTEXT("Balance", "${0}"), FText::AsNumber(Balance)));
	}

	const bool bOpen = IsBuyOpen();
	if (StatusText)
	{
		StatusText->SetText(!ListedCatalog.IsValid() ? LOCTEXT("NoCatalog", "Nothing for sale.")
			: bOpen ? LOCTEXT("Open", "What you buy is yours at once. Click what you bought this buy phase to sell it back.")
			: LOCTEXT("Closed", "Buying opens in the next buy phase."));
		StatusText->SetColorAndOpacity(FSlateColor(bOpen ? DimText : Warning));
	}

	const UWDEquipmentComponent* SoldierEquipment = Equipment.Get();
	for (const FWeaponButton& Entry : WeaponButtons)
	{
		UWDBuyButtonWidget* Widget = Entry.Widget.Get();
		if (!Widget)
		{
			continue;
		}
		const AWDWeapon* Weapon = GetDefault<AWDWeapon>(Entry.WeaponClass);
		const AWDWeapon* Carried = SoldierEquipment ? SoldierEquipment->GetWeapon(Weapon->Slot) : nullptr;
		const bool bOwned = Carried && Carried->GetClass() == Entry.WeaponClass;
		const int32 Refund = Carried ? Carried->GetRefundPrice() : 0;
		Widget->SetOwned(bOwned);
		if (bOwned)
		{
			Widget->SetLabel(Weapon->DisplayName, Refund > 0 ? FText::Format(LOCTEXT("Sell", "SELL +${0}"), FText::AsNumber(Refund)) : LOCTEXT("Owned", "OWNED"));
			Widget->SetDetailColor(Refund > 0 ? Warning : DimText);
			Widget->SetClickable(bOpen && Refund > 0);
		}
		else
		{
			// What was bought for the slot this buy phase is paid back when this replaces it
			const bool bAffordable = Balance + Refund >= Entry.Price;
			Widget->SetLabel(Weapon->DisplayName, FormatPrice(Entry.Price));
			Widget->SetDetailColor(bAffordable ? Money : Bad);
			Widget->SetClickable(bOpen && bAffordable);
		}
	}

	const UWDWeaponCatalog* Catalog = ListedCatalog.Get();
	const AWDCharacter* Soldier = Cast<AWDCharacter>(GetOwningPlayerPawn());
	const float CurrentArmor = Soldier && !Soldier->IsDead() && WDPlayerState ? WDPlayerState->GetArmor() : 0.f;
	const int32 Purchased = WDPlayerState ? WDPlayerState->GetPurchasedArmorIndex() : INDEX_NONE;
	const int32 ArmorRefund = Catalog && Catalog->Armors.IsValidIndex(Purchased) ? Catalog->Armors[Purchased].Price : 0;
	for (int32 Index = 0; Catalog && Index < ArmorButtons.Num() && Index < Catalog->Armors.Num(); ++Index)
	{
		UWDBuyButtonWidget* Widget = ArmorButtons[Index].Get();
		if (!Widget)
		{
			continue;
		}
		const FWDArmorShopItem& Item = Catalog->Armors[Index];
		const FText ArmorLabel = FText::Format(LOCTEXT("ArmorLabel", "{0} ({1})"), Item.DisplayName, FText::AsNumber(FMath::RoundToInt(Item.Armor)));
		if (Index == Purchased)
		{
			Widget->SetOwned(true);
			Widget->SetLabel(ArmorLabel, FText::Format(LOCTEXT("Sell", "SELL +${0}"), FText::AsNumber(ArmorRefund)));
			Widget->SetDetailColor(Warning);
			Widget->SetClickable(bOpen);
		}
		else if (Purchased == INDEX_NONE && CurrentArmor >= Item.Armor)
		{
			// Armor kept from the last round that is as good
			Widget->SetOwned(true);
			Widget->SetLabel(ArmorLabel, LOCTEXT("Owned", "OWNED"));
			Widget->SetDetailColor(DimText);
			Widget->SetClickable(false);
		}
		else
		{
			const bool bAffordable = Balance + ArmorRefund >= Item.Price;
			Widget->SetOwned(false);
			Widget->SetLabel(ArmorLabel, FormatPrice(Item.Price));
			Widget->SetDetailColor(bAffordable ? Money : Bad);
			Widget->SetClickable(bOpen && bAffordable);
		}
	}
}

void UWDBuyMenuWidget::Click(TSubclassOf<AWDWeapon> WeaponClass)
{
	AWDPlayerController* WDController = Controller.Get();
	if (!WDController || !WeaponClass)
	{
		return;
	}
	const AWDWeapon* Weapon = GetDefault<AWDWeapon>(WeaponClass);
	const UWDEquipmentComponent* SoldierEquipment = Equipment.Get();
	const AWDWeapon* Carried = SoldierEquipment ? SoldierEquipment->GetWeapon(Weapon->Slot) : nullptr;
	if (Carried && Carried->GetClass() == WeaponClass)
	{
		WDController->ServerSellWeapon(static_cast<uint8>(Weapon->Slot));
	}
	else
	{
		WDController->ServerBuyWeapon(WeaponClass);
	}
}

void UWDBuyMenuWidget::ClickArmor(int32 Index)
{
	AWDPlayerController* WDController = Controller.Get();
	const AWDPlayerState* WDPlayerState = PlayerState.Get();
	if (!WDController || !WDPlayerState)
	{
		return;
	}
	if (WDPlayerState->GetPurchasedArmorIndex() == Index)
	{
		WDController->ServerSellArmor();
	}
	else
	{
		WDController->ServerBuyArmor(static_cast<uint8>(Index));
	}
}

#undef LOCTEXT_NAMESPACE
