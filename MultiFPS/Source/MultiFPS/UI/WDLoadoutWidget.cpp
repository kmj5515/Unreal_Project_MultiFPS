// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/WDLoadoutWidget.h"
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
#include "UI/WDUIStyle.h"
#include "Weapon/WDWeaponCatalog.h"

#define LOCTEXT_NAMESPACE "WDLoadout"

namespace WDLoadoutStyle
{
	using namespace WDUIStyle;

	constexpr float PanelWidth = 760.f;
	constexpr float SlotLabelWidth = 110.f;
	constexpr float WeaponButtonWidth = 190.f;
	constexpr float PresetButtonWidth = 200.f;
	constexpr float PresetLabelWidth = 60.f;
	// Unpicked buttons are tinted down so the pick stands out
	const FLinearColor Unpicked(0.35f, 0.35f, 0.35f, 1.f);

	FText GetSlotName(EWDWeaponSlot Slot)
	{
		switch (Slot)
		{
		case EWDWeaponSlot::Primary: return LOCTEXT("Primary", "PRIMARY");
		case EWDWeaponSlot::Secondary: return LOCTEXT("Secondary", "SECONDARY");
		case EWDWeaponSlot::Melee: return LOCTEXT("Melee", "MELEE");
		case EWDWeaponSlot::Throwable: return LOCTEXT("Throwable", "THROWABLE");
		case EWDWeaponSlot::Launcher: return LOCTEXT("Launcher", "LAUNCHER");
		default: return FText::GetEmpty();
		}
	}

	FText FormatPrice(int32 Price)
	{
		return Price > 0 ? FText::Format(LOCTEXT("Price", "${0}"), FText::AsNumber(Price)) : LOCTEXT("Free", "FREE");
	}
}

// ---- Button

void UWDLoadoutButtonWidget::NativeOnInitialized()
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

void UWDLoadoutButtonWidget::BuildDefaultLayout()
{
	using namespace WDLoadoutStyle;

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

void UWDLoadoutButtonWidget::SetLabel(const FText& Label, const FText& Detail)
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

void UWDLoadoutButtonWidget::SetSelected(bool bSelected)
{
	if (Button)
	{
		Button->SetBackgroundColor(bSelected ? FLinearColor::White : WDLoadoutStyle::Unpicked);
	}
}

void UWDLoadoutButtonWidget::SetDetailColor(const FLinearColor& Color)
{
	if (DetailText)
	{
		DetailText->SetColorAndOpacity(FSlateColor(Color));
	}
}

void UWDLoadoutButtonWidget::HandleClicked()
{
	OnClicked.ExecuteIfBound();
}

// ---- Screen

UWDLoadoutWidget::UWDLoadoutWidget(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	ButtonClass = UWDLoadoutButtonWidget::StaticClass();
}

void UWDLoadoutWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();

	// A Blueprint subclass with its own layout already has a root
	if (WidgetTree && !WidgetTree->RootWidget)
	{
		BuildDefaultLayout();
	}
}

void UWDLoadoutWidget::BuildDefaultLayout()
{
	using namespace WDLoadoutStyle;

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
	Title->SetText(LOCTEXT("Title", "LOADOUT"));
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

	UTextBlock* Rules = MakeText(*WidgetTree, 12, DimText);
	Rules->SetText(LOCTEXT("Rules", "Paid at every spawn and lost on death. Without the money you spawn with the free weapons."));
	Rows->AddChildToVerticalBox(Rules);
	CloseHintText = MakeText(*WidgetTree, 11, DimText);
	Rows->AddChildToVerticalBox(CloseHintText);

	UVerticalBox* Slots = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("SlotList"));
	if (UVerticalBoxSlot* SlotsSlot = Rows->AddChildToVerticalBox(Slots))
	{
		SlotsSlot->SetPadding(FMargin(0.f, PanelPadding * 0.5f));
	}
	SlotList = Slots;

	TotalText = MakeText(*WidgetTree, 15, Money);
	Rows->AddChildToVerticalBox(TotalText);

	UVerticalBox* Presets = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("PresetList"));
	if (UVerticalBoxSlot* PresetsSlot = Rows->AddChildToVerticalBox(Presets))
	{
		PresetsSlot->SetPadding(FMargin(0.f, PanelPadding * 0.5f, 0.f, 0.f));
	}
	PresetList = Presets;

	MessageText = MakeText(*WidgetTree, 12, Text);
	Rows->AddChildToVerticalBox(MessageText);
}

const UInputAction* UWDLoadoutWidget::GetToggleAction(const UWDPlayerInputConfig& Config) const
{
	return Config.LoadoutAction;
}

void UWDLoadoutWidget::NativeOnActivated()
{
	// Set up before activating, which moves focus to NativeGetDesiredFocusTarget
	Bind();
	SaveGame = UWDLoadoutSaveGame::Load();
	ShowMessage(FText::GetEmpty(), WDLoadoutStyle::Text);
	RebuildButtons();
	ReadSelection();
	Refresh();

	Super::NativeOnActivated();
}

void UWDLoadoutWidget::NativeOnDeactivated()
{
	Unbind();
	Super::NativeOnDeactivated();
}

UWidget* UWDLoadoutWidget::NativeGetDesiredFocusTarget() const
{
	// The first weapon, for gamepad navigation; without one the screen focuses itself
	for (const FWeaponButton& Entry : WeaponButtons)
	{
		if (const UWDLoadoutButtonWidget* Widget = Entry.Widget.Get())
		{
			return Widget->GetButton();
		}
	}
	return Super::NativeGetDesiredFocusTarget();
}

void UWDLoadoutWidget::Bind()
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
	}
	if (AWDPlayerState* WDPlayerState = PlayerState.Get())
	{
		WDPlayerState->OnMoneyChanged.AddUObject(this, &ThisClass::HandleMoneyChanged);
		WDPlayerState->OnLoadoutSelectionChanged.AddUObject(this, &ThisClass::HandleSelectionChanged);
		WDPlayerState->OnInfoChanged.AddUObject(this, &ThisClass::HandleInfoChanged);
	}
}

void UWDLoadoutWidget::Unbind()
{
	if (!bBound)
	{
		return;
	}
	bBound = false;

	if (AWDGameState* WDGameState = GameState.Get())
	{
		WDGameState->OnWeaponCatalogChanged.RemoveAll(this);
	}
	if (AWDPlayerState* WDPlayerState = PlayerState.Get())
	{
		WDPlayerState->OnMoneyChanged.RemoveAll(this);
		WDPlayerState->OnLoadoutSelectionChanged.RemoveAll(this);
		WDPlayerState->OnInfoChanged.RemoveAll(this);
	}
}

void UWDLoadoutWidget::HandleCatalogChanged(AWDGameState* InGameState)
{
	RebuildButtons();
	ReadSelection();
	Refresh();
}

void UWDLoadoutWidget::HandleMoneyChanged(AWDPlayerState* InPlayerState)
{
	Refresh();
}

void UWDLoadoutWidget::HandleSelectionChanged(AWDPlayerState* InPlayerState)
{
	ReadSelection();
	Refresh();
}

void UWDLoadoutWidget::HandleInfoChanged(AWDPlayerState* InPlayerState)
{
	Refresh();
}

UWDLoadoutButtonWidget* UWDLoadoutWidget::MakeButton(UPanelWidget& Parent, const FText& Label, const FText& Detail, float Width)
{
	UWDLoadoutButtonWidget* Widget = CreateWidget<UWDLoadoutButtonWidget>(this, ButtonClass ? ButtonClass.Get() : UWDLoadoutButtonWidget::StaticClass());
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
		BoxSlot->SetPadding(FMargin(0.f, 0.f, WDLoadoutStyle::RowSpacing, 0.f));
	}
	return Widget;
}

void UWDLoadoutWidget::RebuildButtons()
{
	using namespace WDLoadoutStyle;

	const AWDGameState* WDGameState = GameState.Get();
	const UWDWeaponCatalog* Catalog = WDGameState ? WDGameState->GetWeaponCatalog() : nullptr;
	if (Catalog == ListedCatalog.Get() && (Catalog || !WeaponButtons.IsEmpty()))
	{
		return;
	}
	ListedCatalog = Catalog;
	WeaponButtons.Reset();
	PresetLoadButtons.Reset();

	if (SlotList)
	{
		SlotList->ClearChildren();
		for (int32 SlotIndex = 0; Catalog && SlotIndex < static_cast<int32>(EWDWeaponSlot::MAX); ++SlotIndex)
		{
			const EWDWeaponSlot WeaponSlot = static_cast<EWDWeaponSlot>(SlotIndex);
			UHorizontalBox* SlotRow = WidgetTree->ConstructWidget<UHorizontalBox>();
			UTextBlock* SlotName = MakeText(*WidgetTree, 13, DimText);
			SlotName->SetText(GetSlotName(WeaponSlot));
			AddColumn(*WidgetTree, SlotRow, SlotName, SlotLabelWidth);

			for (const FWDWeaponShopItem& Item : Catalog->Items)
			{
				const AWDWeapon* Weapon = Item.WeaponClass ? GetDefault<AWDWeapon>(Item.WeaponClass) : nullptr;
				if (!Weapon || Weapon->Slot != WeaponSlot)
				{
					continue;
				}
				UWDLoadoutButtonWidget* WeaponButton = MakeButton(*SlotRow, Weapon->DisplayName, FormatPrice(Item.Price), WeaponButtonWidth);
				if (WeaponButton)
				{
					const TSubclassOf<AWDWeapon> WeaponClass = Item.WeaponClass;
					WeaponButton->OnClicked.BindUObject(this, &ThisClass::Pick, WeaponClass);
					WeaponButtons.Add({ WeaponButton, WeaponClass, Item.Price, Item.UnlockLevel });
				}
			}

			if (UVerticalBoxSlot* RowSlot = Cast<UVerticalBoxSlot>(SlotList->AddChild(SlotRow)))
			{
				RowSlot->SetPadding(FMargin(0.f, 0.f, 0.f, RowSpacing));
			}
		}
	}

	if (PresetList)
	{
		PresetList->ClearChildren();
		const auto AddPresetRow = [this](const FText& Label, bool bLoad)
		{
			using namespace WDLoadoutStyle;
			UHorizontalBox* PresetRow = WidgetTree->ConstructWidget<UHorizontalBox>();
			UTextBlock* RowLabel = MakeText(*WidgetTree, 13, DimText);
			RowLabel->SetText(Label);
			AddColumn(*WidgetTree, PresetRow, RowLabel, PresetLabelWidth);
			for (int32 PresetIndex = 0; PresetIndex < UWDLoadoutSaveGame::NumPresets; ++PresetIndex)
			{
				// Load buttons are named after the preset in Refresh
				const FText Name = bLoad ? FText::AsNumber(PresetIndex + 1) : FText::Format(LOCTEXT("SaveTo", "Save to {0}"), FText::AsNumber(PresetIndex + 1));
				UWDLoadoutButtonWidget* PresetButton = MakeButton(*PresetRow, Name, FText::GetEmpty(), PresetButtonWidth);
				if (!PresetButton)
				{
					continue;
				}
				if (bLoad)
				{
					PresetButton->OnClicked.BindUObject(this, &ThisClass::LoadPreset, PresetIndex);
					PresetLoadButtons.Add(PresetButton);
				}
				else
				{
					PresetButton->OnClicked.BindUObject(this, &ThisClass::SavePreset, PresetIndex);
				}
			}
			if (UVerticalBoxSlot* RowSlot = Cast<UVerticalBoxSlot>(PresetList->AddChild(PresetRow)))
			{
				RowSlot->SetPadding(FMargin(0.f, 0.f, 0.f, RowSpacing));
			}
		};
		AddPresetRow(LOCTEXT("LoadRow", "LOAD"), true);
		AddPresetRow(LOCTEXT("SaveRow", "SAVE"), false);
	}
}

void UWDLoadoutWidget::ReadSelection()
{
	Picked.Init(nullptr, static_cast<int32>(EWDWeaponSlot::MAX));

	const AWDPlayerState* WDPlayerState = PlayerState.Get();
	if (WDPlayerState)
	{
		for (const TSubclassOf<AWDWeapon>& WeaponClass : WDPlayerState->GetLoadoutSelection())
		{
			if (WeaponClass)
			{
				Picked[static_cast<int32>(GetDefault<AWDWeapon>(WeaponClass)->Slot)] = WeaponClass;
			}
		}
	}

	// Slots left open hold what the default loadout gives: the catalog's free weapon
	const UWDWeaponCatalog* Catalog = ListedCatalog.Get();
	for (int32 SlotIndex = 0; Catalog && SlotIndex < Picked.Num(); ++SlotIndex)
	{
		if (Picked[SlotIndex])
		{
			continue;
		}
		const FWDWeaponShopItem* Free = Catalog->Items.FindByPredicate([SlotIndex](const FWDWeaponShopItem& Item)
		{
			return Item.WeaponClass && Item.Price == 0 && static_cast<int32>(GetDefault<AWDWeapon>(Item.WeaponClass)->Slot) == SlotIndex;
		});
		Picked[SlotIndex] = Free ? Free->WeaponClass : nullptr;
	}
}

void UWDLoadoutWidget::Refresh()
{
	using namespace WDLoadoutStyle;

	const AWDPlayerState* WDPlayerState = PlayerState.Get();
	const int32 Balance = WDPlayerState ? WDPlayerState->GetMoney() : 0;
	if (MoneyText)
	{
		MoneyText->SetText(FText::Format(LOCTEXT("Balance", "${0}"), FText::AsNumber(Balance)));
	}

	const int32 Level = GetPlayerLevel();
	for (const FWeaponButton& Entry : WeaponButtons)
	{
		if (UWDLoadoutButtonWidget* Widget = Entry.Widget.Get())
		{
			const bool bLocked = Entry.UnlockLevel > Level;
			Widget->SetSelected(Picked.Contains(Entry.WeaponClass));
			Widget->SetLabel(GetDefault<AWDWeapon>(Entry.WeaponClass)->DisplayName,
				bLocked ? FText::Format(LOCTEXT("LockedLevel", "LV {0}"), FText::AsNumber(Entry.UnlockLevel)) : FormatPrice(Entry.Price));
			Widget->SetDetailColor(bLocked ? Bad : Money);
		}
	}

	const UWDWeaponCatalog* Catalog = ListedCatalog.Get();
	const int32 Price = Catalog ? Catalog->GetLoadoutPrice(GetPickedWeapons()) : INDEX_NONE;
	if (TotalText)
	{
		if (!Catalog)
		{
			TotalText->SetText(LOCTEXT("NoCatalog", "No weapons for sale; you spawn with the default loadout."));
			TotalText->SetColorAndOpacity(FSlateColor(DimText));
		}
		else if (Price > Balance)
		{
			TotalText->SetText(FText::Format(LOCTEXT("TotalShort", "Next spawn: {0}  (short of money: you would spawn with the free weapons)"), FormatPrice(Price)));
			TotalText->SetColorAndOpacity(FSlateColor(Bad));
		}
		else
		{
			TotalText->SetText(FText::Format(LOCTEXT("Total", "Next spawn: {0}"), FormatPrice(FMath::Max(Price, 0))));
			TotalText->SetColorAndOpacity(FSlateColor(Money));
		}
	}

	for (int32 PresetIndex = 0; PresetIndex < PresetLoadButtons.Num(); ++PresetIndex)
	{
		if (UWDLoadoutButtonWidget* Widget = PresetLoadButtons[PresetIndex].Get())
		{
			Widget->SetLabel(DescribePreset(PresetIndex), FText::GetEmpty());
		}
	}
}

void UWDLoadoutWidget::Pick(TSubclassOf<AWDWeapon> WeaponClass)
{
	if (!WeaponClass || Picked.Num() != static_cast<int32>(EWDWeaponSlot::MAX))
	{
		return;
	}
	const UWDWeaponCatalog* Catalog = ListedCatalog.Get();
	const FWDWeaponShopItem* Item = Catalog ? Catalog->FindItem(WeaponClass) : nullptr;
	if (Item && Item->UnlockLevel > GetPlayerLevel())
	{
		ShowMessage(FText::Format(LOCTEXT("Locked", "{0} unlocks at level {1}."), GetDefault<AWDWeapon>(WeaponClass)->DisplayName, FText::AsNumber(Item->UnlockLevel)),
			WDLoadoutStyle::Bad);
		return;
	}
	Picked[static_cast<int32>(GetDefault<AWDWeapon>(WeaponClass)->Slot)] = WeaponClass;
	Commit();
	Refresh();
}

void UWDLoadoutWidget::Commit()
{
	const TArray<TSubclassOf<AWDWeapon>> Weapons = GetPickedWeapons();
	if (AWDPlayerController* WDController = Controller.Get())
	{
		WDController->ServerSetLoadout(Weapons);
	}
	if (SaveGame)
	{
		SaveGame->LastLoadout = UWDLoadoutSaveGame::ToSaved(Weapons);
		SaveGame->Save();
	}
}

void UWDLoadoutWidget::SavePreset(int32 PresetIndex)
{
	if (!SaveGame || !SaveGame->Presets.IsValidIndex(PresetIndex))
	{
		return;
	}
	SaveGame->Presets[PresetIndex] = UWDLoadoutSaveGame::ToSaved(GetPickedWeapons());
	SaveGame->Save();
	ShowMessage(FText::Format(LOCTEXT("Saved", "Saved to preset {0}."), FText::AsNumber(PresetIndex + 1)), WDLoadoutStyle::Good);
	Refresh();
}

void UWDLoadoutWidget::LoadPreset(int32 PresetIndex)
{
	if (!SaveGame || !SaveGame->Presets.IsValidIndex(PresetIndex))
	{
		return;
	}
	const TArray<TSubclassOf<AWDWeapon>> Weapons = UWDLoadoutSaveGame::FromSaved(SaveGame->Presets[PresetIndex]);
	const UWDWeaponCatalog* Catalog = ListedCatalog.Get();
	if (Weapons.IsEmpty() || !Catalog || Catalog->GetLoadoutPrice(Weapons) == INDEX_NONE)
	{
		ShowMessage(FText::Format(LOCTEXT("EmptyPreset", "Preset {0} is empty or no longer for sale."), FText::AsNumber(PresetIndex + 1)), WDLoadoutStyle::Bad);
		return;
	}
	if (!Catalog->AreUnlocked(Weapons, GetPlayerLevel()))
	{
		ShowMessage(FText::Format(LOCTEXT("LockedPreset", "Preset {0} has weapons you have not unlocked yet."), FText::AsNumber(PresetIndex + 1)), WDLoadoutStyle::Bad);
		return;
	}

	Picked.Init(nullptr, static_cast<int32>(EWDWeaponSlot::MAX));
	for (const TSubclassOf<AWDWeapon>& WeaponClass : Weapons)
	{
		Picked[static_cast<int32>(GetDefault<AWDWeapon>(WeaponClass)->Slot)] = WeaponClass;
	}
	Commit();
	ShowMessage(FText::Format(LOCTEXT("Loaded", "Loaded preset {0}."), FText::AsNumber(PresetIndex + 1)), WDLoadoutStyle::Good);
	Refresh();
}

TArray<TSubclassOf<AWDWeapon>> UWDLoadoutWidget::GetPickedWeapons() const
{
	TArray<TSubclassOf<AWDWeapon>> Weapons;
	for (const TSubclassOf<AWDWeapon>& WeaponClass : Picked)
	{
		if (WeaponClass)
		{
			Weapons.Add(WeaponClass);
		}
	}
	return Weapons;
}

int32 UWDLoadoutWidget::GetPlayerLevel() const
{
	const AWDPlayerState* WDPlayerState = PlayerState.Get();
	return WDPlayerState ? WDPlayerState->GetPlayerLevel() : 1;
}

FText UWDLoadoutWidget::DescribePreset(int32 PresetIndex) const
{
	const FText Number = FText::AsNumber(PresetIndex + 1);
	if (!SaveGame || !SaveGame->Presets.IsValidIndex(PresetIndex))
	{
		return Number;
	}

	// The primary names the preset; the other slots mostly hold the same few weapons
	for (const TSubclassOf<AWDWeapon>& WeaponClass : UWDLoadoutSaveGame::FromSaved(SaveGame->Presets[PresetIndex]))
	{
		const AWDWeapon* Weapon = GetDefault<AWDWeapon>(WeaponClass);
		if (Weapon->Slot == EWDWeaponSlot::Primary)
		{
			return FText::Format(LOCTEXT("PresetLabel", "{0}: {1}"), Number, Weapon->DisplayName);
		}
	}
	return FText::Format(LOCTEXT("PresetEmpty", "{0}: empty"), Number);
}

void UWDLoadoutWidget::ShowMessage(const FText& Message, const FLinearColor& Color)
{
	if (MessageText)
	{
		MessageText->SetText(Message);
		MessageText->SetColorAndOpacity(FSlateColor(Color));
	}
}

#undef LOCTEXT_NAMESPACE
