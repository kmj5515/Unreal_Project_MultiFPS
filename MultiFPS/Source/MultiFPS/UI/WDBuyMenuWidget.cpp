// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/WDBuyMenuWidget.h"
#include "AbilitySystem/WDAttributeSet.h"
#include "AbilitySystemComponent.h"
#include "Blueprint/WidgetTree.h"
#include "Character/WDAgentDefinition.h"
#include "Character/WDCharacter.h"
#include "Components/Button.h"
#include "Components/ButtonSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Image.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "Game/WDGameState.h"
#include "Input/WDInputConfig.h"
#include "Player/WDPlayerController.h"
#include "Player/WDPlayerState.h"
#include "UI/WDHUDCommon.h"
#include "UI/WDUIStyle.h"
#include "Weapon/WDEquipmentComponent.h"
#include "Weapon/WDWeaponCatalog.h"

#define LOCTEXT_NAMESPACE "WDBuyMenu"

namespace WDBuyMenuStyle
{
	using namespace WDUIStyle;

	constexpr float PanelWidth = 920.f;
	constexpr float SlotLabelWidth = 110.f;
	// 이름 + 가장 긴 세부 정보("되팔기 +$1,500", "차액 $1,400")가 한 줄에 들어가는 너비. 더 긴 이름은 말줄임
	constexpr float WeaponButtonWidth = 250.f;
	// 슬롯 이름 옆 PanelWidth에 들어가는 만큼
	constexpr int32 ButtonsPerRow = 3;
	constexpr float ArmorButtonWidth = 300.f;
	// 들지 않은 무기는 어둡게 해서 든 것이 눈에 띄게 한다
	const FLinearColor NotOwned(0.35f, 0.35f, 0.35f, 1.f);
	const FLinearColor NotOwnedIcon(1.f, 1.f, 1.f, 0.7f);
	// 버튼 그림 크기(px). 총 실루엣은 가로 2.5:1(AWDWeapon::Icon). 에디터에선 텍스처가 비동기로 준비되는 동안
	// 크기를 임시값으로 돌려주므로 텍스처 크기에서 읽지 않고 여기서 정한다
	const FVector2D GunIconSize(110.f, 44.f);
	const FVector2D SquareIconSize(44.f, 44.f);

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

	/** 이번에 산 것을 되팔고 바꿀 때 실제로 드는 돈. 음수면 돌려받는다. */
	FText FormatSwapCost(int32 Cost)
	{
		return Cost >= 0 ? FText::Format(LOCTEXT("SwapCost", "NET ${0}"), FText::AsNumber(Cost))
			: FText::Format(LOCTEXT("SwapGain", "NET +${0}"), FText::AsNumber(-Cost));
	}

	FText DescribeSwap(const FText& Replaced, int32 Refund, int32 Cost)
	{
		return Cost >= 0 ? FText::Format(LOCTEXT("SwapTip", "Sells back {0} bought this phase (+${1}), so this costs ${2}."), Replaced, FText::AsNumber(Refund), FText::AsNumber(Cost))
			: FText::Format(LOCTEXT("SwapGainTip", "Sells back {0} bought this phase (+${1}), so you get ${2} back."), Replaced, FText::AsNumber(Refund), FText::AsNumber(-Cost));
	}
}

// ---- 버튼

void UWDBuyButtonWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();

	// 블루프린트 서브클래스가 자체 레이아웃을 쓰면 이미 루트가 있다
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

	// 위에 그림(있을 때만), 아래 줄 왼쪽에 이름 · 오른쪽에 세부 정보. 기본 라벨 대신
	UVerticalBox* Card = WidgetTree->ConstructWidget<UVerticalBox>();
	IconImage = WidgetTree->ConstructWidget<UImage>();
	IconImage->SetVisibility(ESlateVisibility::Collapsed);
	if (UVerticalBoxSlot* IconSlot = Card->AddChildToVerticalBox(IconImage))
	{
		IconSlot->SetHorizontalAlignment(HAlign_Center);
		IconSlot->SetPadding(FMargin(0.f, 6.f, 0.f, 6.f));
	}
	UHorizontalBox* Content = WidgetTree->ConstructWidget<UHorizontalBox>();
	Card->AddChildToVerticalBox(Content);
	LabelText = MakeText(*WidgetTree, 13, Text);
	// 이름은 남은 너비만: 길면 말줄임(세부 정보와 겹치지 않게). 전체는 툴팁
	ClipWithEllipsis(*LabelText);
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
	// 버튼 기본(가운데 정렬)은 내용을 원하는 크기대로 둬 넘친 이름이 세부 정보를 덮는다: 너비를 채워 이름 칸이 남은 너비로 줄게 한다
	if (UButtonSlot* CardSlot = Cast<UButtonSlot>(Button->SetContent(Card)))
	{
		CardSlot->SetHorizontalAlignment(HAlign_Fill);
	}
}

void UWDBuyButtonWidget::SetIcon(const TSoftObjectPtr<UTexture2D>& Texture, const FVector2D& Size)
{
	if (!IconImage)
	{
		return;
	}
	UTexture2D* Loaded = Texture.LoadSynchronous();
	if (!Loaded)
	{
		IconImage->SetVisibility(ESlateVisibility::Collapsed);
		return;
	}
	// 원하는 크기는 브러시 ImageSize로 정한다(기본 32x32)
	FSlateBrush Brush;
	Brush.SetResourceObject(Loaded);
	Brush.ImageSize = Size;
	IconImage->SetBrush(Brush);
	IconImage->SetVisibility(ESlateVisibility::HitTestInvisible);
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

void UWDBuyButtonWidget::SetTip(const FText& Tip)
{
	// 버튼이 꺼져 있어도 보이게 버튼이 아닌 이 위젯에 단다
	SetToolTipText(Tip);
}

void UWDBuyButtonWidget::SetOwned(bool bOwned)
{
	if (Button)
	{
		Button->SetBackgroundColor(bOwned ? FLinearColor::White : WDBuyMenuStyle::NotOwned);
	}
	if (IconImage)
	{
		IconImage->SetColorAndOpacity(bOwned ? FLinearColor::White : WDBuyMenuStyle::NotOwnedIcon);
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

FReply UWDBuyButtonWidget::NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
	if (InMouseEvent.GetEffectingButton() == EKeys::RightMouseButton && OnRightClicked.IsBound())
	{
		OnRightClicked.Execute();
		return FReply::Handled();
	}
	return Super::NativeOnMouseButtonDown(InGeometry, InMouseEvent);
}

// ---- 화면

UWDBuyMenuWidget::UWDBuyMenuWidget(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	ButtonClass = UWDBuyButtonWidget::StaticClass();
}

void UWDBuyMenuWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();

	// 블루프린트 서브클래스가 자체 레이아웃을 쓰면 이미 루트가 있다
	if (WidgetTree && !WidgetTree->RootWidget)
	{
		BuildDefaultLayout();
	}
}

void UWDBuyMenuWidget::BuildDefaultLayout()
{
	using namespace WDBuyMenuStyle;

	UVerticalBox* Rows = MakeMenuPanel(*WidgetTree, PanelWidth);

	// 제목과 잔액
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
	// 활성화 전에 구성한다. 활성화가 NativeGetDesiredFocusTarget으로 포커스를 옮긴다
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
	// 첫 무기에 포커스(게임패드 이동용). 없으면 화면이 직접 포커스를 받는다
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
		WDGameState->OnAgentsChanged.AddUObject(this, &ThisClass::HandleAgentsChanged);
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
		WDGameState->OnAgentsChanged.RemoveAll(this);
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
	UnbindAbilityWeapons();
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
	BindAbilityWeapons();
}

void UWDBuyMenuWidget::BindAbilityWeapons()
{
	UnbindAbilityWeapons();
	const UWDEquipmentComponent* SoldierEquipment = Equipment.Get();
	if (!SoldierEquipment)
	{
		return;
	}
	// 충전 수는 되팔 값과 따로 복제돼 늦게 올 수 있어 직접 따라간다
	for (AWDWeapon* Weapon : SoldierEquipment->GetWeapons())
	{
		if (Weapon && WDWeaponSlots::IsAbility(Weapon->Slot))
		{
			Weapon->OnAmmoChanged.AddUObject(this, &ThisClass::HandleAbilityAmmoChanged);
			AbilityWeapons.Add(Weapon);
		}
	}
}

void UWDBuyMenuWidget::UnbindAbilityWeapons()
{
	for (const TWeakObjectPtr<AWDWeapon>& Weapon : AbilityWeapons)
	{
		if (AWDWeapon* Bound = Weapon.Get())
		{
			Bound->OnAmmoChanged.RemoveAll(this);
		}
	}
	AbilityWeapons.Reset();
}

void UWDBuyMenuWidget::HandleCatalogChanged(AWDGameState* InGameState)
{
	RebuildButtons();
	Refresh();
}

void UWDBuyMenuWidget::HandlePhaseChanged(AWDGameState* InGameState)
{
	// 라운드가 진행 중이다: 비켜난다. 연습장은 전투 중에도 산다
	if (InGameState && InGameState->IsMatchInProgress() && InGameState->GetRound().Phase == EWDRoundPhase::Combat && !InGameState->CanTrade())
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
	BindAbilityWeapons();
	Refresh();
}

void UWDBuyMenuWidget::HandleAbilityAmmoChanged(AWDWeapon* Weapon)
{
	Refresh();
}

void UWDBuyMenuWidget::HandleAgentsChanged(AWDGameState* InGameState)
{
	RebuildButtons();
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

UWDBuyButtonWidget* UWDBuyMenuWidget::MakeButton(UPanelWidget& Parent, const FText& Label, const FText& Detail, float Width, const TSoftObjectPtr<UTexture2D>& Icon, const FVector2D& IconSize)
{
	UWDBuyButtonWidget* Widget = CreateWidget<UWDBuyButtonWidget>(this, ButtonClass ? ButtonClass.Get() : UWDBuyButtonWidget::StaticClass());
	if (!Widget)
	{
		return nullptr;
	}
	Widget->SetLabel(Label, Detail);
	Widget->SetIcon(Icon, IconSize);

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
	const AWDPlayerState* WDPlayerState = PlayerState.Get();
	const UWDAgentDefinition* Agent = WDPlayerState ? WDPlayerState->GetAgent() : nullptr;
	if (Catalog == ListedCatalog.Get() && Agent == ListedAgent.Get() && (Catalog || !WeaponButtons.IsEmpty()))
	{
		return;
	}
	ListedCatalog = Catalog;
	ListedAgent = Agent;
	WeaponButtons.Reset();
	ArmorButtons.Reset();
	AbilityButtons.Reset();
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
			// 아이템이 있는 슬롯에만 행을 만들고, 가득 차면 행을 이어 만든다. 슬롯 이름은 첫 행에 붙는다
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
			if (UWDBuyButtonWidget* WeaponButton = MakeButton(*SlotRow, Weapon->DisplayName, FormatPrice(Item.Price), WeaponButtonWidth, Weapon->Icon, GunIconSize))
			{
				const TSubclassOf<AWDWeapon> WeaponClass = Item.WeaponClass;
				WeaponButton->OnClicked.BindUObject(this, &ThisClass::BuyWeapon, WeaponClass);
				WeaponButton->OnRightClicked.BindUObject(this, &ThisClass::SellWeapon, WeaponClass);
				WeaponButtons.Add({ WeaponButton, WeaponClass, Item.Price });
			}
		}
	}

	BuildAbilityRow();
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
		UWDBuyButtonWidget* ArmorButton = MakeButton(*ArmorRow, Item.DisplayName, FormatPrice(Item.Price), ArmorButtonWidth, Item.Icon, SquareIconSize);
		if (ArmorButton)
		{
			ArmorButton->OnClicked.BindUObject(this, &ThisClass::BuyArmor, Index);
			ArmorButton->OnRightClicked.BindUObject(this, &ThisClass::SellArmor, Index);
		}
		ArmorButtons.Add(ArmorButton);
	}
}

void UWDBuyMenuWidget::BuildAbilityRow()
{
	using namespace WDBuyMenuStyle;

	const UWDAgentDefinition* Agent = ListedAgent.Get();
	if (!Agent || !SlotList)
	{
		return;
	}
	UHorizontalBox* AbilityRow = nullptr;
	for (const FWDAgentAbility& Ability : Agent->Abilities)
	{
		const AWDWeapon* Weapon = Ability.WeaponClass ? GetDefault<AWDWeapon>(Ability.WeaponClass) : nullptr;
		if (!Weapon || Ability.Price <= 0 || Ability.UltimateCost > 0)
		{
			continue;
		}
		if (!AbilityRow)
		{
			AbilityRow = WidgetTree->ConstructWidget<UHorizontalBox>();
			UTextBlock* RowName = MakeText(*WidgetTree, 13, DimText);
			RowName->SetText(LOCTEXT("Abilities", "ABILITIES"));
			AddColumn(*WidgetTree, AbilityRow, RowName, SlotLabelWidth);
			if (UVerticalBoxSlot* RowSlot = Cast<UVerticalBoxSlot>(SlotList->AddChild(AbilityRow)))
			{
				RowSlot->SetPadding(FMargin(0.f, 0.f, 0.f, RowSpacing));
			}
		}
		if (UWDBuyButtonWidget* AbilityButton = MakeButton(*AbilityRow, Weapon->DisplayName, FormatPrice(Ability.Price), WeaponButtonWidth, Weapon->Icon, SquareIconSize))
		{
			AbilityButton->OnClicked.BindUObject(this, &ThisClass::BuyAbility, Weapon->Slot);
			AbilityButton->OnRightClicked.BindUObject(this, &ThisClass::SellAbility, Weapon->Slot);
			AbilityButtons.Add({ AbilityButton, Weapon->Slot });
		}
	}
}

bool UWDBuyMenuWidget::IsBuyOpen() const
{
	const AWDGameState* WDGameState = GameState.Get();
	const AWDCharacter* Soldier = Cast<AWDCharacter>(GetOwningPlayerPawn());
	return WDGameState && WDGameState->CanTrade() && Soldier && !Soldier->IsDead();
}

void UWDBuyMenuWidget::Refresh()
{
	using namespace WDBuyMenuStyle;

	// 병사는 라운드 사이에 바뀐다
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
			: bOpen ? LOCTEXT("OpenRightClick", "Left-click to buy. Right-click what you bought this buy phase to sell it back.")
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
			Widget->SetTip(FText::GetEmpty());
		}
		else
		{
			// 이번 구매 단계에 이 슬롯에서 산 것은 대체될 때 환불된다(AWDGameMode::BuyWeapon과 같은 셈): 그때는 차액을 보인다
			const bool bAffordable = Balance + Refund >= Entry.Price;
			const int32 Cost = Entry.Price - Refund;
			Widget->SetLabel(Weapon->DisplayName, Refund > 0 ? FormatSwapCost(Cost) : FormatPrice(Entry.Price));
			Widget->SetDetailColor(bAffordable ? Money : Bad);
			Widget->SetClickable(bOpen && bAffordable);
			Widget->SetTip(Refund > 0 ? DescribeSwap(Carried->DisplayName, Refund, Cost) : FText::GetEmpty());
		}
	}

	const UWDAgentDefinition* Agent = ListedAgent.Get();
	for (const FAbilityButton& Entry : AbilityButtons)
	{
		UWDBuyButtonWidget* Widget = Entry.Widget.Get();
		const FWDAgentAbility* Ability = Agent ? Agent->FindAbility(Entry.Slot) : nullptr;
		if (!Widget || !Ability || !Ability->WeaponClass)
		{
			continue;
		}
		const AWDWeapon* Carried = SoldierEquipment ? SoldierEquipment->GetWeapon(Entry.Slot) : nullptr;
		const AWDWeapon* Weapon = Carried ? Carried : GetDefault<AWDWeapon>(Ability->WeaponClass);
		const int32 Charges = Carried ? Carried->GetAmmo() : 0;
		const int32 Refund = Carried ? Carried->GetRefundPrice() : 0;
		// 이름 쪽만 말줄임되므로 충전 수는 세부 정보(가격 앞)에 둔다
		const FText Label = FText::Format(LOCTEXT("AbilityName", "[{0}] {1}"), WDHUD::GetSlotKeyName(Controller.Get(), Entry.Slot), Weapon->DisplayName);
		const FText ChargeText = FText::Format(LOCTEXT("AbilityCharges", "{0}/{1}"), FText::AsNumber(Charges), FText::AsNumber(Weapon->MagazineSize));
		// 우클릭은 충전 1회씩 되판다
		const int32 ChargeRefund = FMath::Min(Ability->Price, Refund);
		Widget->SetOwned(Charges > 0);
		Widget->SetTip(Weapon->DisplayName);
		if (Charges >= Weapon->MagazineSize)
		{
			const FText State = ChargeRefund > 0 ? FText::Format(LOCTEXT("Sell", "SELL +${0}"), FText::AsNumber(ChargeRefund)) : LOCTEXT("Full", "FULL");
			Widget->SetLabel(Label, FText::Format(LOCTEXT("AbilityDetail", "{0}  {1}"), ChargeText, State));
			Widget->SetDetailColor(ChargeRefund > 0 ? Warning : DimText);
			Widget->SetClickable(bOpen && ChargeRefund > 0);
		}
		else
		{
			const bool bAffordable = Balance >= Ability->Price;
			Widget->SetLabel(Label, FText::Format(LOCTEXT("AbilityDetail", "{0}  {1}"), ChargeText, FormatPrice(Ability->Price)));
			Widget->SetDetailColor(bAffordable ? Money : Bad);
			Widget->SetClickable(bOpen && (bAffordable || ChargeRefund > 0));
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
			// 지난 라운드에서 이어진 방어구가 그만큼 좋으면 유지한다
			Widget->SetOwned(true);
			Widget->SetLabel(ArmorLabel, LOCTEXT("Owned", "OWNED"));
			Widget->SetDetailColor(DimText);
			Widget->SetClickable(false);
		}
		else
		{
			const bool bAffordable = Balance + ArmorRefund >= Item.Price;
			const int32 Cost = Item.Price - ArmorRefund;
			Widget->SetOwned(false);
			Widget->SetLabel(ArmorLabel, ArmorRefund > 0 ? FormatSwapCost(Cost) : FormatPrice(Item.Price));
			Widget->SetDetailColor(bAffordable ? Money : Bad);
			Widget->SetClickable(bOpen && bAffordable);
			Widget->SetTip(ArmorRefund > 0 ? DescribeSwap(Catalog->Armors[Purchased].DisplayName, ArmorRefund, Cost) : FText::GetEmpty());
			continue;
		}
		Widget->SetTip(FText::GetEmpty());
	}
}

const AWDWeapon* UWDBuyMenuWidget::FindCarried(TSubclassOf<AWDWeapon> WeaponClass) const
{
	const UWDEquipmentComponent* SoldierEquipment = Equipment.Get();
	const AWDWeapon* Carried = SoldierEquipment && WeaponClass ? SoldierEquipment->GetWeapon(GetDefault<AWDWeapon>(WeaponClass)->Slot) : nullptr;
	return Carried && Carried->GetClass() == WeaponClass ? Carried : nullptr;
}

void UWDBuyMenuWidget::BuyWeapon(TSubclassOf<AWDWeapon> WeaponClass)
{
	AWDPlayerController* WDController = Controller.Get();
	if (WDController && WeaponClass && !FindCarried(WeaponClass))
	{
		WDController->ServerBuyWeapon(WeaponClass);
	}
}

void UWDBuyMenuWidget::SellWeapon(TSubclassOf<AWDWeapon> WeaponClass)
{
	AWDPlayerController* WDController = Controller.Get();
	const AWDWeapon* Carried = FindCarried(WeaponClass);
	if (WDController && Carried && Carried->GetRefundPrice() > 0)
	{
		WDController->ServerSellWeapon(static_cast<uint8>(Carried->Slot));
	}
}

void UWDBuyMenuWidget::BuyAbility(EWDWeaponSlot AbilitySlot)
{
	AWDPlayerController* WDController = Controller.Get();
	const UWDEquipmentComponent* SoldierEquipment = Equipment.Get();
	const AWDWeapon* Carried = SoldierEquipment ? SoldierEquipment->GetWeapon(AbilitySlot) : nullptr;
	if (WDController && Carried && Carried->GetAmmo() < Carried->MagazineSize)
	{
		WDController->ServerBuyAbilityCharge(static_cast<uint8>(AbilitySlot));
	}
}

void UWDBuyMenuWidget::SellAbility(EWDWeaponSlot AbilitySlot)
{
	AWDPlayerController* WDController = Controller.Get();
	const UWDEquipmentComponent* SoldierEquipment = Equipment.Get();
	const AWDWeapon* Carried = SoldierEquipment ? SoldierEquipment->GetWeapon(AbilitySlot) : nullptr;
	if (WDController && Carried && Carried->GetRefundPrice() > 0)
	{
		WDController->ServerSellWeapon(static_cast<uint8>(AbilitySlot));
	}
}

void UWDBuyMenuWidget::BuyArmor(int32 Index)
{
	AWDPlayerController* WDController = Controller.Get();
	const AWDPlayerState* WDPlayerState = PlayerState.Get();
	if (WDController && WDPlayerState && WDPlayerState->GetPurchasedArmorIndex() != Index)
	{
		WDController->ServerBuyArmor(static_cast<uint8>(Index));
	}
}

void UWDBuyMenuWidget::SellArmor(int32 Index)
{
	AWDPlayerController* WDController = Controller.Get();
	const AWDPlayerState* WDPlayerState = PlayerState.Get();
	if (WDController && WDPlayerState && WDPlayerState->GetPurchasedArmorIndex() == Index)
	{
		WDController->ServerSellArmor();
	}
}

#undef LOCTEXT_NAMESPACE
