// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/WDHUDElements.h"
#include "AbilitySystem/WDAttributeSet.h"
#include "AbilitySystemComponent.h"
#include "Blueprint/WidgetLayoutLibrary.h"
#include "Blueprint/WidgetTree.h"
#include "Camera/PlayerCameraManager.h"
#include "Character/WDAgentDefinition.h"
#include "Character/WDCharacter.h"
#include "Character/WDFirstPersonAnimComponent.h"
#include "Comms/WDChatComponent.h"
#include "Comms/WDPingComponent.h"
#include "Components/Border.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/CapsuleComponent.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/ProgressBar.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "EnhancedInputSubsystems.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Fonts/FontMeasure.h"
#include "Game/WDBomb.h"
#include "Game/WDBombSite.h"
#include "Framework/Application/SlateApplication.h"
#include "Game/WDGameState.h"
#include "GameFramework/GameMode.h"
#include "GameplayEffectTypes.h"
#include "Input/WDInputConfig.h"
#include "Input/WDInputHelpers.h"
#include "InputAction.h"
#include "Player/WDPlayerController.h"
#include "Player/WDPlayerState.h"
#include "Rendering/DrawElements.h"
#include "RenderTimer.h"
#include "DynamicRHI.h"
#include "Settings/WDGameUserSettings.h"
#include "Styling/CoreStyle.h"
#include "UI/WDUIStyle.h"
#include "Weapon/WDEquipmentComponent.h"
#include "Weapon/WDWeapon.h"

#define LOCTEXT_NAMESPACE "WDHUD"

namespace WDHUD
{
	constexpr float LowHealthFraction = 0.3f;
	constexpr float LowAmmoFraction = 0.25f;
	// Refreshes for fades and pruning; finer than the eye notices in a fade
	constexpr float FadeInterval = 0.1f;
	constexpr float ClockInterval = 1.f;

	FText FormatTime(float Seconds)
	{
		const int32 Total = FMath::CeilToInt(FMath::Max(Seconds, 0.f));
		return FText::AsCultureInvariant(FString::Printf(TEXT("%d:%02d"), Total / 60, Total % 60));
	}

	FText GetTeamName(int32 Team)
	{
		return AWDGameState::GetTeamName(Team);
	}

	/** The local team first, then the others in order. */
	TArray<int32> GetTeamDisplayOrder(const AWDGameState& GameState, int32 LocalTeam)
	{
		TArray<int32> Teams;
		if (LocalTeam >= 0 && LocalTeam < GameState.GetNumTeams())
		{
			Teams.Add(LocalTeam);
		}
		for (int32 Team = 0; Team < GameState.GetNumTeams(); ++Team)
		{
			if (Team != LocalTeam)
			{
				Teams.Add(Team);
			}
		}
		return Teams;
	}

	/** The local team's pings, or null without a controller to hold them. */
	const UWDPingComponent* GetPings(const APlayerController* Controller)
	{
		const AWDPlayerController* WDController = Cast<AWDPlayerController>(Controller);
		return WDController ? WDController->GetPingComponent() : nullptr;
	}

	/** A ping fades out over its last second. */
	float GetPingOpacity(const UWDPingComponent::FShownPing& Shown, double Now)
	{
		return FMath::Clamp(static_cast<float>(Shown.ExpireTime - Now), 0.f, 1.f);
	}

	/** A box sized to Content, Width wide when Width > 0 and Height high when Height > 0. */
	USizeBox* MakeSizeBox(UWidgetTree& Tree, UWidget* Content, float Width, float Height)
	{
		USizeBox* Box = Tree.ConstructWidget<USizeBox>();
		if (Width > 0.f)
		{
			Box->SetWidthOverride(Width);
		}
		if (Height > 0.f)
		{
			Box->SetHeightOverride(Height);
		}
		Box->SetContent(Content);
		return Box;
	}
}

// --- Vitals ---

void UWDVitalsWidget::BuildDefaultLayout(UCanvasPanel& Root)
{
	using namespace WDUIStyle;

	UVerticalBox* Column = WidgetTree->ConstructWidget<UVerticalBox>();
	AddToCanvas(Root, Column, FVector2D(0.f, 1.f), FVector2D(0.f, 1.f), FVector2D(HUDMargin, -HUDMargin));

	RewardBox = WidgetTree->ConstructWidget<UVerticalBox>();
	Column->AddChildToVerticalBox(RewardBox);

	UBorder* MoneyPanel = MakePanel(*WidgetTree, HUDPanel, 8.f);
	MoneyText = MakeText(20, Money);
	MoneyPanel->SetContent(MoneyText);
	if (UVerticalBoxSlot* MoneySlot = Column->AddChildToVerticalBox(MoneyPanel))
	{
		MoneySlot->SetHorizontalAlignment(HAlign_Left);
		MoneySlot->SetPadding(FMargin(0.f, 4.f, 0.f, 8.f));
	}

	UBorder* VitalsPanel = MakePanel(*WidgetTree, HUDPanel, 10.f);
	UHorizontalBox* VitalsRow = WidgetTree->ConstructWidget<UHorizontalBox>();
	VitalsPanel->SetContent(VitalsRow);

	UVerticalBox* Numbers = WidgetTree->ConstructWidget<UVerticalBox>();
	ArmorText = MakeText(16, Shield);
	ArmorText->SetJustification(ETextJustify::Right);
	Numbers->AddChildToVerticalBox(ArmorText);
	HealthText = MakeText(26, Health);
	HealthText->SetJustification(ETextJustify::Right);
	Numbers->AddChildToVerticalBox(HealthText);
	if (UHorizontalBoxSlot* NumberSlot = VitalsRow->AddChildToHorizontalBox(WDHUD::MakeSizeBox(*WidgetTree, Numbers, 70.f, 0.f)))
	{
		NumberSlot->SetVerticalAlignment(VAlign_Center);
	}

	UVerticalBox* Bars = WidgetTree->ConstructWidget<UVerticalBox>();
	ArmorBar = MakeBar(Shield);
	if (UVerticalBoxSlot* ArmorSlot = Bars->AddChildToVerticalBox(WDHUD::MakeSizeBox(*WidgetTree, ArmorBar, 320.f, 6.f)))
	{
		ArmorSlot->SetPadding(FMargin(0.f, 0.f, 0.f, 4.f));
	}
	HealthBar = MakeBar(Health);
	Bars->AddChildToVerticalBox(WDHUD::MakeSizeBox(*WidgetTree, HealthBar, 320.f, 14.f));
	if (UHorizontalBoxSlot* BarsSlot = VitalsRow->AddChildToHorizontalBox(Bars))
	{
		BarsSlot->SetPadding(FMargin(10.f, 0.f, 0.f, 0.f));
		BarsSlot->SetVerticalAlignment(VAlign_Center);
	}

	if (UVerticalBoxSlot* VitalsSlot = Column->AddChildToVerticalBox(VitalsPanel))
	{
		VitalsSlot->SetHorizontalAlignment(HAlign_Left);
	}
}

void UWDVitalsWidget::BindController(AWDPlayerController& Controller)
{
	Controller.OnRewardReceived.AddUObject(this, &ThisClass::HandleRewardReceived);
}

void UWDVitalsWidget::UnbindController(AWDPlayerController& Controller)
{
	Controller.OnRewardReceived.RemoveAll(this);
	StopTimer(RewardTimer);
}

void UWDVitalsWidget::OnPlayerStateChanged(AWDPlayerState* OldPlayerState, AWDPlayerState* NewPlayerState)
{
	const FGameplayAttribute Attributes[] =
	{
		UWDAttributeSet::GetHealthAttribute(), UWDAttributeSet::GetMaxHealthAttribute(),
		UWDAttributeSet::GetArmorAttribute(), UWDAttributeSet::GetMaxArmorAttribute(),
	};

	if (OldPlayerState)
	{
		OldPlayerState->OnMoneyChanged.RemoveAll(this);
	}
	if (UAbilitySystemComponent* AbilitySystem = BoundAbilitySystem.Get())
	{
		for (int32 Index = 0; Index < AttributeHandles.Num(); ++Index)
		{
			AbilitySystem->GetGameplayAttributeValueChangeDelegate(Attributes[Index]).Remove(AttributeHandles[Index]);
		}
	}
	AttributeHandles.Reset();
	BoundAbilitySystem.Reset();

	if (NewPlayerState)
	{
		NewPlayerState->OnMoneyChanged.AddUObject(this, &ThisClass::HandleMoneyChanged);
		if (UAbilitySystemComponent* AbilitySystem = NewPlayerState->GetAbilitySystemComponent())
		{
			BoundAbilitySystem = AbilitySystem;
			for (const FGameplayAttribute& Attribute : Attributes)
			{
				AttributeHandles.Add(AbilitySystem->GetGameplayAttributeValueChangeDelegate(Attribute).AddUObject(this, &ThisClass::HandleAttributeChanged));
			}
		}
	}

	SetVisibility(NewPlayerState ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed);
	RefreshVitals();
	RefreshMoney();
}

void UWDVitalsWidget::HandleAttributeChanged(const FOnAttributeChangeData& Data)
{
	RefreshVitals();
}

void UWDVitalsWidget::HandleMoneyChanged(AWDPlayerState* ChangedPlayerState)
{
	RefreshMoney();
}

void UWDVitalsWidget::RefreshVitals()
{
	const AWDPlayerState* WDPlayerState = GetWDPlayerState();
	const UWDAttributeSet* AttributeSet = WDPlayerState ? WDPlayerState->GetAttributeSet() : nullptr;
	if (!AttributeSet)
	{
		return;
	}

	const float CurrentHealth = AttributeSet->GetHealth();
	const float HealthFraction = AttributeSet->GetMaxHealth() > 0.f ? FMath::Clamp(CurrentHealth / AttributeSet->GetMaxHealth(), 0.f, 1.f) : 0.f;
	const FLinearColor HealthColor = HealthFraction <= WDHUD::LowHealthFraction ? WDUIStyle::LowHealth : WDUIStyle::Health;

	const int32 HealthValue = FMath::CeilToInt(CurrentHealth);
	if (HealthText && HealthValue != ShownHealth)
	{
		ShownHealth = HealthValue;
		HealthText->SetText(FText::AsNumber(HealthValue));
	}
	if (HealthText)
	{
		HealthText->SetColorAndOpacity(FSlateColor(HealthColor));
	}
	if (HealthBar)
	{
		HealthBar->SetPercent(HealthFraction);
		HealthBar->SetFillColorAndOpacity(HealthColor);
	}

	const float MaxArmor = AttributeSet->GetMaxArmor();
	const int32 ArmorValue = FMath::CeilToInt(AttributeSet->GetArmor());
	const ESlateVisibility ArmorVisibility = MaxArmor > 0.f ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Hidden;
	if (ArmorText)
	{
		ArmorText->SetVisibility(ArmorVisibility);
		if (ArmorValue != ShownArmor)
		{
			ShownArmor = ArmorValue;
			ArmorText->SetText(FText::AsNumber(ArmorValue));
		}
	}
	if (ArmorBar)
	{
		ArmorBar->SetVisibility(ArmorVisibility);
		ArmorBar->SetPercent(MaxArmor > 0.f ? FMath::Clamp(AttributeSet->GetArmor() / MaxArmor, 0.f, 1.f) : 0.f);
	}
}

void UWDVitalsWidget::RefreshMoney()
{
	const AWDPlayerState* WDPlayerState = GetWDPlayerState();
	const int32 Money = WDPlayerState ? WDPlayerState->GetMoney() : 0;
	if (MoneyText && Money != ShownMoney)
	{
		ShownMoney = Money;
		MoneyText->SetText(FText::Format(LOCTEXT("Money", "${0}"), FText::AsNumber(Money)));
	}
}

void UWDVitalsWidget::HandleRewardReceived(EWDRewardReason Reason, int32 Amount, int32 Experience)
{
	const double Now = GetWorldTime();
	FReward* Reward = Rewards.FindByPredicate([Reason, Now, this](const FReward& Existing)
	{
		return Existing.Reason == Reason && Now - Existing.Time <= RewardLifetime;
	});
	if (Reward)
	{
		Reward->Amount += Amount;
		Reward->Experience += Experience;
		Reward->Time = Now;
	}
	else
	{
		Reward = &Rewards.AddDefaulted_GetRef();
		Reward->Reason = Reason;
		Reward->Amount = Amount;
		Reward->Experience = Experience;
		Reward->Time = Now;
		Reward->Text = AddLine(WDUIStyle::Money);
	}
	if (UTextBlock* Line = Reward->Text.Get())
	{
		Line->SetText(DescribeReward(*Reward));
	}

	UpdateRewards();
	StartTimer(RewardTimer, this, &ThisClass::UpdateRewards, WDHUD::FadeInterval);
}

void UWDVitalsWidget::UpdateRewards()
{
	const double Now = GetWorldTime();
	for (int32 Index = Rewards.Num() - 1; Index >= 0; --Index)
	{
		const FReward& Reward = Rewards[Index];
		const float Age = static_cast<float>(Now - Reward.Time);
		UTextBlock* Line = Reward.Text.Get();
		if (Age > RewardLifetime)
		{
			if (Line)
			{
				Line->RemoveFromParent();
			}
			Rewards.RemoveAt(Index);
			continue;
		}
		// Fades out over the last third of its life
		if (Line)
		{
			Line->SetRenderOpacity(FMath::Clamp((RewardLifetime - Age) / FMath::Max(RewardLifetime / 3.f, KINDA_SMALL_NUMBER), 0.f, 1.f));
		}
	}

	if (Rewards.IsEmpty())
	{
		StopTimer(RewardTimer);
	}
}

UTextBlock* UWDVitalsWidget::AddLine(const FLinearColor& Color)
{
	if (!RewardBox)
	{
		return nullptr;
	}
	UTextBlock* Line = MakeText(16, Color);
	if (UVerticalBoxSlot* LineSlot = RewardBox->AddChildToVerticalBox(Line))
	{
		LineSlot->SetPadding(FMargin(8.f, 2.f));
	}
	return Line;
}

FText UWDVitalsWidget::DescribeReward(const FReward& Reward)
{
	FText Label;
	switch (Reward.Reason)
	{
	case EWDRewardReason::Kill: Label = LOCTEXT("RewardKill", "KILL"); break;
	case EWDRewardReason::RoundWon: Label = LOCTEXT("RewardRoundWon", "ROUND WON"); break;
	case EWDRewardReason::RoundLost: Label = LOCTEXT("RewardRoundLost", "ROUND LOST"); break;
	case EWDRewardReason::BombPlanted: Label = LOCTEXT("RewardBombPlanted", "BOMB PLANTED"); break;
	}
	// Past the money cap only the experience comes in
	if (Reward.Experience <= 0)
	{
		return FText::Format(LOCTEXT("Reward", "+{0}  {1}"), FText::AsNumber(Reward.Amount), Label);
	}
	if (Reward.Amount <= 0)
	{
		return FText::Format(LOCTEXT("RewardExperienceOnly", "{0}  +{1} XP"), Label, FText::AsNumber(Reward.Experience));
	}
	return FText::Format(LOCTEXT("RewardWithExperience", "+{0}  {1}  +{2} XP"), FText::AsNumber(Reward.Amount), Label, FText::AsNumber(Reward.Experience));
}

// --- Weapon info ---

void UWDWeaponInfoWidget::BuildDefaultLayout(UCanvasPanel& Root)
{
	using namespace WDUIStyle;

	UBorder* Frame = MakePanel(*WidgetTree, HUDPanel, 10.f);
	AddToCanvas(Root, Frame, FVector2D(1.f, 1.f), FVector2D(1.f, 1.f), FVector2D(-HUDMargin, -HUDMargin));
	WeaponPanel = Frame;

	UVerticalBox* Column = WidgetTree->ConstructWidget<UVerticalBox>();
	Frame->SetContent(Column);

	WeaponNameText = MakeText(14, DimText);
	if (UVerticalBoxSlot* NameSlot = Column->AddChildToVerticalBox(WeaponNameText))
	{
		NameSlot->SetHorizontalAlignment(HAlign_Right);
	}

	UHorizontalBox* AmmoRow = WidgetTree->ConstructWidget<UHorizontalBox>();
	AmmoText = MakeText(30, Text);
	AmmoRow->AddChildToHorizontalBox(AmmoText);
	ReserveText = MakeText(15, DimText);
	if (UHorizontalBoxSlot* ReserveSlot = AmmoRow->AddChildToHorizontalBox(ReserveText))
	{
		ReserveSlot->SetVerticalAlignment(VAlign_Bottom);
		ReserveSlot->SetPadding(FMargin(0.f, 0.f, 0.f, 5.f));
	}
	if (UVerticalBoxSlot* AmmoSlot = Column->AddChildToVerticalBox(AmmoRow))
	{
		AmmoSlot->SetHorizontalAlignment(HAlign_Right);
	}
}

void UWDWeaponInfoWidget::NativeDestruct()
{
	StopTimer(ReloadTimer);
	Super::NativeDestruct();
}

void UWDWeaponInfoWidget::OnCharacterChanged(AWDCharacter* OldCharacter, AWDCharacter* NewCharacter)
{
	if (OldCharacter)
	{
		OldCharacter->OnDied.RemoveAll(this);
		OldCharacter->GetEquipment()->OnWeaponChanged.RemoveAll(this);
	}
	if (NewCharacter)
	{
		NewCharacter->OnDied.AddUObject(this, &ThisClass::HandleCharacterStateChanged);
		NewCharacter->GetEquipment()->OnWeaponChanged.AddUObject(this, &ThisClass::HandleWeaponChanged);
	}
	BindWeapon(NewCharacter ? NewCharacter->GetEquipment()->GetCurrentWeapon() : nullptr);
}

void UWDWeaponInfoWidget::BindWeapon(AWDWeapon* NewWeapon)
{
	if (AWDWeapon* OldWeapon = BoundWeapon.Get())
	{
		OldWeapon->OnAmmoChanged.RemoveAll(this);
		OldWeapon->OnReloadStarted.RemoveAll(this);
	}
	StopTimer(ReloadTimer);
	bReloading = false;

	BoundWeapon = NewWeapon;
	if (NewWeapon)
	{
		NewWeapon->OnAmmoChanged.AddUObject(this, &ThisClass::HandleAmmoChanged);
		NewWeapon->OnReloadStarted.AddUObject(this, &ThisClass::HandleReloadStarted);

		// Picks up a reload already under way
		const double SinceReload = GetWorldTime() - NewWeapon->GetLastReloadEffectTime();
		if (NewWeapon->GetLastReloadEffectTime() >= 0.0 && SinceReload < NewWeapon->ReloadTime)
		{
			bReloading = true;
			GetWorld()->GetTimerManager().SetTimer(ReloadTimer, this, &ThisClass::HandleReloadFinished, NewWeapon->ReloadTime - static_cast<float>(SinceReload), false);
		}
	}
	Refresh();
}

void UWDWeaponInfoWidget::HandleWeaponChanged(AWDWeapon* NewWeapon, AWDWeapon* OldWeapon)
{
	BindWeapon(NewWeapon);
}

void UWDWeaponInfoWidget::HandleAmmoChanged(AWDWeapon* Weapon)
{
	Refresh();
}

void UWDWeaponInfoWidget::HandleReloadStarted(AWDWeapon* Weapon)
{
	bReloading = true;
	GetWorld()->GetTimerManager().SetTimer(ReloadTimer, this, &ThisClass::HandleReloadFinished, FMath::Max(Weapon->ReloadTime, KINDA_SMALL_NUMBER), false);
	Refresh();
}

void UWDWeaponInfoWidget::HandleReloadFinished()
{
	bReloading = false;
	Refresh();
}

void UWDWeaponInfoWidget::HandleCharacterStateChanged(AWDCharacter* ChangedCharacter)
{
	Refresh();
}

void UWDWeaponInfoWidget::Refresh()
{
	const AWDCharacter* Character = GetCharacter();
	const AWDWeapon* Weapon = BoundWeapon.Get();
	const bool bShow = Character && !Character->IsDead() && Weapon;
	SetVisible(WeaponPanel, bShow);
	if (!bShow)
	{
		return;
	}

	SetTextIfChanged(WeaponNameText, Weapon->DisplayName);
	SetVisible(AmmoText, Weapon->bUsesAmmo);
	// Abilities count charges, with no reserve
	SetVisible(ReserveText, Weapon->bUsesAmmo && WDWeaponSlots::IsArmament(Weapon->Slot));
	if (!Weapon->bUsesAmmo)
	{
		return;
	}

	SetTextIfChanged(AmmoText, FText::AsNumber(Weapon->GetAmmo()));
	if (AmmoText)
	{
		const bool bLow = Weapon->GetAmmo() <= FMath::CeilToInt(Weapon->MagazineSize * WDHUD::LowAmmoFraction);
		AmmoText->SetColorAndOpacity(FSlateColor(bLow ? WDUIStyle::LowAmmo : WDUIStyle::Text));
	}
	const FText Reserve = FText::Format(LOCTEXT("Reserve", " / {0}"), FText::AsNumber(Weapon->GetReserveAmmo()));
	SetTextIfChanged(ReserveText, bReloading ? FText::Format(LOCTEXT("Reloading", "{0}  RELOADING"), Reserve) : Reserve);
}

// --- Abilities ---

namespace WDHUD
{
	FText GetSlotKeyName(const AWDPlayerController* Controller, EWDWeaponSlot Slot)
	{
		static const TCHAR* const DefaultKeys[] = { TEXT("1"), TEXT("2"), TEXT("3"), TEXT("4"), TEXT("C"), TEXT("Q"), TEXT("E"), TEXT("X") };
		static_assert(UE_ARRAY_COUNT(DefaultKeys) == static_cast<int32>(EWDWeaponSlot::MAX), "A default key for every slot");

		const int32 Index = static_cast<int32>(Slot);
		const UWDPlayerInputConfig* Config = Controller ? Controller->GetInputConfig() : nullptr;
		const UInputAction* Action = Config && Config->SlotActions.IsValidIndex(Index) ? Config->SlotActions[Index].Get() : nullptr;
		return WDInput::GetMappedKeyName(Controller, Action, FText::AsCultureInvariant(DefaultKeys[Index]));
	}
}

void UWDAbilitiesWidget::BuildDefaultLayout(UCanvasPanel& Root)
{
	CardRow = WidgetTree->ConstructWidget<UHorizontalBox>();
	AddToCanvas(Root, CardRow, FVector2D(0.5f, 1.f), FVector2D(0.5f, 1.f), FVector2D(0.f, -WDUIStyle::HUDMargin));
}

void UWDAbilitiesWidget::NativeDestruct()
{
	UnbindCards();
	Super::NativeDestruct();
}

void UWDAbilitiesWidget::OnCharacterChanged(AWDCharacter* OldCharacter, AWDCharacter* NewCharacter)
{
	if (OldCharacter)
	{
		OldCharacter->OnDied.RemoveAll(this);
		OldCharacter->GetEquipment()->OnWeaponsChanged.RemoveAll(this);
		OldCharacter->GetEquipment()->OnWeaponChanged.RemoveAll(this);
	}
	if (NewCharacter)
	{
		NewCharacter->OnDied.AddUObject(this, &ThisClass::HandleCharacterStateChanged);
		NewCharacter->GetEquipment()->OnWeaponsChanged.AddUObject(this, &ThisClass::HandleWeaponsChanged);
		NewCharacter->GetEquipment()->OnWeaponChanged.AddUObject(this, &ThisClass::HandleWeaponChanged);
	}
	RebuildCards();
}

void UWDAbilitiesWidget::OnPlayerStateChanged(AWDPlayerState* OldPlayerState, AWDPlayerState* NewPlayerState)
{
	if (OldPlayerState)
	{
		OldPlayerState->OnUltimatePointsChanged.RemoveAll(this);
	}
	if (NewPlayerState)
	{
		NewPlayerState->OnUltimatePointsChanged.AddUObject(this, &ThisClass::HandleUltimatePointsChanged);
	}
	Refresh();
}

void UWDAbilitiesWidget::HandleUltimatePointsChanged(AWDPlayerState* PlayerState)
{
	Refresh();
}

void UWDAbilitiesWidget::HandleWeaponsChanged()
{
	RebuildCards();
}

void UWDAbilitiesWidget::HandleWeaponChanged(AWDWeapon* NewWeapon, AWDWeapon* OldWeapon)
{
	Refresh();
}

void UWDAbilitiesWidget::HandleAmmoChanged(AWDWeapon* Weapon)
{
	Refresh();
}

void UWDAbilitiesWidget::HandleCharacterStateChanged(AWDCharacter* ChangedCharacter)
{
	Refresh();
}

void UWDAbilitiesWidget::UnbindCards()
{
	for (const FCard& Card : Cards)
	{
		if (AWDWeapon* Weapon = Card.Weapon.Get())
		{
			Weapon->OnAmmoChanged.RemoveAll(this);
		}
	}
	Cards.Reset();
}

void UWDAbilitiesWidget::RebuildCards()
{
	using namespace WDUIStyle;

	UnbindCards();
	if (!CardRow)
	{
		return;
	}
	CardRow->ClearChildren();

	const AWDCharacter* Character = GetCharacter();
	if (!Character)
	{
		return;
	}
	for (AWDWeapon* Weapon : Character->GetEquipment()->GetWeapons())
	{
		if (!Weapon || WDWeaponSlots::IsArmament(Weapon->Slot))
		{
			continue;
		}

		UBorder* Frame = MakePanel(*WidgetTree, HUDPanel, 8.f);
		UVerticalBox* Column = WidgetTree->ConstructWidget<UVerticalBox>();
		Frame->SetContent(Column);
		UTextBlock* KeyText = MakeText(12, DimText);
		KeyText->SetText(WDHUD::GetSlotKeyName(GetWDController(), Weapon->Slot));
		if (UVerticalBoxSlot* KeySlot = Column->AddChildToVerticalBox(KeyText))
		{
			KeySlot->SetHorizontalAlignment(HAlign_Center);
		}
		UTextBlock* NameText = MakeText(11, DimText);
		NameText->SetText(Weapon->DisplayName);
		if (UVerticalBoxSlot* NameSlot = Column->AddChildToVerticalBox(NameText))
		{
			NameSlot->SetHorizontalAlignment(HAlign_Center);
		}
		UTextBlock* ChargesText = MakeText(18, Text);
		if (UVerticalBoxSlot* ChargesSlot = Column->AddChildToVerticalBox(ChargesText))
		{
			ChargesSlot->SetHorizontalAlignment(HAlign_Center);
		}
		UTextBlock* RechargeText = MakeText(11, Warning);
		if (UVerticalBoxSlot* RechargeSlot = Column->AddChildToVerticalBox(RechargeText))
		{
			RechargeSlot->SetHorizontalAlignment(HAlign_Center);
		}
		if (UHorizontalBoxSlot* CardSlot = CardRow->AddChildToHorizontalBox(WDHUD::MakeSizeBox(*WidgetTree, Frame, 90.f, 0.f)))
		{
			CardSlot->SetPadding(FMargin(4.f, 0.f));
		}

		Weapon->OnAmmoChanged.AddUObject(this, &ThisClass::HandleAmmoChanged);
		Cards.Add({ Weapon, Frame, KeyText, ChargesText, RechargeText });
	}
	Refresh();
}

void UWDAbilitiesWidget::Refresh()
{
	using namespace WDUIStyle;

	const AWDCharacter* Character = GetCharacter();
	const bool bShow = Character && !Character->IsDead() && !Cards.IsEmpty();
	SetVisible(CardRow, bShow);
	if (!bShow)
	{
		StopTimer(RechargeTimer);
		return;
	}

	const AWDWeapon* Held = Character->GetEquipment()->GetCurrentWeapon();
	const AWDPlayerState* OwnerState = Character->GetPlayerState<AWDPlayerState>();
	const UWDAgentDefinition* Agent = OwnerState ? OwnerState->GetAgent() : nullptr;
	const AWDGameState* WDGameState = GetWDGameState();
	const double ServerTime = WDGameState ? WDGameState->GetServerWorldTimeSeconds() : GetWorldTime();
	bool bRecharging = false;
	for (const FCard& Card : Cards)
	{
		const AWDWeapon* Weapon = Card.Weapon.Get();
		if (!Weapon)
		{
			continue;
		}
		const bool bHeld = Weapon == Held;
		const bool bUsable = Weapon->HasAnyAmmo();
		if (UBorder* Frame = Card.Frame.Get())
		{
			Frame->SetBrushColor(bHeld ? HUDPanelSelected : HUDPanel);
		}
		if (UTextBlock* KeyText = Card.KeyText.Get())
		{
			KeyText->SetColorAndOpacity(FSlateColor(bHeld ? Text : DimText));
		}
		if (UTextBlock* ChargesText = Card.ChargesText.Get())
		{
			// The bomb has no charges; an uncharged ultimate shows how far its points are
			const int32 UltimateCost = Weapon->Slot == EWDWeaponSlot::Ultimate && Agent ? Agent->GetUltimateCost() : 0;
			const bool bShowPoints = UltimateCost > 0 && Weapon->GetAmmo() == 0 && OwnerState;
			SetVisible(ChargesText, Weapon->bUsesAmmo);
			SetTextIfChanged(ChargesText, bShowPoints
				? FText::Format(LOCTEXT("UltimatePoints", "{0}/{1}"), FText::AsNumber(OwnerState->GetUltimatePoints()), FText::AsNumber(UltimateCost))
				: FText::AsNumber(Weapon->GetAmmo()));
			ChargesText->SetColorAndOpacity(FSlateColor(bUsable ? Text : DimText));
		}
		if (UTextBlock* RechargeText = Card.RechargeText.Get())
		{
			const double RechargeEnd = Weapon->GetRechargeEndTime();
			const float Left = RechargeEnd > 0.0 ? static_cast<float>(RechargeEnd - ServerTime) : 0.f;
			SetVisible(RechargeText, Left > 0.f);
			if (Left > 0.f)
			{
				bRecharging = true;
				SetTextIfChanged(RechargeText, FText::Format(LOCTEXT("RechargeSeconds", "{0}s"), FText::AsNumber(FMath::CeilToInt(Left))));
			}
		}
	}

	// Counts the seconds down only while a charge is on its way
	if (bRecharging)
	{
		StartTimer(RechargeTimer, this, &ThisClass::Refresh, 0.25f);
	}
	else
	{
		StopTimer(RechargeTimer);
	}
}

// --- Crosshair ---

void UWDCrosshairWidget::BindController(AWDPlayerController& Controller)
{
	Controller.OnHitConfirmed.AddUObject(this, &ThisClass::HandleHitConfirmed);
}

void UWDCrosshairWidget::UnbindController(AWDPlayerController& Controller)
{
	Controller.OnHitConfirmed.RemoveAll(this);
}

void UWDCrosshairWidget::NativeDestruct()
{
	StopTimer(SpreadTimer);
	Super::NativeDestruct();
}

void UWDCrosshairWidget::OnCharacterChanged(AWDCharacter* OldCharacter, AWDCharacter* NewCharacter)
{
	if (OldCharacter)
	{
		OldCharacter->OnDied.RemoveAll(this);
		OldCharacter->GetEquipment()->OnWeaponChanged.RemoveAll(this);
		if (UWDFirstPersonAnimComponent* FirstPersonAnim = OldCharacter->GetFirstPersonAnim())
		{
			FirstPersonAnim->OnAimAlphaMoving.Remove(AimMovingHandle);
		}
	}
	AimMovingHandle.Reset();

	if (NewCharacter)
	{
		NewCharacter->OnDied.AddUObject(this, &ThisClass::HandleCharacterStateChanged);
		NewCharacter->GetEquipment()->OnWeaponChanged.AddUObject(this, &ThisClass::HandleWeaponChanged);
		if (UWDFirstPersonAnimComponent* FirstPersonAnim = NewCharacter->GetFirstPersonAnim())
		{
			AimMovingHandle = FirstPersonAnim->OnAimAlphaMoving.AddUObject(this, &ThisClass::HandleSpreadMayChange);
		}
	}
	BindWeapon(NewCharacter ? NewCharacter->GetEquipment()->GetCurrentWeapon() : nullptr);
}

void UWDCrosshairWidget::OnScoreboardShownChanged()
{
	HandleSpreadMayChange();
}

void UWDCrosshairWidget::BindWeapon(AWDWeapon* NewWeapon)
{
	if (AWDWeapon* OldWeapon = BoundWeapon.Get())
	{
		OldWeapon->OnAmmoChanged.RemoveAll(this);
	}
	BoundWeapon = NewWeapon;
	if (NewWeapon)
	{
		NewWeapon->OnAmmoChanged.AddUObject(this, &ThisClass::HandleShotFired);
	}
	HandleSpreadMayChange();
}

void UWDCrosshairWidget::HandleWeaponChanged(AWDWeapon* NewWeapon, AWDWeapon* OldWeapon)
{
	BindWeapon(NewWeapon);
}

void UWDCrosshairWidget::HandleCharacterStateChanged(AWDCharacter* ChangedCharacter)
{
	HandleSpreadMayChange();
}

void UWDCrosshairWidget::HandleShotFired(AWDWeapon* Weapon)
{
	HandleSpreadMayChange();
}

void UWDCrosshairWidget::HandleSpreadMayChange()
{
	UpdateSpread();
}

void UWDCrosshairWidget::HandleHitConfirmed(bool bKilled)
{
	LastHitTime = GetWorldTime();
	bLastHitKilled = bKilled;
}

void UWDCrosshairWidget::UpdateSpread()
{
	const AWDCharacter* Character = GetCharacter();
	const AWDWeapon* Weapon = BoundWeapon.Get();
	bShowCrosshair = Character && !Character->IsDead() && Weapon && !IsScoreboardShown();
	if (!bShowCrosshair)
	{
		StopTimer(SpreadTimer);
		return;
	}

	// Fades out as the sight comes up, which shows its own aim point
	const UWDFirstPersonAnimComponent* FirstPersonAnim = Character->GetFirstPersonAnim();
	const float AimAlpha = FirstPersonAnim ? FirstPersonAnim->GetAimAlpha() : (Character->IsAiming() ? 1.f : 0.f);
	Opacity = 1.f - AimAlpha;

	// Melee and thrown weapons have no spread; a dot marks the view centre
	bDot = Weapon->SpreadAngle <= 0.f || !WDWeaponSlots::IsArmament(Weapon->Slot) || Weapon->Slot == EWDWeaponSlot::Melee;
	SpreadAngle = Weapon->GetCurrentSpreadAngle();
	const APlayerController* Controller = GetOwningPlayer();
	const float FOV = Controller && Controller->PlayerCameraManager ? Controller->PlayerCameraManager->GetFOVAngle() : 90.f;
	HalfFOV = FMath::DegreesToRadians(FMath::Clamp(FOV, 5.f, 170.f) * 0.5f);

	const bool bBlooming = Weapon->GetSpreadBloom(GetWorldTime()) > 0.f;
	const bool bAimMoving = AimAlpha > 0.f && AimAlpha < 1.f;
	if (bBlooming || bAimMoving)
	{
		StartTimer(SpreadTimer, this, &ThisClass::UpdateSpread, SpreadUpdateInterval);
	}
	else
	{
		StopTimer(SpreadTimer);
	}
}

int32 UWDCrosshairWidget::NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	LayerId = Super::NativePaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, LayerId, InWidgetStyle, bParentEnabled);

	const FVector2f Size = AllottedGeometry.GetLocalSize();
	const FVector2f Center = Size * 0.5f;
	constexpr float Thickness = 2.f;

	if (bShowCrosshair && Opacity > KINDA_SMALL_NUMBER)
	{
		const FLinearColor Color(1.f, 1.f, 1.f, 0.85f * Opacity);
		if (bDot)
		{
			WDUIStyle::DrawBox(OutDrawElements, LayerId, AllottedGeometry, Center - FVector2f(Thickness), FVector2f(Thickness * 2.f), Color);
		}
		else
		{
			// Gap at the radius the spread cone covers on screen
			const float SpreadPixels = FMath::Tan(FMath::DegreesToRadians(SpreadAngle)) / FMath::Tan(HalfFOV) * Size.X * 0.5f;
			const float Gap = FMath::Max(SpreadPixels, 4.f);
			constexpr float Length = 10.f;
			for (const FVector2f Direction : { FVector2f(1.f, 0.f), FVector2f(-1.f, 0.f), FVector2f(0.f, 1.f), FVector2f(0.f, -1.f) })
			{
				WDUIStyle::DrawLine(OutDrawElements, LayerId, AllottedGeometry, Center + Direction * Gap, Center + Direction * (Gap + Length), Color, Thickness);
			}
		}
	}

	const double HitAge = GetWorldTime() - LastHitTime;
	if (LastHitTime >= 0.0 && HitAge <= HitMarkerLifetime)
	{
		const float Alpha = 1.f - static_cast<float>(HitAge) / FMath::Max(HitMarkerLifetime, KINDA_SMALL_NUMBER);
		const FLinearColor Color = bLastHitKilled ? FLinearColor(1.f, 0.2f, 0.15f, Alpha) : FLinearColor(1.f, 1.f, 1.f, Alpha);
		const float Inner = 6.f;
		const float Outer = 14.f * (bLastHitKilled ? 1.3f : 1.f);
		for (const FVector2f Diagonal : { FVector2f(1.f, 1.f), FVector2f(1.f, -1.f), FVector2f(-1.f, 1.f), FVector2f(-1.f, -1.f) })
		{
			const FVector2f Direction = Diagonal.GetSafeNormal();
			WDUIStyle::DrawLine(OutDrawElements, LayerId, AllottedGeometry, Center + Direction * Inner, Center + Direction * Outer, Color, Thickness);
		}
	}
	return LayerId;
}

// --- Damage indicators ---

void UWDDamageIndicatorWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();
	SetVisibility(ESlateVisibility::Collapsed);
}

void UWDDamageIndicatorWidget::BindController(AWDPlayerController& Controller)
{
	Controller.OnDamageTaken.AddUObject(this, &ThisClass::HandleDamageTaken);
}

void UWDDamageIndicatorWidget::UnbindController(AWDPlayerController& Controller)
{
	Controller.OnDamageTaken.RemoveAll(this);
}

void UWDDamageIndicatorWidget::NativeDestruct()
{
	StopTimer(PruneTimer);
	Indicators.Reset();
	Super::NativeDestruct();
}

void UWDDamageIndicatorWidget::HandleDamageTaken(const FVector& SourceLocation, float Damage)
{
	// One indicator per source; a burst from the same spot refreshes it
	const double Now = GetWorldTime();
	FIndicator* Existing = Indicators.FindByPredicate([&SourceLocation](const FIndicator& Indicator)
	{
		return FVector::DistSquared(Indicator.SourceLocation, SourceLocation) < FMath::Square(100.f);
	});
	if (Existing)
	{
		Existing->SourceLocation = SourceLocation;
		Existing->Time = Now;
	}
	else
	{
		Indicators.Add({ SourceLocation, Now });
	}

	SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	StartTimer(PruneTimer, this, &ThisClass::PruneIndicators, WDHUD::FadeInterval);
}

void UWDDamageIndicatorWidget::PruneIndicators()
{
	const double Now = GetWorldTime();
	Indicators.RemoveAll([this, Now](const FIndicator& Indicator) { return Now - Indicator.Time > IndicatorLifetime; });
	if (Indicators.IsEmpty())
	{
		StopTimer(PruneTimer);
		SetVisibility(ESlateVisibility::Collapsed);
	}
}

int32 UWDDamageIndicatorWidget::NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	LayerId = Super::NativePaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, LayerId, InWidgetStyle, bParentEnabled);

	const APlayerController* Controller = GetOwningPlayer();
	if (Indicators.IsEmpty() || !Controller)
	{
		return LayerId;
	}

	FVector ViewLocation;
	FRotator ViewRotation;
	Controller->GetPlayerViewPoint(ViewLocation, ViewRotation);

	const FVector2f Center = AllottedGeometry.GetLocalSize() * 0.5f;
	constexpr float Radius = 160.f;
	constexpr float Thickness = 7.f;
	constexpr int32 BaseSegments = 10;
	const double Now = GetWorldTime();

	for (const FIndicator& Indicator : Indicators)
	{
		const FVector ToSource = Indicator.SourceLocation - ViewLocation;
		// Damage from right here, like a grenade at the feet, has no direction; ring the whole crosshair
		const bool bAround = ToSource.SizeSquared2D() < FMath::Square(50.f);
		// 0 straight ahead, clockwise on screen
		const float Angle = bAround ? 0.f : FRotator::NormalizeAxis(ToSource.Rotation().Yaw - ViewRotation.Yaw);
		const float HalfAngle = bAround ? 180.f : 22.f;
		const int32 Segments = bAround ? BaseSegments * 4 : BaseSegments;

		const float Alpha = 1.f - static_cast<float>(Now - Indicator.Time) / FMath::Max(IndicatorLifetime, KINDA_SMALL_NUMBER);
		FLinearColor Color = WDUIStyle::Damage;
		Color.A = 0.9f * FMath::Clamp(Alpha, 0.f, 1.f);

		TArray<FVector2f> Points;
		Points.Reserve(Segments + 1);
		for (int32 Segment = 0; Segment <= Segments; ++Segment)
		{
			const float Radians = FMath::DegreesToRadians(Angle - HalfAngle + 2.f * HalfAngle * Segment / Segments);
			Points.Add(Center + FVector2f(FMath::Sin(Radians), -FMath::Cos(Radians)) * Radius);
		}
		FSlateDrawElement::MakeLines(OutDrawElements, LayerId, AllottedGeometry.ToPaintGeometry(), MoveTemp(Points), ESlateDrawEffect::None, Color, true, Thickness);
	}
	return LayerId;
}

// --- Killfeed ---

void UWDKillfeedWidget::BuildDefaultLayout(UCanvasPanel& Root)
{
	EntryBox = WidgetTree->ConstructWidget<UVerticalBox>();
	AddToCanvas(Root, EntryBox, FVector2D(1.f, 0.f), FVector2D(1.f, 0.f), FVector2D(-WDUIStyle::HUDMargin, WDUIStyle::HUDMargin));
}

void UWDKillfeedWidget::BindController(AWDPlayerController& Controller)
{
	Controller.OnKillfeedEntry.AddUObject(this, &ThisClass::HandleKillfeedEntry);
}

void UWDKillfeedWidget::UnbindController(AWDPlayerController& Controller)
{
	Controller.OnKillfeedEntry.RemoveAll(this);
}

void UWDKillfeedWidget::NativeDestruct()
{
	StopTimer(FadeTimer);
	Super::NativeDestruct();
}

void UWDKillfeedWidget::HandleKillfeedEntry(const FWDKillfeedEntry& Entry)
{
	if (!EntryBox)
	{
		return;
	}

	UWidget* Row = MakeRow(Entry);
	if (UVerticalBoxSlot* RowSlot = EntryBox->AddChildToVerticalBox(Row))
	{
		RowSlot->SetHorizontalAlignment(HAlign_Right);
		RowSlot->SetPadding(FMargin(0.f, 0.f, 0.f, 4.f));
	}
	Entries.Add({ Row, GetWorldTime() });

	while (Entries.Num() > MaxEntries)
	{
		if (UWidget* Oldest = Entries[0].Row.Get())
		{
			Oldest->RemoveFromParent();
		}
		Entries.RemoveAt(0);
	}
	StartTimer(FadeTimer, this, &ThisClass::UpdateEntries, WDHUD::FadeInterval);
}

UWidget* UWDKillfeedWidget::MakeRow(const FWDKillfeedEntry& Entry)
{
	const AWDPlayerState* WDPlayerState = GetWDPlayerState();
	const FString LocalName = WDPlayerState ? WDPlayerState->GetPlayerName() : FString();
	const int32 LocalTeam = GetLocalTeam();
	// Rows involving the local player stand out
	const bool bInvolvesLocal = !LocalName.IsEmpty() && (Entry.KillerName == LocalName || Entry.VictimName == LocalName);

	UBorder* Frame = WDUIStyle::MakePanel(*WidgetTree, FLinearColor(0.f, 0.f, 0.f, bInvolvesLocal ? 0.7f : 0.4f), 0.f);
	Frame->SetPadding(FMargin(8.f, 6.f));
	UHorizontalBox* Line = WidgetTree->ConstructWidget<UHorizontalBox>();
	Frame->SetContent(Line);

	const auto AddPart = [this, Line](const FText& Text, const FLinearColor& Color)
	{
		UTextBlock* Part = MakeText(16, Color);
		Part->SetText(Text);
		if (UHorizontalBoxSlot* PartSlot = Line->AddChildToHorizontalBox(Part))
		{
			PartSlot->SetPadding(FMargin(Line->GetChildrenCount() > 1 ? 10.f : 0.f, 0.f, 0.f, 0.f));
		}
	};
	if (!Entry.KillerName.IsEmpty())
	{
		AddPart(FText::FromString(Entry.KillerName), WDUIStyle::GetTeamColor(Entry.KillerTeam, LocalTeam));
	}
	AddPart(FText::Format(LOCTEXT("KillCause", "[{0}]"), Entry.GetCauseText()), WDUIStyle::DimText);
	if (Entry.bHeadshot)
	{
		AddPart(LOCTEXT("KillHeadshot", "HEADSHOT"), WDUIStyle::Warning);
	}
	AddPart(FText::FromString(Entry.VictimName), WDUIStyle::GetTeamColor(Entry.VictimTeam, LocalTeam));
	return Frame;
}

void UWDKillfeedWidget::UpdateEntries()
{
	const double Now = GetWorldTime();
	for (int32 Index = Entries.Num() - 1; Index >= 0; --Index)
	{
		const float Remaining = EntryLifetime - static_cast<float>(Now - Entries[Index].Time);
		UWidget* Row = Entries[Index].Row.Get();
		if (Remaining <= 0.f || !Row)
		{
			if (Row)
			{
				Row->RemoveFromParent();
			}
			Entries.RemoveAt(Index);
			continue;
		}
		// Fades over the last second
		Row->SetRenderOpacity(FMath::Clamp(Remaining, 0.f, 1.f));
	}

	if (Entries.IsEmpty())
	{
		StopTimer(FadeTimer);
	}
}

// --- Chat log ---

void UWDChatLogWidget::BuildDefaultLayout(UCanvasPanel& Root)
{
	LineBox = WidgetTree->ConstructWidget<UVerticalBox>();
	AddToCanvas(Root, LineBox, FVector2D(0.f, WDUIStyle::ChatBottom), FVector2D(0.f, 1.f), FVector2D(WDUIStyle::HUDMargin, 0.f));
}

void UWDChatLogWidget::BindController(AWDPlayerController& Controller)
{
	UWDChatComponent* Chat = Controller.GetChatComponent();
	Chat->OnChatReceived.AddUObject(this, &ThisClass::HandleChatReceived);
	Chat->OnInputOpenChanged.AddUObject(this, &ThisClass::HandleInputOpenChanged);
	HandleInputOpenChanged(Chat->IsInputOpen());
}

void UWDChatLogWidget::UnbindController(AWDPlayerController& Controller)
{
	UWDChatComponent* Chat = Controller.GetChatComponent();
	Chat->OnChatReceived.RemoveAll(this);
	Chat->OnInputOpenChanged.RemoveAll(this);
}

void UWDChatLogWidget::NativeDestruct()
{
	StopTimer(FadeTimer);
	Super::NativeDestruct();
}

void UWDChatLogWidget::HandleChatReceived(const FWDChatMessage& Message)
{
	if (!LineBox)
	{
		return;
	}

	UWidget* Row = WDUIStyle::MakeChatLine(*WidgetTree, Message, GetLocalTeam());
	if (UVerticalBoxSlot* RowSlot = LineBox->AddChildToVerticalBox(Row))
	{
		RowSlot->SetPadding(FMargin(0.f, 0.f, 0.f, 2.f));
	}
	Lines.Add({ Row, GetWorldTime() });

	while (Lines.Num() > MaxLines)
	{
		if (UWidget* Oldest = Lines[0].Row.Get())
		{
			Oldest->RemoveFromParent();
		}
		Lines.RemoveAt(0);
	}
	StartTimer(FadeTimer, this, &ThisClass::UpdateLines, WDHUD::FadeInterval);
}

void UWDChatLogWidget::HandleInputOpenChanged(bool bOpen)
{
	SetVisibility(bOpen ? ESlateVisibility::Collapsed : ESlateVisibility::SelfHitTestInvisible);
}

void UWDChatLogWidget::UpdateLines()
{
	const double Now = GetWorldTime();
	for (int32 Index = Lines.Num() - 1; Index >= 0; --Index)
	{
		const float Remaining = LineLifetime - static_cast<float>(Now - Lines[Index].Time);
		UWidget* Row = Lines[Index].Row.Get();
		if (Remaining <= 0.f || !Row)
		{
			if (Row)
			{
				Row->RemoveFromParent();
			}
			Lines.RemoveAt(Index);
			continue;
		}
		// Fades over the last second
		Row->SetRenderOpacity(FMath::Clamp(Remaining, 0.f, 1.f));
	}

	if (Lines.IsEmpty())
	{
		StopTimer(FadeTimer);
	}
}

// --- Debug stats ---

void UWDDebugStatsWidget::BuildDefaultLayout(UCanvasPanel& Root)
{
	using namespace WDUIStyle;

	UBorder* Backing = MakePanel(*WidgetTree, HUDPanel, 8.f);
	StatsPanel = Backing;
	// To the right of the minimap, out of the way of the match status in the middle
	constexpr float MinimapSize = 220.f;
	AddToCanvas(Root, Backing, FVector2D(0.f, 0.f), FVector2D(0.f, 0.f), FVector2D(HUDMargin + MinimapSize + RowPadding * 2.f, HUDMargin));

	UVerticalBox* Rows = WidgetTree->ConstructWidget<UVerticalBox>();
	Backing->SetContent(Rows);
	FrameText = MakeText(14, Good);
	ThreadText = MakeText(11, Text);
	NetText = MakeText(11, Text);
	for (UTextBlock* Line : { FrameText.Get(), ThreadText.Get(), NetText.Get() })
	{
		Rows->AddChildToVerticalBox(Line);
	}
	SetVisible(StatsPanel, false);
}

void UWDDebugStatsWidget::BindController(AWDPlayerController& Controller)
{
	Controller.OnDebugStatsToggled.AddUObject(this, &ThisClass::HandleDebugStatsToggled);
	HandleDebugStatsToggled();
}

void UWDDebugStatsWidget::UnbindController(AWDPlayerController& Controller)
{
	Controller.OnDebugStatsToggled.RemoveAll(this);
}

void UWDDebugStatsWidget::NativeDestruct()
{
	StopTimer(UpdateTimer);
	Super::NativeDestruct();
}

void UWDDebugStatsWidget::HandleDebugStatsToggled()
{
	const UWDGameUserSettings* Settings = UWDGameUserSettings::Get();
	const bool bShown = Settings && Settings->IsDebugStatsShown();
	SetVisible(StatsPanel, bShown);
	if (bShown)
	{
		// The first reading starts the average
		LastRefreshTime = 0.0;
		Refresh();
		StartTimer(UpdateTimer, this, &ThisClass::Refresh, UpdateInterval);
	}
	else
	{
		StopTimer(UpdateTimer);
	}
}

void UWDDebugStatsWidget::Refresh()
{
	// Frames counted over the real time since the last reading, so a hitch shows however short
	const double Now = FPlatformTime::Seconds();
	const uint64 Frame = GFrameCounter;
	const double Elapsed = Now - LastRefreshTime;
	const bool bHasAverage = LastRefreshTime > 0.0 && Elapsed > 0.0 && Frame > LastFrameCounter;
	const double FramesPerSecond = bHasAverage ? static_cast<double>(Frame - LastFrameCounter) / Elapsed : 0.0;
	LastRefreshTime = Now;
	LastFrameCounter = Frame;

	FNumberFormattingOptions OneDecimal;
	OneDecimal.SetMinimumFractionalDigits(1).SetMaximumFractionalDigits(1);
	if (FrameText && bHasAverage)
	{
		SetTextIfChanged(FrameText, FText::Format(LOCTEXT("DebugFrame", "{0} FPS   {1} ms"),
			FText::AsNumber(FMath::RoundToInt(FramesPerSecond)), FText::AsNumber(1000.0 / FramesPerSecond, &OneDecimal)));
		FrameText->SetColorAndOpacity(FSlateColor(FramesPerSecond >= 60.0 ? WDUIStyle::Good : FramesPerSecond >= 30.0 ? WDUIStyle::Warning : WDUIStyle::Bad));
	}
	SetTextIfChanged(ThreadText, FText::Format(LOCTEXT("DebugThreads", "Game {0} ms   Render {1} ms   GPU {2} ms"),
		FText::AsNumber(FPlatformTime::ToMilliseconds(GGameThreadTime), &OneDecimal),
		FText::AsNumber(FPlatformTime::ToMilliseconds(GRenderThreadTime), &OneDecimal),
		FText::AsNumber(FPlatformTime::ToMilliseconds(RHIGetGPUFrameCycles()), &OneDecimal)));

	const AWDPlayerState* WDPlayerState = GetWDPlayerState();
	SetTextIfChanged(NetText, FText::Format(LOCTEXT("DebugPing", "Ping {0} ms"),
		FText::AsNumber(WDPlayerState ? FMath::RoundToInt(WDPlayerState->GetPingInMilliseconds()) : 0)));
}

// --- Match status ---

void UWDMatchStatusWidget::BuildDefaultLayout(UCanvasPanel& Root)
{
	using namespace WDUIStyle;

	UVerticalBox* Column = WidgetTree->ConstructWidget<UVerticalBox>();
	AddToCanvas(Root, Column, FVector2D(0.5f, 0.f), FVector2D(0.5f, 0.f), FVector2D(0.f, HUDMargin));

	UBorder* Time = MakePanel(*WidgetTree, HUDPanel, 0.f);
	Time->SetPadding(FMargin(10.f, 4.f));
	TimeText = MakeText(20, Text);
	Time->SetContent(TimeText);
	TimePanel = Time;
	if (UVerticalBoxSlot* TimeSlot = Column->AddChildToVerticalBox(Time))
	{
		TimeSlot->SetHorizontalAlignment(HAlign_Center);
		TimeSlot->SetPadding(FMargin(0.f, 0.f, 0.f, 6.f));
	}

	TeamBox = WidgetTree->ConstructWidget<UHorizontalBox>();
	if (UVerticalBoxSlot* TeamSlot = Column->AddChildToVerticalBox(TeamBox))
	{
		TeamSlot->SetHorizontalAlignment(HAlign_Center);
		TeamSlot->SetPadding(FMargin(0.f, 0.f, 0.f, 6.f));
	}

	UBorder* RoundFrame = MakePanel(*WidgetTree, HUDPanel, 0.f);
	RoundFrame->SetPadding(FMargin(10.f, 4.f));
	RoundText = MakeText(14, Text);
	RoundFrame->SetContent(RoundText);
	RoundPanel = RoundFrame;
	if (UVerticalBoxSlot* RoundSlot = Column->AddChildToVerticalBox(RoundFrame))
	{
		RoundSlot->SetHorizontalAlignment(HAlign_Center);
	}
}

void UWDMatchStatusWidget::NativeDestruct()
{
	StopTimer(ClockTimer);
	UnbindPlayers();
	Super::NativeDestruct();
}

void UWDMatchStatusWidget::OnGameStateChanged(AWDGameState* OldGameState, AWDGameState* NewGameState)
{
	if (OldGameState)
	{
		OldGameState->OnScoresChanged.RemoveAll(this);
		OldGameState->OnPhaseChanged.RemoveAll(this);
		OldGameState->OnPlayersChanged.RemoveAll(this);
	}
	if (NewGameState)
	{
		NewGameState->OnScoresChanged.AddUObject(this, &ThisClass::HandleScoresChanged);
		NewGameState->OnPhaseChanged.AddUObject(this, &ThisClass::HandlePhaseChanged);
		NewGameState->OnPlayersChanged.AddUObject(this, &ThisClass::HandlePlayersChanged);
	}

	SetVisibility(NewGameState ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed);
	BindPlayers();
	RebuildTeams();
	RefreshRound();
	RefreshClock();
}

void UWDMatchStatusWidget::OnPlayerStateChanged(AWDPlayerState* OldPlayerState, AWDPlayerState* NewPlayerState)
{
	OnLocalTeamChanged();
}

void UWDMatchStatusWidget::OnLocalTeamChanged()
{
	RebuildTeams();
	RefreshRound();
}

void UWDMatchStatusWidget::HandleScoresChanged(AWDGameState* ChangedGameState)
{
	RefreshScores();
}

void UWDMatchStatusWidget::HandlePhaseChanged(AWDGameState* ChangedGameState)
{
	RefreshRound();
	RefreshClock();
}

void UWDMatchStatusWidget::HandlePlayersChanged(AWDGameState* ChangedGameState)
{
	BindPlayers();
	RefreshAlive();
}

void UWDMatchStatusWidget::HandleAliveChanged(AWDPlayerState* ChangedPlayerState)
{
	RefreshAlive();
}

void UWDMatchStatusWidget::HandleTeamChanged(AWDPlayerState* ChangedPlayerState, FGenericTeamId NewTeamId)
{
	RefreshAlive();
}

void UWDMatchStatusWidget::BindPlayers()
{
	UnbindPlayers();
	const AWDGameState* WDGameState = GetWDGameState();
	if (!WDGameState)
	{
		return;
	}
	for (APlayerState* Player : WDGameState->PlayerArray)
	{
		if (AWDPlayerState* WDPlayer = Cast<AWDPlayerState>(Player))
		{
			WDPlayer->OnAliveChanged.AddUObject(this, &ThisClass::HandleAliveChanged);
			WDPlayer->OnTeamChanged.AddUniqueDynamic(this, &ThisClass::HandleTeamChanged);
			BoundPlayers.Add(WDPlayer);
		}
	}
}

void UWDMatchStatusWidget::UnbindPlayers()
{
	for (const TWeakObjectPtr<AWDPlayerState>& Bound : BoundPlayers)
	{
		if (AWDPlayerState* WDPlayer = Bound.Get())
		{
			WDPlayer->OnAliveChanged.RemoveAll(this);
			WDPlayer->OnTeamChanged.RemoveDynamic(this, &ThisClass::HandleTeamChanged);
		}
	}
	BoundPlayers.Reset();
}

void UWDMatchStatusWidget::RebuildTeams()
{
	TeamCells.Reset();
	if (!TeamBox)
	{
		return;
	}
	TeamBox->ClearChildren();

	const AWDGameState* WDGameState = GetWDGameState();
	if (!WDGameState)
	{
		return;
	}

	using namespace WDUIStyle;
	const int32 LocalTeam = GetLocalTeam();
	for (const int32 Team : WDHUD::GetTeamDisplayOrder(*WDGameState, LocalTeam))
	{
		const FLinearColor Color = GetTeamColor(Team, LocalTeam);
		UBorder* Frame = MakePanel(*WidgetTree, FLinearColor(0.f, 0.f, 0.f, Team == LocalTeam ? 0.6f : 0.45f), 8.f);

		UVerticalBox* Column = WidgetTree->ConstructWidget<UVerticalBox>();
		UHorizontalBox* Header = WidgetTree->ConstructWidget<UHorizontalBox>();
		UTextBlock* Name = MakeText(14, Color);
		Name->SetText(WDHUD::GetTeamName(Team));
		if (UHorizontalBoxSlot* NameSlot = Header->AddChildToHorizontalBox(Name))
		{
			NameSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
			NameSlot->SetVerticalAlignment(VAlign_Bottom);
		}
		UTextBlock* Score = MakeText(22, Text);
		Header->AddChildToHorizontalBox(Score);
		Column->AddChildToVerticalBox(Header);

		UProgressBar* Bar = MakeBar(Color);
		if (UVerticalBoxSlot* BarSlot = Column->AddChildToVerticalBox(WDHUD::MakeSizeBox(*WidgetTree, Bar, 0.f, 6.f)))
		{
			BarSlot->SetPadding(FMargin(0.f, 4.f, 0.f, 0.f));
		}
		UHorizontalBox* AliveBox = WidgetTree->ConstructWidget<UHorizontalBox>();
		if (UVerticalBoxSlot* AliveSlot = Column->AddChildToVerticalBox(AliveBox))
		{
			AliveSlot->SetPadding(FMargin(0.f, 5.f, 0.f, 0.f));
		}
		Frame->SetContent(WDHUD::MakeSizeBox(*WidgetTree, Column, 134.f, 0.f));

		if (UHorizontalBoxSlot* PanelSlot = TeamBox->AddChildToHorizontalBox(Frame))
		{
			PanelSlot->SetPadding(FMargin(TeamCells.IsEmpty() ? 0.f : 6.f, 0.f, 0.f, 0.f));
		}
		FTeamCells& Cells = TeamCells.AddDefaulted_GetRef();
		Cells.Team = Team;
		Cells.Panel = Frame;
		Cells.Name = Name;
		Cells.Score = Score;
		Cells.Bar = Bar;
		Cells.AliveBox = AliveBox;
	}
	RefreshScores();
	RefreshAlive();
}

void UWDMatchStatusWidget::RefreshAlive()
{
	const AWDGameState* WDGameState = GetWDGameState();
	if (!WDGameState)
	{
		return;
	}

	using namespace WDUIStyle;
	const int32 LocalTeam = GetLocalTeam();
	for (FTeamCells& Cells : TeamCells)
	{
		int32 Members = 0;
		int32 Alive = 0;
		for (const APlayerState* Player : WDGameState->PlayerArray)
		{
			const AWDPlayerState* WDPlayer = Cast<AWDPlayerState>(Player);
			if (WDPlayer && !WDPlayer->IsOnlyASpectator() && WDPlayer->GetTeamIndex() == Cells.Team)
			{
				++Members;
				Alive += WDPlayer->IsAlive() ? 1 : 0;
			}
		}
		UHorizontalBox* AliveBox = Cells.AliveBox.Get();
		if (!AliveBox || (Members == Cells.ShownMembers && Alive == Cells.ShownAlive))
		{
			continue;
		}
		Cells.ShownMembers = Members;
		Cells.ShownAlive = Alive;

		// The living first, in the team's colour; the fallen after them, dimmed
		AliveBox->ClearChildren();
		const FLinearColor Color = GetTeamColor(Cells.Team, LocalTeam);
		for (int32 Index = 0; Index < Members; ++Index)
		{
			UBorder* Mark = MakePanel(*WidgetTree, Index < Alive ? Color : FLinearColor(1.f, 1.f, 1.f, 0.12f), 0.f);
			if (UHorizontalBoxSlot* MarkSlot = AliveBox->AddChildToHorizontalBox(WDHUD::MakeSizeBox(*WidgetTree, Mark, 10.f, 14.f)))
			{
				MarkSlot->SetPadding(FMargin(Index == 0 ? 0.f : 4.f, 0.f, 0.f, 0.f));
			}
		}
	}
}

void UWDMatchStatusWidget::RefreshScores()
{
	const AWDGameState* WDGameState = GetWDGameState();
	if (!WDGameState)
	{
		return;
	}
	// The game mode sets the number of teams when the match resets
	if (TeamBox && TeamCells.Num() != WDGameState->GetNumTeams())
	{
		RebuildTeams();
		return;
	}

	for (const FTeamCells& Cells : TeamCells)
	{
		const int32 Score = WDGameState->GetTeamScore(Cells.Team);
		SetTextIfChanged(Cells.Score.Get(), FText::AsNumber(Score));
		if (UProgressBar* Bar = Cells.Bar.Get())
		{
			Bar->SetPercent(WDGameState->GetScoreToWin() > 0 ? FMath::Clamp(static_cast<float>(Score) / WDGameState->GetScoreToWin(), 0.f, 1.f) : 0.f);
		}
	}
}

void UWDMatchStatusWidget::RefreshRound()
{
	const AWDGameState* WDGameState = GetWDGameState();
	const FWDRoundInfo* Round = WDGameState && WDGameState->IsMatchInProgress() ? &WDGameState->GetRound() : nullptr;
	SetVisible(RoundPanel, Round && Round->Number > 0);
	if (!Round || Round->Number <= 0)
	{
		return;
	}

	const int32 LocalTeam = GetLocalTeam();
	TArray<FText> Parts;
	Parts.Add(Round->bOvertime ? FText::Format(LOCTEXT("OvertimeRound", "ROUND {0}  OVERTIME"), FText::AsNumber(Round->Number))
		: FText::Format(LOCTEXT("RoundNumber", "ROUND {0}"), FText::AsNumber(Round->Number)));
	if (LocalTeam != INDEX_NONE)
	{
		Parts.Add(WDGameState->IsAttacking(LocalTeam) ? LOCTEXT("SideAttack", "ATTACK") : LOCTEXT("SideDefense", "DEFENSE"));
	}
	if (Round->Phase == EWDRoundPhase::Buy)
	{
		Parts.Add(LOCTEXT("BuyPhase", "BUY PHASE"));
	}
	else if (Round->Phase == EWDRoundPhase::Combat && Round->bBombPlanted)
	{
		Parts.Add(LOCTEXT("BombPlantedTag", "BOMB PLANTED"));
	}
	SetTextIfChanged(RoundText, FText::Join(FText::AsCultureInvariant(TEXT("   ")), Parts));
}

void UWDMatchStatusWidget::RefreshClock()
{
	const AWDGameState* WDGameState = GetWDGameState();
	const bool bInProgress = WDGameState && WDGameState->IsMatchInProgress();
	const float TimeLeft = WDGameState ? WDGameState->GetPhaseTimeRemaining() : -1.f;

	SetVisible(TimePanel, bInProgress && TimeLeft >= 0.f);
	if (bInProgress && TimeLeft >= 0.f)
	{
		SetTextIfChanged(TimeText, WDHUD::FormatTime(TimeLeft));
		if (TimeText)
		{
			// The buy phase and the bomb's fuse count down in their own colours
			const FWDRoundInfo& Round = WDGameState->GetRound();
			const FLinearColor ClockColor = WDGameState->IsBuyPhase() ? WDUIStyle::Warning
				: Round.Phase == EWDRoundPhase::Combat && Round.bBombPlanted ? WDUIStyle::Bad : WDUIStyle::Text;
			TimeText->SetColorAndOpacity(FSlateColor(ClockColor));
		}
	}

	if (bInProgress)
	{
		StartTimer(ClockTimer, this, &ThisClass::RefreshClock, WDHUD::ClockInterval);
	}
	else
	{
		StopTimer(ClockTimer);
	}
}

// --- Match banner ---

void UWDMatchBannerWidget::BuildDefaultLayout(UCanvasPanel& Root)
{
	using namespace WDUIStyle;

	UBorder* Frame = MakePanel(*WidgetTree, FLinearColor(0.f, 0.f, 0.f, 0.55f), 0.f);
	Frame->SetPadding(FMargin(28.f, 14.f));
	UCanvasPanelSlot* PanelSlot = AddToCanvas(Root, Frame, FVector2D(0.5f, 0.2f), FVector2D(0.5f, 0.f), FVector2D::ZeroVector);
	BannerPanel = Frame;

	UVerticalBox* Column = WidgetTree->ConstructWidget<UVerticalBox>();
	Frame->SetContent(Column);
	TitleText = MakeText(44, Text);
	if (UVerticalBoxSlot* TitleSlot = Column->AddChildToVerticalBox(TitleText))
	{
		TitleSlot->SetHorizontalAlignment(HAlign_Center);
	}
	SubtitleText = MakeText(18, Text);
	if (UVerticalBoxSlot* SubtitleSlot = Column->AddChildToVerticalBox(SubtitleText))
	{
		SubtitleSlot->SetHorizontalAlignment(HAlign_Center);
	}
	ExperienceText = MakeText(16, Money);
	if (UVerticalBoxSlot* ExperienceSlot = Column->AddChildToVerticalBox(ExperienceText))
	{
		ExperienceSlot->SetHorizontalAlignment(HAlign_Center);
		ExperienceSlot->SetPadding(FMargin(0.f, 6.f, 0.f, 0.f));
	}
	ExperienceText->SetVisibility(ESlateVisibility::Collapsed);
	Frame->SetVisibility(ESlateVisibility::Collapsed);
}

void UWDMatchBannerWidget::NativeDestruct()
{
	StopTimer(CountdownTimer);
	Super::NativeDestruct();
}

void UWDMatchBannerWidget::OnGameStateChanged(AWDGameState* OldGameState, AWDGameState* NewGameState)
{
	if (OldGameState)
	{
		OldGameState->OnPhaseChanged.RemoveAll(this);
	}
	if (NewGameState)
	{
		NewGameState->OnPhaseChanged.AddUObject(this, &ThisClass::HandlePhaseChanged);
	}
	Refresh();
}

void UWDMatchBannerWidget::OnLocalTeamChanged()
{
	Refresh();
}

void UWDMatchBannerWidget::HandlePhaseChanged(AWDGameState* ChangedGameState)
{
	Refresh();
}

void UWDMatchBannerWidget::Refresh()
{
	const AWDGameState* WDGameState = GetWDGameState();
	const int32 LocalTeam = GetLocalTeam();
	FText Title;
	TArray<FText> SubtitleParts;
	FText Experience;
	FLinearColor TitleColor = WDUIStyle::Text;

	if (WDGameState)
	{
		const float TimeLeft = WDGameState->GetPhaseTimeRemaining();
		if (WDGameState->GetMatchState() == MatchState::WaitingToStart)
		{
			Title = TimeLeft >= 0.f
				? FText::Format(LOCTEXT("MatchStartsIn", "MATCH STARTS IN {0}"), FText::AsNumber(FMath::CeilToInt(TimeLeft)))
				: LOCTEXT("WaitingForPlayers", "WAITING FOR PLAYERS");
			if (LocalTeam != INDEX_NONE)
			{
				SubtitleParts.Add(FText::Format(LOCTEXT("YourTeam", "You are on {0}"), WDHUD::GetTeamName(LocalTeam)));
			}
		}
		else if (WDGameState->IsMatchInProgress() && WDGameState->GetRound().Phase == EWDRoundPhase::Buy)
		{
			const FWDRoundInfo& Round = WDGameState->GetRound();
			Title = LOCTEXT("BuyBanner", "BUY PHASE");
			TitleColor = WDUIStyle::Warning;
			if (LocalTeam != INDEX_NONE)
			{
				SubtitleParts.Add(WDGameState->IsAttacking(LocalTeam) ? LOCTEXT("YouAttack", "You attack") : LOCTEXT("YouDefend", "You defend"));
			}
			if (TimeLeft >= 0.f)
			{
				SubtitleParts.Add(FText::Format(LOCTEXT("RoundStartsIn", "Round {0} starts in {1}"), FText::AsNumber(Round.Number), FText::AsNumber(FMath::CeilToInt(TimeLeft))));
			}
		}
		else if (WDGameState->IsMatchInProgress() && WDGameState->GetRound().Phase == EWDRoundPhase::RoundEnd)
		{
			const FWDRoundInfo& Round = WDGameState->GetRound();
			const bool bWon = Round.Winner != INDEX_NONE && Round.Winner == LocalTeam;
			Title = LocalTeam == INDEX_NONE ? FText::Format(LOCTEXT("RoundTo", "ROUND TO {0}"), WDHUD::GetTeamName(Round.Winner).ToUpper())
				: bWon ? LOCTEXT("RoundWon", "ROUND WON") : LOCTEXT("RoundLost", "ROUND LOST");
			TitleColor = WDUIStyle::GetTeamColor(Round.Winner, LocalTeam);
			switch (Round.EndReason)
			{
			case EWDRoundEndReason::Eliminated:
				SubtitleParts.Add(Round.Winner == LocalTeam ? LOCTEXT("EnemiesEliminated", "Enemy team eliminated") : LOCTEXT("TeamEliminated", "Your team was eliminated"));
				break;
			case EWDRoundEndReason::TimeUp:
				SubtitleParts.Add(LOCTEXT("TimeUp", "Time ran out: the defenders hold"));
				break;
			case EWDRoundEndReason::Detonated:
				SubtitleParts.Add(LOCTEXT("BombDetonated", "The bomb went off"));
				break;
			case EWDRoundEndReason::Defused:
				SubtitleParts.Add(LOCTEXT("BombDefused", "The bomb was defused"));
				break;
			default:
				break;
			}
		}
		else if (WDGameState->GetMatchState() == MatchState::WaitingPostMatch)
		{
			const int32 Winner = WDGameState->GetWinningTeam();
			if (Winner == INDEX_NONE)
			{
				Title = LOCTEXT("Draw", "DRAW");
				TitleColor = WDUIStyle::Warning;
			}
			else
			{
				Title = Winner == LocalTeam ? LOCTEXT("Victory", "VICTORY") : LOCTEXT("Defeat", "DEFEAT");
				TitleColor = WDUIStyle::GetTeamColor(Winner, LocalTeam);
				SubtitleParts.Add(FText::Format(LOCTEXT("TeamWins", "{0} wins"), WDHUD::GetTeamName(Winner)));
			}
			if (TimeLeft >= 0.f)
			{
				SubtitleParts.Add(FText::Format(LOCTEXT("NextMatchIn", "Next match in {0}"), FText::AsNumber(FMath::CeilToInt(TimeLeft))));
			}
			// The result's experience arrives with the player state, picked up by the countdown's refresh
			const AWDPlayerState* LocalState = GetWDPlayerState();
			if (LocalState && LocalState->GetMatchProgress().Result != EWDMatchResult::None)
			{
				Experience = FText::Format(LOCTEXT("MatchExperience", "+{0} XP this match   LEVEL {1}"),
					FText::AsNumber(LocalState->GetMatchProgress().Experience), FText::AsNumber(LocalState->GetPlayerLevel()));
			}
		}
	}

	const bool bShow = !Title.IsEmpty();
	SetVisible(BannerPanel, bShow);
	if (bShow)
	{
		SetTextIfChanged(TitleText, Title);
		if (TitleText)
		{
			TitleText->SetColorAndOpacity(FSlateColor(TitleColor));
		}
		SetVisible(SubtitleText, !SubtitleParts.IsEmpty());
		SetTextIfChanged(SubtitleText, FText::Join(FText::AsCultureInvariant(TEXT("   ")), SubtitleParts));
		SetVisible(ExperienceText, !Experience.IsEmpty());
		SetTextIfChanged(ExperienceText, Experience);
		StartTimer(CountdownTimer, this, &ThisClass::Refresh, WDHUD::ClockInterval);
	}
	else
	{
		StopTimer(CountdownTimer);
	}
}

// --- Scoreboard ---

void UWDScoreboardWidget::BuildDefaultLayout(UCanvasPanel& Root)
{
	UBorder* Frame = WDUIStyle::MakePanel(*WidgetTree, FLinearColor(0.f, 0.f, 0.f, 0.7f), 12.f);
	BoardSlot = AddToCanvas(Root, Frame, FVector2D(0.5f, 0.2f), FVector2D(0.5f, 0.f), FVector2D::ZeroVector);
	BoardPanel = Frame;

	RowBox = WidgetTree->ConstructWidget<UVerticalBox>();
	Frame->SetContent(WDHUD::MakeSizeBox(*WidgetTree, RowBox, BoardWidth, 0.f));
	Frame->SetVisibility(ESlateVisibility::Collapsed);
}

void UWDScoreboardWidget::NativeDestruct()
{
	Super::NativeDestruct();
	// Context is cleared by now; this drops what UpdateBindings held
	UpdateBindings();
}

void UWDScoreboardWidget::OnGameStateChanged(AWDGameState* OldGameState, AWDGameState* NewGameState)
{
	UpdateBindings();
}

void UWDScoreboardWidget::OnScoreboardShownChanged()
{
	UpdateBindings();
}

void UWDScoreboardWidget::OnLocalTeamChanged()
{
	Rebuild();
}

void UWDScoreboardWidget::UpdateBindings()
{
	AWDGameState* Wanted = IsScoreboardShown() ? GetWDGameState() : nullptr;
	if (BoundGameState.Get() != Wanted)
	{
		if (AWDGameState* OldGameState = BoundGameState.Get())
		{
			OldGameState->OnPlayersChanged.RemoveAll(this);
			OldGameState->OnScoresChanged.RemoveAll(this);
			OldGameState->OnPhaseChanged.RemoveAll(this);
			OldGameState->OnAgentsChanged.RemoveAll(this);
		}
		BoundGameState = Wanted;
		if (Wanted)
		{
			Wanted->OnPlayersChanged.AddUObject(this, &ThisClass::HandleGameStateChanged);
			Wanted->OnScoresChanged.AddUObject(this, &ThisClass::HandleGameStateChanged);
			Wanted->OnPhaseChanged.AddUObject(this, &ThisClass::HandleGameStateChanged);
			Wanted->OnAgentsChanged.AddUObject(this, &ThisClass::HandleGameStateChanged);
		}
	}

	if (Wanted)
	{
		BindPlayers();
	}
	else
	{
		UnbindPlayers();
	}
	SetVisible(BoardPanel, Wanted != nullptr);
	Rebuild();
}

void UWDScoreboardWidget::BindPlayers()
{
	UnbindPlayers();
	const AWDGameState* WDGameState = BoundGameState.Get();
	if (!WDGameState)
	{
		return;
	}
	for (APlayerState* Player : WDGameState->PlayerArray)
	{
		if (AWDPlayerState* WDPlayer = Cast<AWDPlayerState>(Player))
		{
			WDPlayer->OnInfoChanged.AddUObject(this, &ThisClass::HandlePlayerInfoChanged);
			WDPlayer->OnMoneyChanged.AddUObject(this, &ThisClass::HandlePlayerInfoChanged);
			WDPlayer->OnUltimatePointsChanged.AddUObject(this, &ThisClass::HandlePlayerInfoChanged);
			WDPlayer->OnTeamChanged.AddUniqueDynamic(this, &ThisClass::HandleTeamChanged);
			BoundPlayers.Add(WDPlayer);
		}
	}
}

void UWDScoreboardWidget::UnbindPlayers()
{
	for (const TWeakObjectPtr<AWDPlayerState>& Player : BoundPlayers)
	{
		if (AWDPlayerState* WDPlayer = Player.Get())
		{
			WDPlayer->OnInfoChanged.RemoveAll(this);
			WDPlayer->OnMoneyChanged.RemoveAll(this);
			WDPlayer->OnUltimatePointsChanged.RemoveAll(this);
			WDPlayer->OnTeamChanged.RemoveDynamic(this, &ThisClass::HandleTeamChanged);
		}
	}
	BoundPlayers.Reset();
}

void UWDScoreboardWidget::HandleGameStateChanged(AWDGameState* ChangedGameState)
{
	BindPlayers();
	Rebuild();
}

void UWDScoreboardWidget::HandlePlayerInfoChanged(AWDPlayerState* ChangedPlayerState)
{
	Rebuild();
}

void UWDScoreboardWidget::HandleTeamChanged(AWDPlayerState* ChangedPlayerState, FGenericTeamId NewTeamId)
{
	Rebuild();
}

void UWDScoreboardWidget::Rebuild()
{
	const AWDGameState* WDGameState = BoundGameState.Get();
	if (!RowBox || !WDGameState)
	{
		return;
	}
	RowBox->ClearChildren();

	// Below the result banner after the match
	if (UCanvasPanelSlot* PanelSlot = BoardSlot.Get())
	{
		const float Top = WDGameState->GetMatchState() == MatchState::WaitingPostMatch ? 0.36f : 0.2f;
		PanelSlot->SetAnchors(FAnchors(0.5f, Top));
	}

	const int32 LocalTeam = GetLocalTeam();
	const APlayerState* LocalState = GetWDPlayerState();
	const FLinearColor None(0.f, 0.f, 0.f, 0.f);
	AddRow({ LOCTEXT("LevelHeader", "LV"), LOCTEXT("AgentHeader", "AGENT"), LOCTEXT("PlayerHeader", "PLAYER"), LOCTEXT("UltimateHeader", "ULT"),
		LOCTEXT("CreditsHeader", "CREDITS"), LOCTEXT("KillsHeader", "K"), LOCTEXT("DeathsHeader", "D"), LOCTEXT("AssistsHeader", "A") }, WDUIStyle::DimText, None);

	for (const int32 Team : WDHUD::GetTeamDisplayOrder(*WDGameState, LocalTeam))
	{
		// Players of the team, best first
		TArray<const AWDPlayerState*> Roster;
		for (const APlayerState* Other : WDGameState->PlayerArray)
		{
			const AWDPlayerState* WDOther = Cast<AWDPlayerState>(Other);
			if (WDOther && WDOther->GetTeamIndex() == Team)
			{
				Roster.Add(WDOther);
			}
		}
		Roster.Sort([](const AWDPlayerState& A, const AWDPlayerState& B)
		{
			return A.GetKills() != B.GetKills() ? A.GetKills() > B.GetKills() : A.GetDeaths() < B.GetDeaths();
		});

		const FLinearColor Color = WDUIStyle::GetTeamColor(Team, LocalTeam);
		FScoreRow TeamRow;
		TeamRow.Name = FText::Format(LOCTEXT("TeamRow", "{0}  {1}"), WDHUD::GetTeamName(Team), FText::AsNumber(WDGameState->GetTeamScore(Team)));
		AddRow(TeamRow, Color, FLinearColor(Color.R, Color.G, Color.B, 0.2f));
		for (const AWDPlayerState* Player : Roster)
		{
			FScoreRow PlayerRow;
			PlayerRow.Level = FText::AsNumber(Player->GetPlayerLevel());
			PlayerRow.Name = FText::FromString(Player->GetPlayerName());
			if (const UWDAgentDefinition* Agent = Player->GetAgent())
			{
				PlayerRow.Agent = Agent->DisplayName;
				if (const int32 UltimateCost = Agent->GetUltimateCost(); UltimateCost > 0)
				{
					PlayerRow.Ultimate = Player->GetUltimatePoints() >= UltimateCost ? LOCTEXT("UltimateReady", "READY")
						: FText::Format(LOCTEXT("ScoreUltimatePoints", "{0}/{1}"), FText::AsNumber(Player->GetUltimatePoints()), FText::AsNumber(UltimateCost));
				}
			}
			// What the other team can spend stays hidden
			if (Team == LocalTeam)
			{
				PlayerRow.Credits = FText::AsNumber(Player->GetMoney());
			}
			PlayerRow.Kills = FText::AsNumber(Player->GetKills());
			PlayerRow.Deaths = FText::AsNumber(Player->GetDeaths());
			PlayerRow.Assists = FText::AsNumber(Player->GetAssists());
			AddRow(PlayerRow, WDUIStyle::Text, Player == LocalState ? FLinearColor(1.f, 1.f, 1.f, 0.12f) : None);
		}
	}

	AddRoundHistory(*WDGameState, LocalTeam);

	// After the match: how the local player did
	const AWDPlayerState* LocalWDState = GetWDPlayerState();
	if (LocalWDState && WDGameState->GetMatchState() == MatchState::WaitingPostMatch)
	{
		UTextBlock* Summary = MakeText(15, WDUIStyle::Text);
		Summary->SetText(FText::Format(LOCTEXT("MatchSummary", "YOUR MATCH   {0} kills   {1} deaths   {2} assists   {3} headshot kills"),
			FText::AsNumber(LocalWDState->GetKills()), FText::AsNumber(LocalWDState->GetDeaths()), FText::AsNumber(LocalWDState->GetAssists()),
			FText::AsNumber(LocalWDState->GetHeadshotKills())));
		if (UVerticalBoxSlot* SummarySlot = RowBox->AddChildToVerticalBox(Summary))
		{
			SummarySlot->SetPadding(FMargin(6.f, 10.f, 6.f, 0.f));
		}
	}
}

void UWDScoreboardWidget::AddRoundHistory(const AWDGameState& WDGameState, int32 LocalTeam)
{
	const TArray<FWDRoundRecord>& History = WDGameState.GetRoundHistory();
	if (History.IsEmpty())
	{
		return;
	}

	UHorizontalBox* Strip = WidgetTree->ConstructWidget<UHorizontalBox>();
	if (UVerticalBoxSlot* StripSlot = RowBox->AddChildToVerticalBox(Strip))
	{
		StripSlot->SetPadding(FMargin(6.f, 10.f, 6.f, 0.f));
	}
	UTextBlock* Label = MakeText(13, WDUIStyle::DimText);
	Label->SetText(LOCTEXT("RoundsLabel", "ROUNDS"));
	WDUIStyle::AddColumn(*WidgetTree, Strip, Label, 100.f);

	for (const FWDRoundRecord& Record : History)
	{
		FText Mark;
		switch (Record.Reason)
		{
		case EWDRoundEndReason::Eliminated:
			Mark = LOCTEXT("RoundMarkEliminated", "K");
			break;
		case EWDRoundEndReason::TimeUp:
			Mark = LOCTEXT("RoundMarkTimeUp", "T");
			break;
		case EWDRoundEndReason::Detonated:
			Mark = LOCTEXT("RoundMarkDetonated", "B");
			break;
		case EWDRoundEndReason::Defused:
			Mark = LOCTEXT("RoundMarkDefused", "D");
			break;
		default:
			break;
		}
		const FLinearColor Color = WDUIStyle::GetTeamColor(Record.Winner, LocalTeam);
		UBorder* Cell = WDUIStyle::MakePanel(*WidgetTree, FLinearColor(Color.R, Color.G, Color.B, 0.6f), 0.f);
		UTextBlock* MarkText = MakeText(12, WDUIStyle::Text);
		MarkText->SetText(Mark);
		Cell->SetContent(MarkText);
		Cell->SetHorizontalAlignment(HAlign_Center);
		Cell->SetVerticalAlignment(VAlign_Center);
		if (UHorizontalBoxSlot* CellSlot = Strip->AddChildToHorizontalBox(WDHUD::MakeSizeBox(*WidgetTree, Cell, 24.f, 24.f)))
		{
			CellSlot->SetPadding(FMargin(0.f, 0.f, 3.f, 0.f));
		}
	}
}

void UWDScoreboardWidget::AddRow(const FScoreRow& Columns, const FLinearColor& Color, const FLinearColor& Background)
{
	UBorder* Row = WDUIStyle::MakePanel(*WidgetTree, Background, 0.f);
	Row->SetPadding(FMargin(6.f, 4.f));
	UHorizontalBox* Line = WidgetTree->ConstructWidget<UHorizontalBox>();
	Row->SetContent(Line);

	const auto AddFixed = [this, Line](const FText& Value, int32 FontSize, const FLinearColor& ColumnColor, float Width)
	{
		UTextBlock* ColumnText = MakeText(FontSize, ColumnColor);
		ColumnText->SetText(Value);
		WDUIStyle::AddColumn(*WidgetTree, Line, ColumnText, Width);
	};
	AddFixed(Columns.Level, 14, WDUIStyle::DimText, 40.f);
	AddFixed(Columns.Agent, 14, WDUIStyle::DimText, 110.f);

	UTextBlock* NameText = MakeText(16, Color);
	NameText->SetText(Columns.Name);
	if (UHorizontalBoxSlot* NameSlot = Line->AddChildToHorizontalBox(NameText))
	{
		NameSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	}
	AddFixed(Columns.Ultimate, 14, Color, 70.f);
	AddFixed(Columns.Credits, 14, Color, 90.f);
	AddFixed(Columns.Kills, 16, Color, 55.f);
	AddFixed(Columns.Deaths, 16, Color, 55.f);
	AddFixed(Columns.Assists, 16, Color, 55.f);

	RowBox->AddChildToVerticalBox(Row);
}

// --- World markers ---

void UWDWorldMarkersWidget::NativeConstruct()
{
	Super::NativeConstruct();
	UpdateVisibility();
}

void UWDWorldMarkersWidget::BindController(AWDPlayerController& Controller)
{
	Controller.GetPingComponent()->OnPingsChanged.AddUObject(this, &ThisClass::HandlePingsChanged);
	UpdateVisibility();
}

void UWDWorldMarkersWidget::UnbindController(AWDPlayerController& Controller)
{
	Controller.GetPingComponent()->OnPingsChanged.RemoveAll(this);
}

void UWDWorldMarkersWidget::OnPlayerStateChanged(AWDPlayerState* OldPlayerState, AWDPlayerState* NewPlayerState)
{
	UpdateVisibility();
}

void UWDWorldMarkersWidget::OnLocalTeamChanged()
{
	UpdateVisibility();
}

void UWDWorldMarkersWidget::HandlePingsChanged()
{
	UpdateVisibility();
}

void UWDWorldMarkersWidget::UpdateVisibility()
{
	const UWDPingComponent* Pings = WDHUD::GetPings(GetOwningPlayer());
	const bool bAnyPing = Pings && !Pings->GetPings().IsEmpty();
	const bool bOnTeam = GetLocalTeam() != INDEX_NONE;
	SetVisibility(bAnyPing || bOnTeam ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed);
}

void UWDWorldMarkersWidget::PaintTeammates(const APlayerController& Controller, const FVector& ViewLocation, const FRotator& ViewRotation,
	const FGeometry& Geometry, FSlateWindowElementList& OutDrawElements, int32 LayerId) const
{
	const AWDGameState* WDGameState = GetWDGameState();
	const int32 LocalTeam = GetLocalTeam();
	if (!WDGameState || LocalTeam == INDEX_NONE)
	{
		return;
	}
	// Not the one the camera is in: the player's own soldier, or the teammate they watch
	const AActor* Viewed = Controller.GetViewTarget();
	const FSlateFontInfo Font = FCoreStyle::GetDefaultFontStyle(TEXT("Regular"), 11);
	constexpr float Radius = 5.f;
	for (const APlayerState* Other : WDGameState->PlayerArray)
	{
		const AWDPlayerState* OtherState = Cast<AWDPlayerState>(Other);
		const AWDCharacter* Teammate = OtherState ? Cast<AWDCharacter>(OtherState->GetPawn()) : nullptr;
		if (!Teammate || Teammate->IsDead() || OtherState->GetTeamIndex() != LocalTeam || Teammate == Viewed || Teammate == Controller.GetPawn())
		{
			continue;
		}
		const FVector Head = Teammate->GetActorLocation() + FVector(0.f, 0.f, Teammate->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + 25.f);
		FVector2D Projected;
		if (ViewRotation.UnrotateVector(Head - ViewLocation).X <= 0.0
			|| !UWidgetLayoutLibrary::ProjectWorldLocationToWidgetPosition(&Controller, Head, Projected, false))
		{
			continue;
		}
		const FVector2f Point(Projected);
		WDUIStyle::DrawDiamond(OutDrawElements, LayerId, Geometry, Point, Radius, WDUIStyle::Friendly);
		const FText Name = FText::AsCultureInvariant(OtherState->GetPlayerName());
		const float NameHeight = static_cast<float>(FSlateApplication::Get().GetRenderer()->GetFontMeasureService()->Measure(Name, Font).Y);
		WDUIStyle::DrawCenteredText(OutDrawElements, LayerId, Geometry, Name, 11, Point - FVector2f(0.f, Radius + 2.f + NameHeight), WDUIStyle::Friendly);
	}
}

int32 UWDWorldMarkersWidget::NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	LayerId = Super::NativePaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, LayerId, InWidgetStyle, bParentEnabled);

	const APlayerController* Controller = GetOwningPlayer();
	if (!Controller)
	{
		return LayerId;
	}
	FVector ViewLocation;
	FRotator ViewRotation;
	Controller->GetPlayerViewPoint(ViewLocation, ViewRotation);
	const FVector ViewDirection = ViewRotation.Vector();
	const FVector2f Size = AllottedGeometry.GetLocalSize();
	const APawn* Pawn = Controller->GetPawn();
	const FVector From = Pawn ? Pawn->GetActorLocation() : ViewLocation;

	PaintTeammates(*Controller, ViewLocation, ViewRotation, AllottedGeometry, OutDrawElements, LayerId);

	// The team's pings: who placed it above, what it marks and how far below, kept on screen at the edge
	if (const UWDPingComponent* Pings = WDHUD::GetPings(Controller))
	{
		const double Now = GetWorldTime();
		for (const UWDPingComponent::FShownPing& Shown : Pings->GetPings())
		{
			FVector MarkerLocation;
			if (!Shown.Ping.GetShownLocation(MarkerLocation))
			{
				continue;
			}

			constexpr float Radius = 10.f;
			FVector2f Center;
			FVector2f EdgeDirection;
			const bool bAtEdge = PlaceMarker(*Controller, ViewLocation, ViewRotation, MarkerLocation, Size, WDUIStyle::HUDMargin + Radius + 20.f, Center, EdgeDirection);
			const float Opacity = WDHUD::GetPingOpacity(Shown, Now);
			FLinearColor Color = WDUIStyle::GetPingColor(Shown.Ping, GetWDPlayerState());
			Color.A *= Opacity;
			WDUIStyle::DrawDiamond(OutDrawElements, LayerId, AllottedGeometry, Center, Radius, Color);
			if (bAtEdge)
			{
				DrawEdgeArrow(OutDrawElements, LayerId, AllottedGeometry, Center, Radius, EdgeDirection, Color);
			}

			if (const AWDPlayerState* Pinger = Shown.Ping.Pinger.Get())
			{
				const FText Name = FText::AsCultureInvariant(Pinger->GetPlayerName());
				const FSlateFontInfo Font = FCoreStyle::GetDefaultFontStyle(TEXT("Regular"), 11);
				const float NameHeight = static_cast<float>(FSlateApplication::Get().GetRenderer()->GetFontMeasureService()->Measure(Name, Font).Y);
				WDUIStyle::DrawCenteredText(OutDrawElements, LayerId + 1, AllottedGeometry, Name, 11, Center - FVector2f(0.f, Radius + 2.f + NameHeight), Color);
			}
			const FText Distance = WDUIStyle::FormatDistance(FMath::RoundToInt(FVector::Dist(From, MarkerLocation) / 100.f));
			const FText What = WDUIStyle::DescribePing(Shown.Ping.Kind);
			const FText Line = What.IsEmpty() ? Distance : FText::Format(LOCTEXT("PingLine", "{0} {1}"), What, Distance);
			FLinearColor LineColor = WDUIStyle::Text;
			LineColor.A *= Opacity;
			WDUIStyle::DrawCenteredText(OutDrawElements, LayerId + 1, AllottedGeometry, Line, 12, Center + FVector2f(0.f, Radius + 2.f), LineColor);
		}
	}
	return LayerId + 2;
}

bool UWDWorldMarkersWidget::PlaceMarker(const APlayerController& Controller, const FVector& ViewLocation, const FRotator& ViewRotation, const FVector& Location,
	const FVector2f& Size, float Inset, FVector2f& OutCenter, FVector2f& OutDirection)
{
	// Clear of the compass along the bottom
	constexpr float BottomReserve = 60.f;
	const FVector2f Min(Inset, Inset);
	const FVector2f Max = Size - FVector2f(Inset, Inset + BottomReserve);
	const FVector Local = ViewRotation.UnrotateVector(Location - ViewLocation);
	FVector2D Projected;
	if (Local.X > 0.0 && UWidgetLayoutLibrary::ProjectWorldLocationToWidgetPosition(&Controller, Location, Projected, false))
	{
		OutCenter = FVector2f(Projected);
		if (OutCenter.X >= Min.X && OutCenter.X <= Max.X && OutCenter.Y >= Min.Y && OutCenter.Y <= Max.Y)
		{
			OutDirection = FVector2f::ZeroVector;
			return false;
		}
	}

	// Out of view: the way to it across the screen (right and down). Behind goes to the bottom, toward the side to
	// turn to, so it never sits at the top looking like it is ahead
	OutDirection = Local.X > 0.0
		? FVector2f(static_cast<float>(Local.Y), static_cast<float>(-Local.Z)).GetSafeNormal()
		: FVector2f(static_cast<float>(Local.Y), static_cast<float>(-Local.X)).GetSafeNormal();
	if (OutDirection.IsNearlyZero())
	{
		OutDirection = FVector2f(0.f, 1.f);
	}
	// From the middle out to the inset edge
	const FVector2f HalfSpan = (Max - Min) * 0.5f;
	const float ToEdge = FMath::Min(
		FMath::Abs(OutDirection.X) > UE_KINDA_SMALL_NUMBER ? HalfSpan.X / FMath::Abs(OutDirection.X) : UE_BIG_NUMBER,
		FMath::Abs(OutDirection.Y) > UE_KINDA_SMALL_NUMBER ? HalfSpan.Y / FMath::Abs(OutDirection.Y) : UE_BIG_NUMBER);
	OutCenter = (Min + Max) * 0.5f + OutDirection * ToEdge;
	return true;
}

void UWDWorldMarkersWidget::DrawEdgeArrow(FSlateWindowElementList& OutDrawElements, int32 LayerId, const FGeometry& Geometry, const FVector2f& Center, float Radius,
	const FVector2f& Direction, const FLinearColor& Color)
{
	constexpr float Length = 10.f;
	const FVector2f Back = Center + Direction * (Radius + 6.f);
	const FVector2f Tip = Back + Direction * Length;
	const FVector2f Across(-Direction.Y, Direction.X);
	WDUIStyle::DrawLine(OutDrawElements, LayerId, Geometry, Back + Across * (Length * 0.7f), Tip, Color, 3.f);
	WDUIStyle::DrawLine(OutDrawElements, LayerId, Geometry, Back - Across * (Length * 0.7f), Tip, Color, 3.f);
}

// --- Minimap ---

namespace WDHUD
{
	/** The local player's living pawn and the yaw they look along, or false while there is none. */
	bool GetLivingView(const APlayerController* Controller, FVector& OutLocation, float& OutYaw)
	{
		const APawn* Pawn = Controller ? Controller->GetPawn() : nullptr;
		const AWDCharacter* Character = Cast<AWDCharacter>(Pawn);
		if (!Pawn || (Character && Character->IsDead()))
		{
			return false;
		}
		OutLocation = Pawn->GetActorLocation();
		OutYaw = static_cast<float>(Controller->GetControlRotation().Yaw);
		return true;
	}
}

void UWDMinimapWidget::NativeConstruct()
{
	Super::NativeConstruct();

	if (UWorld* World = GetWorld())
	{
		Image.Init(World);
	}
}

int32 UWDMinimapWidget::NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	using namespace WDUIStyle;
	LayerId = Super::NativePaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, LayerId, InWidgetStyle, bParentEnabled);

	const APlayerController* Controller = GetOwningPlayer();
	FVector Here;
	float YawDegrees;
	if (!WDHUD::GetLivingView(Controller, Here, YawDegrees))
	{
		return LayerId;
	}

	const FVector2f Origin(HUDMargin);
	const float Half = MinimapSize * 0.5f;
	const FVector2f Center = Origin + FVector2f(Half);
	const float Scale = Half / MinimapRange;
	const float Yaw = FMath::DegreesToRadians(YawDegrees);
	const float Cos = FMath::Cos(Yaw);
	const float Sin = FMath::Sin(Yaw);
	// The view points up: ahead goes up the minimap, right goes right
	const auto ToMinimap = [&Here, &Center, Scale, Cos, Sin](const FVector& Location)
	{
		const FVector Offset = Location - Here;
		const float Ahead = static_cast<float>(Offset.X * Cos + Offset.Y * Sin);
		const float Right = static_cast<float>(-Offset.X * Sin + Offset.Y * Cos);
		return Center + FVector2f(Right, -Ahead) * Scale;
	};
	const auto ClampInside = [&Origin, this](const FVector2f& Point, float Inset)
	{
		return FVector2f(FMath::Clamp(Point.X, Origin.X + Inset, Origin.X + MinimapSize - Inset), FMath::Clamp(Point.Y, Origin.Y + Inset, Origin.Y + MinimapSize - Inset));
	};

	OutDrawElements.PushClip(FSlateClippingZone(AllottedGeometry.ToPaintGeometry(FVector2f(MinimapSize), FSlateLayoutTransform(Origin))));

	// The ground, turned about the player
	DrawBox(OutDrawElements, LayerId, AllottedGeometry, Origin, FVector2f(MinimapSize), FLinearColor(0.12f, 0.14f, 0.11f, 0.85f));
	if (Image.Texture)
	{
		const float ImageSize = static_cast<float>(Image.Extent) * Scale;
		const FVector2f Pivot(Image.ToImage(Here));
		FSlateDrawElement::MakeBox(OutDrawElements, LayerId + 1,
			AllottedGeometry.ToPaintGeometry(FVector2f(ImageSize), FSlateLayoutTransform(Center - Pivot * ImageSize), FSlateRenderTransform(FQuat2f(-Yaw)), Pivot),
			&Image.Brush, ESlateDrawEffect::None, FLinearColor(1.f, 1.f, 1.f, 0.85f));
	}
	LayerId += 2;

	const AWDGameState* WDGameState = GetWDGameState();
	const int32 LocalTeam = GetLocalTeam();
	// The local team's living players
	const AWDPlayerState* LocalState = GetWDPlayerState();
	if (WDGameState && LocalTeam != INDEX_NONE)
	{
		for (const APlayerState* Other : WDGameState->PlayerArray)
		{
			const AWDPlayerState* OtherState = Cast<AWDPlayerState>(Other);
			const APawn* OtherPawn = OtherState ? OtherState->GetPawn() : nullptr;
			if (!OtherPawn || OtherState == LocalState || OtherState->GetTeamIndex() != LocalTeam)
			{
				continue;
			}
			const AWDCharacter* OtherCharacter = Cast<AWDCharacter>(OtherPawn);
			if (OtherCharacter && OtherCharacter->IsDead())
			{
				continue;
			}
			const FVector2f Point = ToMinimap(OtherPawn->GetActorLocation());
			DrawBox(OutDrawElements, LayerId, AllottedGeometry, Point - FVector2f(3.f), FVector2f(6.f), Friendly);
		}

		// Enemies a scan shows, at the edge when out of range
		for (TActorIterator<AWDCharacter> It(GetWorld()); It; ++It)
		{
			const AWDCharacter* Revealed = *It;
			const FGenericTeamId RevealedTeam = Revealed->GetGenericTeamId();
			if (RevealedTeam != FGenericTeamId::NoTeam && RevealedTeam.GetId() != LocalTeam && Revealed->IsRevealed())
			{
				DrawDiamond(OutDrawElements, LayerId, AllottedGeometry, ClampInside(ToMinimap(Revealed->GetActorLocation()), 6.f), 4.f, GetEnemyColor());
			}
		}
	}

	// The bomb: attackers follow it wherever it is, and everyone knows where it is planted
	const AWDBomb* Bomb = WDGameState ? WDGameState->GetBomb() : nullptr;
	if (Bomb)
	{
		const bool bAttacker = WDGameState->IsAttacking(LocalTeam);
		const AWDCharacter* Carrier = Bomb->GetCarrier();
		const FVector BombLocation = Carrier ? Carrier->GetActorLocation() : Bomb->GetActorLocation();
		const FVector2f Point = ClampInside(ToMinimap(BombLocation), 7.f);
		switch (Bomb->GetState())
		{
		case EWDBombState::Carried:
			// A ring round the carrier's mark; the local player is the arrow in the middle
			if (bAttacker && (!Carrier || Carrier->GetPlayerState() != LocalState))
			{
				DrawCircle(OutDrawElements, LayerId, AllottedGeometry, Point, 6.f, BombMark, 2.f, 12);
			}
			break;
		case EWDBombState::Dropped:
			if (bAttacker)
			{
				DrawBox(OutDrawElements, LayerId, AllottedGeometry, Point - FVector2f(4.f), FVector2f(8.f), BombMark);
			}
			break;
		case EWDBombState::Planted:
			DrawDiamond(OutDrawElements, LayerId, AllottedGeometry, Point, 7.f, BombMark);
			break;
		default:
			break;
		}
	}

	// The team's pings, kept at the edge when out of range
	if (const UWDPingComponent* Pings = WDHUD::GetPings(Controller))
	{
		const double Now = GetWorldTime();
		for (const UWDPingComponent::FShownPing& Shown : Pings->GetPings())
		{
			FVector PingLocation;
			if (Shown.Ping.GetShownLocation(PingLocation))
			{
				FLinearColor Color = GetPingColor(Shown.Ping, LocalState);
				Color.A *= WDHUD::GetPingOpacity(Shown, Now);
				DrawDiamond(OutDrawElements, LayerId, AllottedGeometry, ClampInside(ToMinimap(PingLocation), 6.f), 5.f, Color);
			}
		}
	}
	LayerId += 2;

	// North, on a circle near the edge
	const FVector2f North = Center + FVector2f(-Sin, -Cos) * (Half - 12.f);
	DrawCenteredText(OutDrawElements, LayerId, AllottedGeometry, GetCompassDirection(0), 12, North - FVector2f(0.f, 9.f), Warning);

	// The player, pointing up
	const FVector2f Tip = Center + FVector2f(0.f, -9.f);
	FSlateDrawElement::MakeLines(OutDrawElements, LayerId, AllottedGeometry.ToPaintGeometry(),
		TArray<FVector2f>{ Tip, Center + FVector2f(-6.f, 6.f), Center + FVector2f(6.f, 6.f), Tip }, ESlateDrawEffect::None, FLinearColor::White, true, 2.f);

	OutDrawElements.PopClip();

	const FLinearColor Frame(1.f, 1.f, 1.f, 0.3f);
	const FVector2f Corners[] = { Origin, Origin + FVector2f(MinimapSize, 0.f), Origin + FVector2f(MinimapSize), Origin + FVector2f(0.f, MinimapSize) };
	for (int32 Corner = 0; Corner < 4; ++Corner)
	{
		DrawLine(OutDrawElements, LayerId, AllottedGeometry, Corners[Corner], Corners[(Corner + 1) % 4], Frame, 1.f);
	}

	// Where the player is
	if (const FWDMapCallout* Callout = FWDMapCallout::Find(Image.Callouts, Here))
	{
		DrawCenteredText(OutDrawElements, LayerId, AllottedGeometry, Callout->Name, 13, FVector2f(Center.X, Origin.Y + MinimapSize + 4.f), Text);
	}
	return LayerId + 1;
}

// --- Compass ---

int32 UWDCompassWidget::NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	using namespace WDUIStyle;
	LayerId = Super::NativePaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, LayerId, InWidgetStyle, bParentEnabled);

	FVector Here;
	float Yaw;
	if (!WDHUD::GetLivingView(GetOwningPlayer(), Here, Yaw))
	{
		return LayerId;
	}

	// Yaw 0 looks along +X, which the map puts at the top: north
	const float Heading = FMath::Fmod(Yaw + 360.f, 360.f);
	const FVector2f Size = AllottedGeometry.GetLocalSize();
	const FVector2f Origin((Size.X - CompassWidth) * 0.5f, Size.Y - HUDMargin - CompassHeight);
	const float MiddleX = Size.X * 0.5f;
	const float HalfSpan = CompassSpan * 0.5f;
	const float PixelsPerDegree = CompassWidth / CompassSpan;

	DrawBox(OutDrawElements, LayerId, AllottedGeometry, Origin, FVector2f(CompassWidth, CompassHeight), HUDPanel);
	++LayerId;

	// A tick every 15 degrees: the eight directions named, the rest numbered, fading towards the ends
	constexpr int32 Step = 15;
	for (int32 Degrees = FMath::CeilToInt((Heading - HalfSpan) / Step) * Step; Degrees <= Heading + HalfSpan; Degrees += Step)
	{
		const float Delta = Degrees - Heading;
		const float X = MiddleX + Delta * PixelsPerDegree;
		if (X < Origin.X + 6.f || X > Origin.X + CompassWidth - 6.f)
		{
			continue;
		}
		const float Fade = 1.f - 0.8f * FMath::Square(Delta / HalfSpan);
		const int32 Bearing = (Degrees % 360 + 360) % 360;
		const bool bNamed = Bearing % 45 == 0;
		FLinearColor Color = Bearing == 0 ? Warning : (bNamed ? Text : DimText);
		Color.A *= Fade;
		DrawLine(OutDrawElements, LayerId, AllottedGeometry, FVector2f(X, Origin.Y + 2.f), FVector2f(X, Origin.Y + (bNamed ? 10.f : 6.f)), Color, bNamed ? 2.f : 1.f);
		const FText Label = bNamed ? GetCompassDirection(Bearing / 45) : FText::AsNumber(Bearing);
		DrawCenteredText(OutDrawElements, LayerId, AllottedGeometry, Label, bNamed ? 13 : 9, FVector2f(X, Origin.Y + (bNamed ? 11.f : 12.f)), Color);
	}

	// The team's pings along the bottom of the strip, held to the ends when behind
	if (const UWDPingComponent* Pings = WDHUD::GetPings(GetOwningPlayer()))
	{
		const double Now = GetWorldTime();
		for (const UWDPingComponent::FShownPing& Shown : Pings->GetPings())
		{
			FVector PingLocation;
			if (!Shown.Ping.GetShownLocation(PingLocation))
			{
				continue;
			}
			const FVector ToPing = PingLocation - Here;
			const float Bearing = FMath::RadiansToDegrees(FMath::Atan2(static_cast<float>(ToPing.Y), static_cast<float>(ToPing.X)));
			const float Delta = FMath::Clamp(FMath::FindDeltaAngleDegrees(Heading, Bearing), -HalfSpan, HalfSpan);
			const float X = FMath::Clamp(MiddleX + Delta * PixelsPerDegree, Origin.X + 6.f, Origin.X + CompassWidth - 6.f);
			FLinearColor Color = GetPingColor(Shown.Ping, GetWDPlayerState());
			Color.A *= WDHUD::GetPingOpacity(Shown, Now);
			DrawDiamond(OutDrawElements, LayerId, AllottedGeometry, FVector2f(X, Origin.Y + CompassHeight - 6.f), 4.f, Color);
		}
	}
	LayerId += 2;

	// Where the view points, and its bearing under the strip
	DrawLine(OutDrawElements, LayerId, AllottedGeometry, FVector2f(MiddleX, Origin.Y), FVector2f(MiddleX, Origin.Y + CompassHeight), FLinearColor::White, 2.f);
	DrawCenteredText(OutDrawElements, LayerId, AllottedGeometry, FText::AsCultureInvariant(FString::Printf(TEXT("%03d"), FMath::RoundToInt(Heading) % 360)), 12,
		FVector2f(MiddleX, Origin.Y + CompassHeight + 2.f), Text);
	return LayerId + 1;
}

void UWDSpectateWidget::BuildDefaultLayout(UCanvasPanel& Root)
{
	using namespace WDUIStyle;

	UVerticalBox* Top = WidgetTree->ConstructWidget<UVerticalBox>();
	AddToCanvas(Root, Top, FVector2D(0.5f, 0.1f), FVector2D(0.5f, 0.f), FVector2D::ZeroVector);
	TitleText = MakeText(12, DimText);
	TitleText->SetText(LOCTEXT("Spectating", "WATCHING"));
	if (UVerticalBoxSlot* TitleSlot = Top->AddChildToVerticalBox(TitleText))
	{
		TitleSlot->SetHorizontalAlignment(HAlign_Center);
	}
	NameText = MakeText(24, Friendly);
	if (UVerticalBoxSlot* NameSlot = Top->AddChildToVerticalBox(NameText))
	{
		NameSlot->SetHorizontalAlignment(HAlign_Center);
	}

	UVerticalBox* Bottom = WidgetTree->ConstructWidget<UVerticalBox>();
	AddToCanvas(Root, Bottom, FVector2D(0.5f, 0.86f), FVector2D(0.5f, 0.f), FVector2D::ZeroVector);
	StatusText = MakeText(18, Warning);
	if (UVerticalBoxSlot* StatusSlot = Bottom->AddChildToVerticalBox(StatusText))
	{
		StatusSlot->SetHorizontalAlignment(HAlign_Center);
	}
	HintText = MakeText(14, DimText);
	if (UVerticalBoxSlot* HintSlot = Bottom->AddChildToVerticalBox(HintText))
	{
		HintSlot->SetHorizontalAlignment(HAlign_Center);
		HintSlot->SetPadding(FMargin(0.f, 6.f, 0.f, 0.f));
	}

	SetVisibility(ESlateVisibility::Collapsed);
}

void UWDSpectateWidget::NativeDestruct()
{
	StopTimer(CountdownTimer);
	Super::NativeDestruct();
}

void UWDSpectateWidget::BindController(AWDPlayerController& Controller)
{
	Controller.OnSpectateChanged.AddUObject(this, &ThisClass::Refresh);
	// The hint names the keys
	Controller.OnKeyBindingsChanged.AddUObject(this, &ThisClass::Refresh);
	Refresh();
}

void UWDSpectateWidget::UnbindController(AWDPlayerController& Controller)
{
	Controller.OnSpectateChanged.RemoveAll(this);
	Controller.OnKeyBindingsChanged.RemoveAll(this);
}

void UWDSpectateWidget::OnGameStateChanged(AWDGameState* OldGameState, AWDGameState* NewGameState)
{
	if (OldGameState)
	{
		OldGameState->OnPhaseChanged.RemoveAll(this);
	}
	if (NewGameState)
	{
		NewGameState->OnPhaseChanged.AddUObject(this, &ThisClass::HandlePhaseChanged);
	}
	Refresh();
}

void UWDSpectateWidget::OnCharacterChanged(AWDCharacter* OldCharacter, AWDCharacter* NewCharacter)
{
	if (OldCharacter)
	{
		OldCharacter->OnDied.RemoveAll(this);
	}
	if (NewCharacter)
	{
		NewCharacter->OnDied.AddUObject(this, &ThisClass::HandleCharacterDied);
	}
	Refresh();
}

void UWDSpectateWidget::OnScoreboardShownChanged()
{
	Refresh();
}

void UWDSpectateWidget::HandleCharacterDied(AWDCharacter* DeadCharacter)
{
	Refresh();
}

void UWDSpectateWidget::HandlePhaseChanged(AWDGameState* ChangedGameState)
{
	Refresh();
}

void UWDSpectateWidget::Refresh()
{
	const AWDCharacter* Character = GetCharacter();
	const bool bDead = Character && Character->IsDead() && !IsScoreboardShown();
	SetVisibility(bDead ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed);
	if (!bDead)
	{
		StopTimer(CountdownTimer);
		return;
	}

	const AWDPlayerController* Controller = GetWDController();
	const AWDPlayerState* Watched = Controller ? Controller->GetSpectatedPlayer() : nullptr;
	SetVisible(TitleText, Watched != nullptr);
	SetVisible(NameText, Watched != nullptr);
	if (Watched)
	{
		SetTextIfChanged(NameText, FText::FromString(Watched->GetPlayerName()));
	}

	// Out until the next round; its countdown runs once this one is decided
	const AWDGameState* WDGameState = GetWDGameState();
	const bool bRoundOver = WDGameState && WDGameState->GetRound().Phase == EWDRoundPhase::RoundEnd;
	const float TimeLeft = WDGameState ? WDGameState->GetPhaseTimeRemaining() : -1.f;
	if (bRoundOver && TimeLeft >= 0.f)
	{
		SetTextIfChanged(StatusText, FText::Format(LOCTEXT("SpectateNextRound", "Next round in {0}"), FText::AsNumber(FMath::CeilToInt(TimeLeft))));
		StartTimer(CountdownTimer, this, &ThisClass::Refresh, CountdownInterval);
	}
	else
	{
		SetTextIfChanged(StatusText, LOCTEXT("SpectateOut", "Out until the next round"));
		StopTimer(CountdownTimer);
	}
	SetTextIfChanged(HintText, MakeHint());
}

FText UWDSpectateWidget::MakeHint() const
{
	const AWDPlayerController* Controller = GetWDController();
	const AWDCharacter* Character = GetCharacter();
	const UWDCharacterInputConfig* CharacterConfig = Character ? Character->GetInputConfig() : nullptr;
	const UWDPlayerInputConfig* PlayerConfig = Controller ? Controller->GetInputConfig() : nullptr;
	const FText NextKey = WDInput::GetMappedKeyName(Controller, CharacterConfig ? CharacterConfig->FireAction.Get() : nullptr, LOCTEXT("DefaultFireKey", "Left Mouse Button"));
	const FText PreviousKey = WDInput::GetMappedKeyName(Controller, CharacterConfig ? CharacterConfig->AimAction.Get() : nullptr, LOCTEXT("DefaultAimKey", "Right Mouse Button"));
	const FText MapKey = WDInput::GetMappedKeyName(Controller, PlayerConfig ? PlayerConfig->MapAction.Get() : nullptr, LOCTEXT("DefaultMapKey", "M"));
	return FText::Format(LOCTEXT("SpectateHint", "[{0}] / [{1}]  Switch teammate      [{2}]  Map"), NextKey, PreviousKey, MapKey);
}

// ---- Bomb

namespace WDHUD
{
	// The plant and defuse bars fill over seconds; this keeps them smooth
	constexpr float BombProgressInterval = 0.05f;
}

void UWDBombWidget::BuildDefaultLayout(UCanvasPanel& Root)
{
	using namespace WDUIStyle;

	UVerticalBox* Column = WidgetTree->ConstructWidget<UVerticalBox>();
	AddToCanvas(Root, Column, FVector2D(0.5f, 0.68f), FVector2D(0.5f, 0.f), FVector2D::ZeroVector);

	UBorder* Action = MakePanel(*WidgetTree, HUDPanel, 0.f);
	Action->SetPadding(FMargin(12.f, 6.f));
	UVerticalBox* ActionColumn = WidgetTree->ConstructWidget<UVerticalBox>();
	Action->SetContent(ActionColumn);
	ActionText = MakeText(16, Warning);
	if (UVerticalBoxSlot* LabelSlot = ActionColumn->AddChildToVerticalBox(ActionText))
	{
		LabelSlot->SetHorizontalAlignment(HAlign_Center);
		LabelSlot->SetPadding(FMargin(0.f, 0.f, 0.f, 4.f));
	}
	USizeBox* BarSize = WidgetTree->ConstructWidget<USizeBox>();
	BarSize->SetWidthOverride(280.f);
	BarSize->SetHeightOverride(8.f);
	ActionBar = MakeBar(Warning);
	BarSize->SetContent(ActionBar);
	ActionColumn->AddChildToVerticalBox(BarSize);
	ActionPanel = Action;
	if (UVerticalBoxSlot* ActionSlot = Column->AddChildToVerticalBox(Action))
	{
		ActionSlot->SetHorizontalAlignment(HAlign_Center);
		ActionSlot->SetPadding(FMargin(0.f, 0.f, 0.f, 6.f));
	}

	HintText = MakeText(14, Text);
	if (UVerticalBoxSlot* HintSlot = Column->AddChildToVerticalBox(HintText))
	{
		HintSlot->SetHorizontalAlignment(HAlign_Center);
	}
	SetVisible(ActionPanel, false);
	SetVisible(HintText, false);
}

void UWDBombWidget::NativeDestruct()
{
	StopTimer(ProgressTimer);
	Super::NativeDestruct();
}

void UWDBombWidget::OnGameStateChanged(AWDGameState* OldGameState, AWDGameState* NewGameState)
{
	if (OldGameState)
	{
		OldGameState->OnBombChanged.RemoveAll(this);
		OldGameState->OnPhaseChanged.RemoveAll(this);
	}
	if (NewGameState)
	{
		NewGameState->OnBombChanged.AddUObject(this, &ThisClass::HandleGameStateEvent);
		NewGameState->OnPhaseChanged.AddUObject(this, &ThisClass::HandleGameStateEvent);
	}
	Refresh();
}

void UWDBombWidget::OnCharacterChanged(AWDCharacter* OldCharacter, AWDCharacter* NewCharacter)
{
	if (OldCharacter)
	{
		OldCharacter->OnDied.RemoveAll(this);
	}
	if (NewCharacter)
	{
		NewCharacter->OnDied.AddUObject(this, &ThisClass::HandleCharacterDied);
	}
	Refresh();
}

void UWDBombWidget::OnLocalTeamChanged()
{
	Refresh();
}

void UWDBombWidget::HandleGameStateEvent(AWDGameState* ChangedGameState)
{
	Refresh();
}

void UWDBombWidget::HandleCharacterDied(AWDCharacter* DeadCharacter)
{
	Refresh();
}

void UWDBombWidget::Refresh()
{
	const AWDGameState* WDGameState = GetWDGameState();
	const AWDBomb* Bomb = WDGameState ? WDGameState->GetBomb() : nullptr;
	const AWDCharacter* Character = GetCharacter();
	const bool bActing = Bomb && Character && !Character->IsDead() && Bomb->GetActionCharacter() == Character;

	SetVisible(ActionPanel, bActing);
	if (bActing)
	{
		SetTextIfChanged(ActionText, Bomb->GetState() == EWDBombState::Planted ? LOCTEXT("BombDefusing", "DEFUSING") : LOCTEXT("BombPlanting", "PLANTING"));
		RefreshProgress();
		StartTimer(ProgressTimer, this, &ThisClass::RefreshProgress, WDHUD::BombProgressInterval);
	}
	else
	{
		StopTimer(ProgressTimer);
	}

	const FText Hint = bActing ? FText::GetEmpty() : MakeHint();
	SetTextIfChanged(HintText, Hint);
	SetVisible(HintText, !Hint.IsEmpty());
}

void UWDBombWidget::RefreshProgress()
{
	const AWDGameState* WDGameState = GetWDGameState();
	const AWDBomb* Bomb = WDGameState ? WDGameState->GetBomb() : nullptr;
	if (ActionBar && Bomb)
	{
		ActionBar->SetPercent(Bomb->GetActionProgress());
	}
}

FText UWDBombWidget::MakeHint() const
{
	const AWDGameState* WDGameState = GetWDGameState();
	const AWDBomb* Bomb = WDGameState ? WDGameState->GetBomb() : nullptr;
	const AWDCharacter* Character = GetCharacter();
	const EWDRoundPhase Phase = WDGameState ? WDGameState->GetRound().Phase : EWDRoundPhase::None;
	if (!Bomb || !Character || Character->IsDead() || !WDGameState->IsMatchInProgress() || (Phase != EWDRoundPhase::Buy && Phase != EWDRoundPhase::Combat))
	{
		return FText::GetEmpty();
	}

	const AWDPlayerController* Controller = GetWDController();
	const UWDPlayerInputConfig* PlayerConfig = Controller ? Controller->GetInputConfig() : nullptr;
	const FText UseKey = WDInput::GetMappedKeyName(Controller, PlayerConfig ? PlayerConfig->InteractAction.Get() : nullptr, LOCTEXT("DefaultUseKey", "F"));
	const bool bAttacker = WDGameState->IsAttacking(GetLocalTeam());
	const FText SiteName = Bomb->GetSite() ? Bomb->GetSite()->SiteName : FText::GetEmpty();
	switch (Bomb->GetState())
	{
	case EWDBombState::Carried:
	{
		if (Bomb->GetCarrier() != Character)
		{
			return FText::GetEmpty();
		}
		const UWDCharacterInputConfig* CharacterConfig = Character->GetInputConfig();
		const UInputAction* BombAction = PlayerConfig && PlayerConfig->SlotActions.IsValidIndex(static_cast<int32>(EWDWeaponSlot::Bomb))
			? PlayerConfig->SlotActions[static_cast<int32>(EWDWeaponSlot::Bomb)].Get() : nullptr;
		const FText BombKey = WDInput::GetMappedKeyName(Controller, BombAction, FText::AsCultureInvariant(TEXT("4")));
		const FText FireKey = WDInput::GetMappedKeyName(Controller, CharacterConfig ? CharacterConfig->FireAction.Get() : nullptr, LOCTEXT("DefaultFireKey", "Left Mouse Button"));
		return FText::Format(LOCTEXT("BombCarriedHint", "You carry the bomb: take it out with [{0}] and hold [{1}] inside a bomb site to plant it"), BombKey, FireKey);
	}
	case EWDBombState::Dropped:
		return bAttacker ? LOCTEXT("BombDroppedHint", "The bomb was dropped: walk over it to pick it up") : FText::GetEmpty();
	case EWDBombState::Planted:
		return bAttacker ? FText::Format(LOCTEXT("BombPlantedAttackHint", "Bomb planted at {0}: hold the site until it goes off"), SiteName)
			: FText::Format(LOCTEXT("BombPlantedDefendHint", "Bomb planted at {0}: hold [{1}] next to it to defuse"), SiteName, UseKey);
	default:
		return FText::GetEmpty();
	}
}

// ---- Notice

void UWDNoticeWidget::BuildDefaultLayout(UCanvasPanel& Root)
{
	using namespace WDUIStyle;

	NoticeText = MakeText(18, Warning);
	NoticeText->SetJustification(ETextJustify::Center);
	NoticeText->SetVisibility(ESlateVisibility::Collapsed);
	AddToCanvas(Root, NoticeText, FVector2D(0.5f, 0.32f), FVector2D(0.5f, 0.f), FVector2D::ZeroVector);
}

void UWDNoticeWidget::NativeDestruct()
{
	StopTimer(HideTimer);
	Super::NativeDestruct();
}

void UWDNoticeWidget::BindController(AWDPlayerController& Controller)
{
	Controller.OnNotice.AddUObject(this, &ThisClass::HandleNotice);
}

void UWDNoticeWidget::UnbindController(AWDPlayerController& Controller)
{
	Controller.OnNotice.RemoveAll(this);
	HideNotice();
}

void UWDNoticeWidget::HandleNotice(const FText& Message)
{
	if (!NoticeText)
	{
		return;
	}
	NoticeText->SetText(Message);
	NoticeText->SetVisibility(ESlateVisibility::HitTestInvisible);
	// A new message restarts the time
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().SetTimer(HideTimer, this, &ThisClass::HideNotice, NoticeDuration, false);
	}
}

void UWDNoticeWidget::HideNotice()
{
	StopTimer(HideTimer);
	if (NoticeText)
	{
		NoticeText->SetVisibility(ESlateVisibility::Collapsed);
	}
}

#undef LOCTEXT_NAMESPACE
