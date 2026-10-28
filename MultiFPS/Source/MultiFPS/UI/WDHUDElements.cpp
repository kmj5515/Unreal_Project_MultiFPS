// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/WDHUDElements.h"
#include "AbilitySystem/WDAttributeSet.h"
#include "AbilitySystemComponent.h"
#include "Blueprint/WidgetLayoutLibrary.h"
#include "Blueprint/WidgetTree.h"
#include "Camera/PlayerCameraManager.h"
#include "Character/WDCharacter.h"
#include "Character/WDDownedRegistry.h"
#include "Character/WDFirstPersonAnimComponent.h"
#include "Comms/WDChatComponent.h"
#include "Comms/WDPingComponent.h"
#include "Components/Border.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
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
#include "Framework/Application/SlateApplication.h"
#include "Game/WDControlZone.h"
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
#include "Squad/WDSquadComponent.h"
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

	double GetServerTime(const UWorld* World)
	{
		const AGameStateBase* GameState = World ? World->GetGameState() : nullptr;
		return GameState ? GameState->GetServerWorldTimeSeconds() : (World ? World->GetTimeSeconds() : 0.0);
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

	HealthText = MakeText(26, Health);
	HealthText->SetJustification(ETextJustify::Right);
	if (UHorizontalBoxSlot* NumberSlot = VitalsRow->AddChildToHorizontalBox(WDHUD::MakeSizeBox(*WidgetTree, HealthText, 70.f, 0.f)))
	{
		NumberSlot->SetVerticalAlignment(VAlign_Center);
	}

	UVerticalBox* Bars = WidgetTree->ConstructWidget<UVerticalBox>();
	HealthBar = MakeBar(Health);
	Bars->AddChildToVerticalBox(WDHUD::MakeSizeBox(*WidgetTree, HealthBar, 320.f, 14.f));
	StaminaBar = MakeBar(Stamina);
	if (UVerticalBoxSlot* StaminaSlot = Bars->AddChildToVerticalBox(WDHUD::MakeSizeBox(*WidgetTree, StaminaBar, 320.f, 6.f)))
	{
		StaminaSlot->SetPadding(FMargin(0.f, 5.f, 0.f, 0.f));
	}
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
	Controller.OnLoadoutCharged.AddUObject(this, &ThisClass::HandleLoadoutCharged);
}

void UWDVitalsWidget::UnbindController(AWDPlayerController& Controller)
{
	Controller.OnRewardReceived.RemoveAll(this);
	Controller.OnLoadoutCharged.RemoveAll(this);
	StopTimer(RewardTimer);
}

void UWDVitalsWidget::OnPlayerStateChanged(AWDPlayerState* OldPlayerState, AWDPlayerState* NewPlayerState)
{
	const FGameplayAttribute Attributes[] =
	{
		UWDAttributeSet::GetHealthAttribute(), UWDAttributeSet::GetMaxHealthAttribute(),
		UWDAttributeSet::GetStaminaAttribute(), UWDAttributeSet::GetMaxStaminaAttribute(),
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
	const float StaminaFraction = AttributeSet->GetMaxStamina() > 0.f ? FMath::Clamp(AttributeSet->GetStamina() / AttributeSet->GetMaxStamina(), 0.f, 1.f) : 0.f;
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
	if (StaminaBar)
	{
		StaminaBar->SetPercent(StaminaFraction);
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
		return !Existing.bNotice && Existing.Reason == Reason && Now - Existing.Time <= RewardLifetime;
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

void UWDVitalsWidget::HandleLoadoutCharged(int32 Price, bool bFellBack)
{
	FReward& Notice = Rewards.AddDefaulted_GetRef();
	Notice.bNotice = true;
	Notice.Time = GetWorldTime();
	Notice.Text = AddLine(bFellBack ? WDUIStyle::Bad : WDUIStyle::Money);
	if (UTextBlock* Line = Notice.Text.Get())
	{
		Line->SetText(bFellBack
			? LOCTEXT("LoadoutFellBack", "NOT ENOUGH MONEY  free weapons")
			: FText::Format(LOCTEXT("LoadoutCharged", "-{0}  LOADOUT"), FText::AsNumber(Price)));
	}

	UpdateRewards();
	StartTimer(RewardTimer, this, &ThisClass::UpdateRewards, WDHUD::FadeInterval);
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
	case EWDRewardReason::Revive: Label = LOCTEXT("RewardRevive", "REVIVE"); break;
	case EWDRewardReason::ZoneHold: Label = LOCTEXT("RewardZone", "ZONE"); break;
	case EWDRewardReason::VehicleDestroy: Label = LOCTEXT("RewardVehicle", "VEHICLE"); break;
	case EWDRewardReason::Transport: Label = LOCTEXT("RewardTransport", "TRANSPORT"); break;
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
		OldCharacter->OnDownedStateChanged.RemoveAll(this);
		OldCharacter->OnDied.RemoveAll(this);
		OldCharacter->GetEquipment()->OnWeaponChanged.RemoveAll(this);
	}
	if (NewCharacter)
	{
		NewCharacter->OnDownedStateChanged.AddUObject(this, &ThisClass::HandleCharacterStateChanged);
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
	const bool bShow = Character && Character->IsUp() && Weapon;
	SetVisible(WeaponPanel, bShow);
	if (!bShow)
	{
		return;
	}

	SetTextIfChanged(WeaponNameText, Weapon->DisplayName);
	SetVisible(AmmoText, Weapon->bUsesAmmo);
	SetVisible(ReserveText, Weapon->bUsesAmmo);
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
		OldCharacter->OnDownedStateChanged.RemoveAll(this);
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
		NewCharacter->OnDownedStateChanged.AddUObject(this, &ThisClass::HandleCharacterStateChanged);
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
	bShowCrosshair = Character && Character->IsUp() && Weapon && !IsScoreboardShown();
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
	bDot = Weapon->SpreadAngle <= 0.f || Weapon->Slot == EWDWeaponSlot::Throwable || Weapon->Slot == EWDWeaponSlot::Melee;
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

	UBorder* Zone = MakePanel(*WidgetTree, HUDPanel, 0.f);
	Zone->SetPadding(FMargin(10.f, 4.f));
	UHorizontalBox* ZoneLine = WidgetTree->ConstructWidget<UHorizontalBox>();
	ZoneStatusText = MakeText(14, Text);
	ZoneLine->AddChildToHorizontalBox(ZoneStatusText);
	ZoneMoveText = MakeText(14, DimText);
	ZoneLine->AddChildToHorizontalBox(ZoneMoveText);
	Zone->SetContent(ZoneLine);
	ZonePanel = Zone;
	if (UVerticalBoxSlot* ZoneSlot = Column->AddChildToVerticalBox(Zone))
	{
		ZoneSlot->SetHorizontalAlignment(HAlign_Center);
	}
}

void UWDMatchStatusWidget::NativeDestruct()
{
	StopTimer(ClockTimer);
	Super::NativeDestruct();
}

void UWDMatchStatusWidget::OnGameStateChanged(AWDGameState* OldGameState, AWDGameState* NewGameState)
{
	if (OldGameState)
	{
		OldGameState->OnScoresChanged.RemoveAll(this);
		OldGameState->OnZoneChanged.RemoveAll(this);
		OldGameState->OnPhaseChanged.RemoveAll(this);
	}
	if (NewGameState)
	{
		NewGameState->OnScoresChanged.AddUObject(this, &ThisClass::HandleScoresChanged);
		NewGameState->OnZoneChanged.AddUObject(this, &ThisClass::HandleZoneChanged);
		NewGameState->OnPhaseChanged.AddUObject(this, &ThisClass::HandlePhaseChanged);
	}

	SetVisibility(NewGameState ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed);
	BindZone(NewGameState ? NewGameState->GetActiveZone() : nullptr);
	RebuildTeams();
	RefreshClock();
}

void UWDMatchStatusWidget::OnPlayerStateChanged(AWDPlayerState* OldPlayerState, AWDPlayerState* NewPlayerState)
{
	OnLocalTeamChanged();
}

void UWDMatchStatusWidget::OnLocalTeamChanged()
{
	RebuildTeams();
	RefreshZone();
}

void UWDMatchStatusWidget::HandleScoresChanged(AWDGameState* ChangedGameState)
{
	RefreshScores();
}

void UWDMatchStatusWidget::HandleZoneChanged(AWDGameState* ChangedGameState)
{
	BindZone(ChangedGameState->GetActiveZone());
	RefreshClock();
}

void UWDMatchStatusWidget::HandlePhaseChanged(AWDGameState* ChangedGameState)
{
	RefreshClock();
	RefreshZone();
}

void UWDMatchStatusWidget::HandleOccupantsChanged(AWDControlZone* Zone)
{
	RefreshZone();
}

void UWDMatchStatusWidget::BindZone(AWDControlZone* NewZone)
{
	if (AWDControlZone* OldZone = BoundZone.Get())
	{
		OldZone->OnOccupantsChanged.Remove(OccupantsHandle);
	}
	OccupantsHandle.Reset();

	BoundZone = NewZone;
	if (NewZone)
	{
		OccupantsHandle = NewZone->OnOccupantsChanged.AddUObject(this, &ThisClass::HandleOccupantsChanged);
	}
	RefreshZone();
}

void UWDMatchStatusWidget::UpdateClock()
{
	RefreshClock();
	// The zone line counts down too, and shows the teams inside while the player is in it
	RefreshZone();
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
		Frame->SetContent(WDHUD::MakeSizeBox(*WidgetTree, Column, 134.f, 0.f));

		if (UHorizontalBoxSlot* PanelSlot = TeamBox->AddChildToHorizontalBox(Frame))
		{
			PanelSlot->SetPadding(FMargin(TeamCells.IsEmpty() ? 0.f : 6.f, 0.f, 0.f, 0.f));
		}
		TeamCells.Add({ Team, Frame, Name, Score, Bar });
	}
	RefreshScores();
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

void UWDMatchStatusWidget::RefreshZone()
{
	const AWDGameState* WDGameState = GetWDGameState();
	const AWDControlZone* Zone = BoundZone.Get();
	SetVisible(ZonePanel, WDGameState && Zone);
	if (!WDGameState || !Zone)
	{
		return;
	}

	const int32 LocalTeam = GetLocalTeam();
	FLinearColor StatusColor;
	TArray<FText> Parts;
	Parts.Add(FText::Format(LOCTEXT("ZoneStatus", "ZONE {0}  {1}"), Zone->ZoneName, WDUIStyle::DescribeZoneStatus(*Zone, LocalTeam, StatusColor)));

	// Inside the zone, show how many of each team are there
	const APawn* Pawn = GetOwningPlayerPawn();
	if (Pawn && Zone->IsInside(Pawn->GetActorLocation()))
	{
		for (const int32 Team : WDHUD::GetTeamDisplayOrder(*WDGameState, LocalTeam))
		{
			const int32 Count = Zone->GetTeamOccupants().IsValidIndex(Team) ? Zone->GetTeamOccupants()[Team] : 0;
			Parts.Add(FText::Format(LOCTEXT("ZoneOccupants", "{0} {1}"), AWDGameState::GetTeamName(Team), FText::AsNumber(Count)));
		}
	}
	SetTextIfChanged(ZoneStatusText, FText::Join(FText::AsCultureInvariant(TEXT("   ")), Parts));
	if (ZoneStatusText)
	{
		ZoneStatusText->SetColorAndOpacity(FSlateColor(StatusColor));
	}

	const float MoveTime = WDGameState->GetZoneMoveTimeRemaining();
	SetVisible(ZoneMoveText, MoveTime >= 0.f);
	if (MoveTime >= 0.f)
	{
		SetTextIfChanged(ZoneMoveText, FText::Format(LOCTEXT("ZoneMoves", "   moves in {0}"), WDHUD::FormatTime(MoveTime)));
	}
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
	}

	if (bInProgress)
	{
		StartTimer(ClockTimer, this, &ThisClass::UpdateClock, WDHUD::ClockInterval);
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
		}
		BoundGameState = Wanted;
		if (Wanted)
		{
			Wanted->OnPlayersChanged.AddUObject(this, &ThisClass::HandleGameStateChanged);
			Wanted->OnScoresChanged.AddUObject(this, &ThisClass::HandleGameStateChanged);
			Wanted->OnPhaseChanged.AddUObject(this, &ThisClass::HandleGameStateChanged);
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
	AddRow(LOCTEXT("LevelHeader", "LV"), LOCTEXT("PlayerHeader", "PLAYER"), LOCTEXT("KillsHeader", "K"), LOCTEXT("DeathsHeader", "D"), WDUIStyle::DimText, None);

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
		AddRow(FText::GetEmpty(), FText::Format(LOCTEXT("TeamRow", "{0}  {1}"), WDHUD::GetTeamName(Team), FText::AsNumber(WDGameState->GetTeamScore(Team))),
			FText::GetEmpty(), FText::GetEmpty(), Color, FLinearColor(Color.R, Color.G, Color.B, 0.2f));
		for (const AWDPlayerState* Player : Roster)
		{
			AddRow(FText::AsNumber(Player->GetPlayerLevel()), FText::FromString(Player->GetPlayerName()), FText::AsNumber(Player->GetKills()), FText::AsNumber(Player->GetDeaths()),
				WDUIStyle::Text, Player == LocalState ? FLinearColor(1.f, 1.f, 1.f, 0.12f) : None);
		}
	}
}

void UWDScoreboardWidget::AddRow(const FText& Level, const FText& Name, const FText& Kills, const FText& Deaths, const FLinearColor& Color, const FLinearColor& Background)
{
	UBorder* Row = WDUIStyle::MakePanel(*WidgetTree, Background, 0.f);
	Row->SetPadding(FMargin(6.f, 4.f));
	UHorizontalBox* Line = WidgetTree->ConstructWidget<UHorizontalBox>();
	Row->SetContent(Line);

	UTextBlock* LevelText = MakeText(14, WDUIStyle::DimText);
	LevelText->SetText(Level);
	WDUIStyle::AddColumn(*WidgetTree, Line, LevelText, 40.f);

	UTextBlock* NameText = MakeText(16, Color);
	NameText->SetText(Name);
	if (UHorizontalBoxSlot* NameSlot = Line->AddChildToHorizontalBox(NameText))
	{
		NameSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	}
	UTextBlock* KillsText = MakeText(16, Color);
	KillsText->SetText(Kills);
	WDUIStyle::AddColumn(*WidgetTree, Line, KillsText, 70.f);
	UTextBlock* DeathsText = MakeText(16, Color);
	DeathsText->SetText(Deaths);
	WDUIStyle::AddColumn(*WidgetTree, Line, DeathsText, 50.f);

	RowBox->AddChildToVerticalBox(Row);
}

// --- Downed ---

void UWDDownedWidget::BuildDefaultLayout(UCanvasPanel& Root)
{
	using namespace WDUIStyle;

	UVerticalBox* Column = WidgetTree->ConstructWidget<UVerticalBox>();
	AddToCanvas(Root, Column, FVector2D(0.5f, 0.62f), FVector2D(0.5f, 0.f), FVector2D::ZeroVector);

	const auto AddCentered = [Column](UWidget* Widget, float Top)
	{
		if (UVerticalBoxSlot* WidgetSlot = Column->AddChildToVerticalBox(Widget))
		{
			WidgetSlot->SetHorizontalAlignment(HAlign_Center);
			WidgetSlot->SetPadding(FMargin(0.f, Top, 0.f, 0.f));
		}
	};
	TitleText = MakeText(28, LowHealth);
	TitleText->SetText(LOCTEXT("Downed", "DOWNED"));
	AddCentered(TitleText, 0.f);
	LineText = MakeText(16, Text);
	AddCentered(LineText, 4.f);
	ProgressBar = MakeBar(Friendly);
	ProgressPanel = WDHUD::MakeSizeBox(*WidgetTree, ProgressBar, 260.f, 8.f);
	AddCentered(ProgressPanel, 8.f);
	HintText = MakeText(14, DimText);
	AddCentered(HintText, 6.f);

	for (UWidget* Part : TArray<UWidget*>{ TitleText, LineText, ProgressPanel, HintText })
	{
		Part->SetVisibility(ESlateVisibility::Collapsed);
	}
}

void UWDDownedWidget::NativeConstruct()
{
	Super::NativeConstruct();

	if (UWDDownedRegistry* Registry = GetWorld()->GetSubsystem<UWDDownedRegistry>())
	{
		Registry->OnDownedCharactersChanged.AddUObject(this, &ThisClass::HandleDownedCharactersChanged);
	}
	UpdateTimer();
}

void UWDDownedWidget::NativeDestruct()
{
	if (UWDDownedRegistry* Registry = GetWorld() ? GetWorld()->GetSubsystem<UWDDownedRegistry>() : nullptr)
	{
		Registry->OnDownedCharactersChanged.RemoveAll(this);
	}
	StopTimer(UpdateTimerHandle);
	Super::NativeDestruct();
}

void UWDDownedWidget::OnCharacterChanged(AWDCharacter* OldCharacter, AWDCharacter* NewCharacter)
{
	if (OldCharacter)
	{
		OldCharacter->OnDownedStateChanged.RemoveAll(this);
		OldCharacter->OnReviveTargetChanged.RemoveAll(this);
		OldCharacter->OnDied.RemoveAll(this);
		OldCharacter->OnSeatAssignmentChanged.RemoveAll(this);
	}
	if (NewCharacter)
	{
		NewCharacter->OnDownedStateChanged.AddUObject(this, &ThisClass::HandleCharacterStateChanged);
		NewCharacter->OnReviveTargetChanged.AddUObject(this, &ThisClass::HandleCharacterStateChanged);
		NewCharacter->OnDied.AddUObject(this, &ThisClass::HandleCharacterStateChanged);
		NewCharacter->OnSeatAssignmentChanged.AddUObject(this, &ThisClass::HandleCharacterStateChanged);
	}
	UpdateTimer();
}

void UWDDownedWidget::OnScoreboardShownChanged()
{
	Refresh();
}

void UWDDownedWidget::HandleCharacterStateChanged(AWDCharacter* ChangedCharacter)
{
	UpdateTimer();
}

void UWDDownedWidget::HandleDownedCharactersChanged()
{
	UpdateTimer();
}

void UWDDownedWidget::UpdateTimer()
{
	const AWDCharacter* Character = GetCharacter();
	bool bActive = false;
	if (Character && !Character->IsDead())
	{
		bActive = Character->IsDowned() || Character->GetReviveTarget();
		// A downed teammate may come into reach
		const UWDDownedRegistry* Registry = GetWorld() ? GetWorld()->GetSubsystem<UWDDownedRegistry>() : nullptr;
		if (!bActive && Registry)
		{
			const FGenericTeamId Team = Character->GetGenericTeamId();
			for (const TWeakObjectPtr<AWDCharacter>& Entry : Registry->GetDownedCharacters())
			{
				const AWDCharacter* Downed = Entry.Get();
				if (Downed && Downed != Character && Downed->GetGenericTeamId() == Team)
				{
					bActive = true;
					break;
				}
			}
		}
	}

	if (bActive)
	{
		StartTimer(UpdateTimerHandle, this, &ThisClass::Refresh, UpdateInterval);
	}
	else
	{
		StopTimer(UpdateTimerHandle);
	}
	Refresh();
}

void UWDDownedWidget::Refresh()
{
	const AWDCharacter* Character = GetCharacter();
	const double ServerTime = WDHUD::GetServerTime(GetWorld());

	FText Title;
	FText Line;
	FLinearColor LineColor = WDUIStyle::Text;
	FText Hint;
	float Progress = -1.f;

	if (Character && !Character->IsDead())
	{
		if (Character->IsDowned())
		{
			const FWDDownedState& State = Character->GetDownedState();
			Title = LOCTEXT("Downed", "DOWNED");
			if (State.ReviveTime > 0.0)
			{
				// The bleed-out is paused while a teammate works
				const float Duration = Character->GetReviveDuration();
				const float Remaining = FMath::Max(0.f, static_cast<float>(State.ReviveTime - ServerTime));
				Line = LOCTEXT("BeingRevived", "Being revived");
				LineColor = WDUIStyle::Friendly;
				Progress = Duration > 0.f ? 1.f - Remaining / Duration : 1.f;
			}
			else
			{
				const int32 SecondsLeft = FMath::Max(0, FMath::CeilToInt(static_cast<float>(State.BleedOutTime - ServerTime)));
				Line = FText::Format(LOCTEXT("BleedingOut", "Bleeding out in {0}"), FText::AsNumber(SecondsLeft));
				Hint = FText::Format(LOCTEXT("GiveUpHint", "Wait for a teammate, or press {0} to give up"), GetInteractKeyName());
			}
		}
		else if (const AWDCharacter* Target = Character->GetReviveTarget())
		{
			const float Duration = Target->GetReviveDuration();
			const double ReviveTime = Target->GetDownedState().ReviveTime;
			const float Remaining = ReviveTime > 0.0 ? FMath::Max(0.f, static_cast<float>(ReviveTime - ServerTime)) : Duration;
			Line = LOCTEXT("Reviving", "Reviving");
			LineColor = WDUIStyle::Friendly;
			Progress = Duration > 0.f ? 1.f - Remaining / Duration : 1.f;
		}
		else if (!IsScoreboardShown() && !Character->IsSeated() && Character->FindRevivableTeammate())
		{
			Line = FText::Format(LOCTEXT("RevivePrompt", "Hold {0} to revive"), GetInteractKeyName());
		}
	}

	SetVisible(TitleText, !Title.IsEmpty());
	SetVisible(LineText, !Line.IsEmpty());
	SetVisible(HintText, !Hint.IsEmpty());
	SetVisible(ProgressPanel, Progress >= 0.f);
	SetTextIfChanged(LineText, Line);
	if (LineText)
	{
		LineText->SetColorAndOpacity(FSlateColor(LineColor));
	}
	SetTextIfChanged(HintText, Hint);
	if (ProgressBar && Progress >= 0.f)
	{
		ProgressBar->SetPercent(FMath::Clamp(Progress, 0.f, 1.f));
	}
}

void UWDDownedWidget::BindController(AWDPlayerController& Controller)
{
	// Looked up again on next use
	Controller.OnKeyBindingsChanged.AddWeakLambda(this, [this]() { InteractKeyName = FText::GetEmpty(); });
}

void UWDDownedWidget::UnbindController(AWDPlayerController& Controller)
{
	Controller.OnKeyBindingsChanged.RemoveAll(this);
}

FText UWDDownedWidget::GetInteractKeyName()
{
	if (!InteractKeyName.IsEmpty())
	{
		return InteractKeyName;
	}

	// From the player's mappings, so a rebound key shows; the mappings are only there once input is set up
	const AWDPlayerController* Controller = GetWDController();
	const UWDPlayerInputConfig* Config = Controller ? Controller->GetInputConfig() : nullptr;
	const FText Fallback = LOCTEXT("DefaultInteractKey", "F");
	const FText KeyName = WDInput::GetMappedKeyName(Controller, Config ? Config->InteractAction.Get() : nullptr, Fallback);
	if (!KeyName.EqualTo(Fallback))
	{
		InteractKeyName = KeyName;
	}
	return KeyName;
}

// --- World markers ---

void UWDWorldMarkersWidget::NativeConstruct()
{
	Super::NativeConstruct();

	if (UWDDownedRegistry* Registry = GetWorld()->GetSubsystem<UWDDownedRegistry>())
	{
		Registry->OnDownedCharactersChanged.AddUObject(this, &ThisClass::HandleDownedCharactersChanged);
	}
	UpdateVisibility();
}

void UWDWorldMarkersWidget::NativeDestruct()
{
	if (UWDDownedRegistry* Registry = GetWorld() ? GetWorld()->GetSubsystem<UWDDownedRegistry>() : nullptr)
	{
		Registry->OnDownedCharactersChanged.RemoveAll(this);
	}
	Super::NativeDestruct();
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

void UWDWorldMarkersWidget::HandlePingsChanged()
{
	UpdateVisibility();
}

void UWDWorldMarkersWidget::OnGameStateChanged(AWDGameState* OldGameState, AWDGameState* NewGameState)
{
	if (OldGameState)
	{
		OldGameState->OnZoneChanged.RemoveAll(this);
	}
	if (NewGameState)
	{
		NewGameState->OnZoneChanged.AddUObject(this, &ThisClass::HandleZoneChanged);
	}
	BindZone(NewGameState ? NewGameState->GetActiveZone() : nullptr);
}

void UWDWorldMarkersWidget::OnLocalTeamChanged()
{
	HandleOccupantsChanged(BoundZone.Get());
}

void UWDWorldMarkersWidget::HandleZoneChanged(AWDGameState* ChangedGameState)
{
	BindZone(ChangedGameState->GetActiveZone());
}

void UWDWorldMarkersWidget::HandleOccupantsChanged(AWDControlZone* Zone)
{
	if (Zone)
	{
		ZoneStatus = WDUIStyle::DescribeZoneStatus(*Zone, GetLocalTeam(), ZoneColor);
	}
}

void UWDWorldMarkersWidget::HandleDownedCharactersChanged()
{
	UpdateVisibility();
}

void UWDWorldMarkersWidget::BindZone(AWDControlZone* NewZone)
{
	if (AWDControlZone* OldZone = BoundZone.Get())
	{
		OldZone->OnOccupantsChanged.Remove(OccupantsHandle);
	}
	OccupantsHandle.Reset();

	BoundZone = NewZone;
	if (NewZone)
	{
		OccupantsHandle = NewZone->OnOccupantsChanged.AddUObject(this, &ThisClass::HandleOccupantsChanged);
	}
	HandleOccupantsChanged(NewZone);
	UpdateVisibility();
}

void UWDWorldMarkersWidget::UpdateVisibility()
{
	const UWDDownedRegistry* Registry = GetWorld() ? GetWorld()->GetSubsystem<UWDDownedRegistry>() : nullptr;
	const bool bAnyDowned = Registry && !Registry->GetDownedCharacters().IsEmpty();
	const UWDPingComponent* Pings = WDHUD::GetPings(GetOwningPlayer());
	const bool bAnyPing = Pings && !Pings->GetPings().IsEmpty();
	SetVisibility(BoundZone.IsValid() || bAnyDowned || bAnyPing ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed);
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

	// The active zone, kept on screen at the edge when it is off to the side
	if (const AWDControlZone* Zone = BoundZone.Get())
	{
		const FVector MarkerLocation = Zone->GetActorLocation() + FVector(0.f, 0.f, ZoneMarkerHeight);
		constexpr float Half = 20.f;
		FVector2f Center;
		FVector2f EdgeDirection;
		// Kept in far enough for the status above, the distance below and the arrow
		if (PlaceMarker(*Controller, ViewLocation, ViewRotation, MarkerLocation, Size, WDUIStyle::HUDMargin + Half + 24.f, Center, EdgeDirection))
		{
			// Past the distance line when pointing down
			DrawEdgeArrow(OutDrawElements, LayerId + 1, AllottedGeometry, Center, Half * UE_SQRT_2 + FMath::Max(EdgeDirection.Y, 0.f) * 16.f, EdgeDirection, ZoneColor);
		}
		{
			WDUIStyle::DrawBox(OutDrawElements, LayerId, AllottedGeometry, Center - FVector2f(Half), FVector2f(Half * 2.f), FLinearColor(0.f, 0.f, 0.f, 0.5f));
			const FVector2f Corners[] = { Center + FVector2f(-Half, -Half), Center + FVector2f(Half, -Half), Center + FVector2f(Half, Half), Center + FVector2f(-Half, Half) };
			for (int32 Corner = 0; Corner < 4; ++Corner)
			{
				WDUIStyle::DrawLine(OutDrawElements, LayerId + 1, AllottedGeometry, Corners[Corner], Corners[(Corner + 1) % 4], ZoneColor, 2.f);
			}
			const FText& Name = Zone->ZoneName;
			const FSlateFontInfo Font = FCoreStyle::GetDefaultFontStyle(TEXT("Regular"), 20);
			const float NameHeight = static_cast<float>(FSlateApplication::Get().GetRenderer()->GetFontMeasureService()->Measure(Name, Font).Y);
			WDUIStyle::DrawCenteredText(OutDrawElements, LayerId + 1, AllottedGeometry, Name, 20, Center - FVector2f(0.f, NameHeight * 0.5f), ZoneColor);

			const int32 Meters = FMath::RoundToInt(FVector::Dist2D(From, Zone->GetActorLocation()) / 100.f);
			WDUIStyle::DrawCenteredText(OutDrawElements, LayerId + 1, AllottedGeometry, WDUIStyle::FormatDistance(Meters), 13, Center + FVector2f(0.f, Half + 4.f), WDUIStyle::Text);

			const FSlateFontInfo StatusFont = FCoreStyle::GetDefaultFontStyle(TEXT("Regular"), 12);
			const float StatusHeight = static_cast<float>(FSlateApplication::Get().GetRenderer()->GetFontMeasureService()->Measure(ZoneStatus, StatusFont).Y);
			WDUIStyle::DrawCenteredText(OutDrawElements, LayerId + 1, AllottedGeometry, ZoneStatus, 12, Center - FVector2f(0.f, Half + 4.f + StatusHeight), ZoneColor);
		}
	}

	// A cross, the usual medic sign, over each downed teammate in view
	const UWDDownedRegistry* Registry = GetWorld() ? GetWorld()->GetSubsystem<UWDDownedRegistry>() : nullptr;
	const int32 LocalTeam = GetLocalTeam();
	if (Registry && LocalTeam != INDEX_NONE)
	{
		for (const TWeakObjectPtr<AWDCharacter>& Entry : Registry->GetDownedCharacters())
		{
			const AWDCharacter* Teammate = Entry.Get();
			const AWDPlayerState* TeammateState = Teammate ? Teammate->GetWDPlayerState() : nullptr;
			if (!TeammateState || TeammateState == GetWDPlayerState() || TeammateState->GetTeamIndex() != LocalTeam
				|| !Teammate->IsDowned() || Teammate->IsDead())
			{
				continue;
			}

			const FVector MarkerLocation = Teammate->GetActorLocation() + FVector(0.f, 0.f, DownedMarkerHeight);
			const float Distance = FVector::Dist(ViewLocation, MarkerLocation);
			FVector2D Projected;
			if (Distance > DownedMarkerMaxDistance || FVector::DotProduct(MarkerLocation - ViewLocation, ViewDirection) <= 0.f
				|| !UWidgetLayoutLibrary::ProjectWorldLocationToWidgetPosition(Controller, MarkerLocation, Projected, false))
			{
				continue;
			}

			const FVector2f Center(Projected);
			const FLinearColor Color = Teammate->GetDownedState().ReviveTime > 0.0 ? WDUIStyle::Friendly : WDUIStyle::LowHealth;
			constexpr float Half = 8.f;
			WDUIStyle::DrawLine(OutDrawElements, LayerId, AllottedGeometry, Center - FVector2f(Half, 0.f), Center + FVector2f(Half, 0.f), Color, 3.f);
			WDUIStyle::DrawLine(OutDrawElements, LayerId, AllottedGeometry, Center - FVector2f(0.f, Half), Center + FVector2f(0.f, Half), Color, 3.f);
			WDUIStyle::DrawCenteredText(OutDrawElements, LayerId, AllottedGeometry, WDUIStyle::FormatDistance(FMath::RoundToInt(Distance / 100.f)), 11,
				Center + FVector2f(0.f, Half + 2.f), WDUIStyle::Text);
		}
	}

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
			FLinearColor Color = WDUIStyle::GetPingColor(Shown.Ping, GetWDPlayerState(), this);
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

	Zones.Reset();
	if (UWorld* World = GetWorld())
	{
		for (TActorIterator<AWDControlZone> It(World); It; ++It)
		{
			Zones.Add(*It);
		}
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

	// Control zones; the active one coloured by who holds it, and kept at the edge when out of range
	const AWDGameState* WDGameState = GetWDGameState();
	const int32 LocalTeam = GetLocalTeam();
	for (const TWeakObjectPtr<AWDControlZone>& Entry : Zones)
	{
		const AWDControlZone* Zone = Entry.Get();
		if (!Zone)
		{
			continue;
		}
		const bool bActive = WDGameState && WDGameState->GetActiveZone() == Zone;
		FLinearColor Color = Text;
		if (bActive)
		{
			DescribeZoneStatus(*Zone, LocalTeam, Color);
		}
		Color.A = bActive ? 1.f : 0.45f;
		const FVector2f Point = ToMinimap(Zone->GetActorLocation());
		const FVector2f Inside = ClampInside(Point, 7.f);
		if (Inside.Equals(Point))
		{
			DrawCircle(OutDrawElements, LayerId, AllottedGeometry, Point, FMath::Max(Zone->Radius * Scale, 5.f), Color, bActive ? 2.f : 1.f, 16);
		}
		else if (bActive)
		{
			DrawBox(OutDrawElements, LayerId, AllottedGeometry, Inside - FVector2f(4.f), FVector2f(8.f), Color);
		}
	}

	// The local team's players; squadmates stand out, the downed show red
	const AWDPlayerState* LocalState = GetWDPlayerState();
	const UWDSquadComponent* Squads = UWDSquadComponent::Get(this);
	const FWDSquad* LocalSquad = Squads && LocalState ? Squads->FindSquadOf(LocalState) : nullptr;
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
			FLinearColor Color = LocalSquad && LocalSquad->HasMember(OtherState) ? SquadMark : Friendly;
			if (OtherCharacter && OtherCharacter->IsDowned())
			{
				Color = LowHealth;
			}
			const FVector2f Point = ToMinimap(OtherPawn->GetActorLocation());
			DrawBox(OutDrawElements, LayerId, AllottedGeometry, Point - FVector2f(3.f), FVector2f(6.f), Color);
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
				FLinearColor Color = GetPingColor(Shown.Ping, LocalState, this);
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

	// The active zone's direction, above the strip; held to the end when behind
	if (const AWDControlZone* Zone = GetWDGameState() ? GetWDGameState()->GetActiveZone() : nullptr)
	{
		FLinearColor Color;
		WDUIStyle::DescribeZoneStatus(*Zone, GetLocalTeam(), Color);
		const FVector ToZone = Zone->GetActorLocation() - Here;
		const float Bearing = FMath::RadiansToDegrees(FMath::Atan2(static_cast<float>(ToZone.Y), static_cast<float>(ToZone.X)));
		const float Delta = FMath::Clamp(FMath::FindDeltaAngleDegrees(Heading, Bearing), -HalfSpan, HalfSpan);
		const float X = FMath::Clamp(MiddleX + Delta * PixelsPerDegree, Origin.X + 6.f, Origin.X + CompassWidth - 6.f);
		DrawBox(OutDrawElements, LayerId, AllottedGeometry, FVector2f(X - 4.f, Origin.Y - 10.f), FVector2f(8.f), Color);
		DrawCenteredText(OutDrawElements, LayerId, AllottedGeometry, Zone->ZoneName, 10, FVector2f(X, Origin.Y - 26.f), Color);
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
			FLinearColor Color = GetPingColor(Shown.Ping, GetWDPlayerState(), this);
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
	Controller.OnDeployStateChanged.AddUObject(this, &ThisClass::HandleDeployStateChanged);
	// The hint names the keys
	Controller.OnKeyBindingsChanged.AddUObject(this, &ThisClass::Refresh);
	Refresh();
}

void UWDSpectateWidget::UnbindController(AWDPlayerController& Controller)
{
	Controller.OnDeployStateChanged.RemoveAll(this);
	Controller.OnKeyBindingsChanged.RemoveAll(this);
}

void UWDSpectateWidget::OnPlayerStateChanged(AWDPlayerState* OldPlayerState, AWDPlayerState* NewPlayerState)
{
	if (OldPlayerState)
	{
		OldPlayerState->OnSpawnInfoChanged.RemoveAll(this);
	}
	if (NewPlayerState)
	{
		NewPlayerState->OnSpawnInfoChanged.AddUObject(this, &ThisClass::HandleSpawnInfoChanged);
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

void UWDSpectateWidget::HandleSpawnInfoChanged(AWDPlayerState* ChangedPlayerState)
{
	Refresh();
}

void UWDSpectateWidget::HandleDeployStateChanged()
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

	const AWDPlayerState* WDPlayerState = GetWDPlayerState();
	const double RespawnTime = WDPlayerState ? WDPlayerState->GetRespawnTime() : -1.0;
	// The respawn time is the server's clock
	const AWDGameState* WDGameState = GetWDGameState();
	const double Now = WDGameState ? WDGameState->GetServerWorldTimeSeconds() : GetWorldTime();
	const int32 Seconds = RespawnTime >= 0.0 ? FMath::Max(0, FMath::CeilToInt(static_cast<float>(RespawnTime - Now))) : 0;
	const bool bRequested = Controller && Controller->HasRequestedDeploy();
	if (Seconds > 0)
	{
		SetTextIfChanged(StatusText, FText::Format(bRequested ? LOCTEXT("SpectateDeployingIn", "Deploying in {0}") : LOCTEXT("SpectateDeployIn", "Deploy in {0}"),
			FText::AsNumber(Seconds)));
		StartTimer(CountdownTimer, this, &ThisClass::Refresh, CountdownInterval);
	}
	else
	{
		SetTextIfChanged(StatusText, bRequested ? LOCTEXT("SpectateDeploying", "Deploying") : LOCTEXT("SpectateReady", "Ready to deploy"));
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
	const FText DeployKey = WDInput::GetMappedKeyName(Controller, CharacterConfig ? CharacterConfig->JumpAction.Get() : nullptr, LOCTEXT("DefaultJumpKey", "Space Bar"));
	const FText MapKey = WDInput::GetMappedKeyName(Controller, PlayerConfig ? PlayerConfig->MapAction.Get() : nullptr, LOCTEXT("DefaultMapKey", "M"));
	return FText::Format(LOCTEXT("SpectateHint", "[{0}] / [{1}]  Switch teammate      [{2}]  Deploy      [{3}]  Map"), NextKey, PreviousKey, DeployKey, MapKey);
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
