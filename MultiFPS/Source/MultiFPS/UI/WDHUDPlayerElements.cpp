// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/WDHUDPlayerElements.h"
#include "AbilitySystem/WDAttributeSet.h"
#include "AbilitySystemComponent.h"
#include "Blueprint/WidgetLayoutLibrary.h"
#include "Blueprint/WidgetTree.h"
#include "Camera/PlayerCameraManager.h"
#include "Character/WDAgentDefinition.h"
#include "Character/WDCharacter.h"
#include "Character/WDFirstPersonAnimComponent.h"
#include "Character/WDHealCueComponent.h"
#include "Comms/WDChatComponent.h"
#include "WDPingComponent.h"
#include "Components/Border.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Engine/Texture2D.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Components/OverlaySlot.h"
#include "Components/Overlay.h"
#include "Components/Image.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/CharacterMovementComponent.h"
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
#include "Game/WDAssetPreloadSubsystem.h"
#include "Game/WDBomb.h"
#include "Game/WDBombSite.h"
#include "Framework/Application/SlateApplication.h"
#include "Game/WDGameState.h"
#include "Game/WDHighlightReplay.h"
#include "Game/WDMenuStage.h"
#include "GameFramework/GameMode.h"
#include "GameplayEffectTypes.h"
#include "Input/WDInputConfig.h"
#include "Input/WDInputHelpers.h"
#include "InputAction.h"
#include "Player/WDFlashEffectComponent.h"
#include "Player/WDPlayerController.h"
#include "Player/WDPlayerState.h"
#include "Rendering/DrawElements.h"
#include "RenderTimer.h"
#include "DynamicRHI.h"
#include "Settings/WDGameUserSettings.h"
#include "Styling/CoreStyle.h"
#include "UI/WDCrosshairPainter.h"
#include "UI/WDUIStyle.h"
#include "Weapon/WDDeviceWeapon.h"
#include "Weapon/WDEquipmentComponent.h"
#include "Weapon/WDWeapon.h"
#include "UI/WDHUDCommon.h"

#define LOCTEXT_NAMESPACE "WDHUD"

namespace WDHUD
{
	constexpr float LowHealthFraction = 0.3f;
	constexpr float LowAmmoFraction = 0.25f;

	/** 아래 가운데 줄(체력 · 스킬 · 탄약) 뒤 그늘의 크기와 가장 진한 곳의 불투명도. 1080p 기준. */
	constexpr float BottomShadeWidth = 1400.f;
	constexpr float BottomShadeHeight = 200.f;
	constexpr float BottomShadeAlpha = 0.7f;

	/** 시전 막대가 스킬 바 바닥에서 떠 있는 높이와 다시 그리는 주기. 막대가 매끄러워 보일 만큼. */
	constexpr float CastBarHeightAboveBar = 150.f;
	constexpr float CastRedrawInterval = 1.f / 30.f;
	/** 조준 대상 글이 화면 가운데에서 내려온 거리. 조준선을 가리지 않을 만큼. */
	constexpr float AimTargetOffset = 48.f;

	/** 아래로 갈수록 진하고 양옆으로 사라지는 검은 그늘. 에셋 없이 한 번 만들어 쓴다. */
	UTexture2D* MakeBottomShadeTexture()
	{
		constexpr int32 Width = 128;
		constexpr int32 Height = 64;
		UTexture2D* Texture = UTexture2D::CreateTransient(Width, Height, PF_B8G8R8A8);
		if (!Texture)
		{
			return nullptr;
		}
		Texture->SRGB = false;
		FColor* Pixels = static_cast<FColor*>(Texture->GetPlatformData()->Mips[0].BulkData.Lock(LOCK_READ_WRITE));
		for (int32 Y = 0; Y < Height; ++Y)
		{
			const float Down = FMath::SmoothStep(0.f, 1.f, static_cast<float>(Y) / (Height - 1));
			for (int32 X = 0; X < Width; ++X)
			{
				const float FromCentre = FMath::Abs(static_cast<float>(X) / (Width - 1) * 2.f - 1.f);
				const float Side = 1.f - FMath::SmoothStep(0.4f, 1.f, FromCentre);
				Pixels[Y * Width + X] = FColor(0, 0, 0, static_cast<uint8>(FMath::RoundToInt(255.f * BottomShadeAlpha * Down * Side)));
			}
		}
		Texture->GetPlatformData()->Mips[0].BulkData.Unlock();
		Texture->UpdateResource();
		return Texture;
	}
}

// ---- 체력 · 방어구

void UWDVitalsWidget::BuildDefaultLayout(UCanvasPanel& Root)
{
	using namespace WDUIStyle;

	// 아래 가운데 줄 전체의 바탕. 요소 순서상 탄약 · 스킬보다 먼저 그려져 그 뒤에 깔린다
	if (UTexture2D* ShadeTexture = WDHUD::MakeBottomShadeTexture())
	{
		UImage* Shade = WidgetTree->ConstructWidget<UImage>();
		Shade->SetBrushFromTexture(ShadeTexture);
		Shade->SetVisibility(ESlateVisibility::HitTestInvisible);
		if (UCanvasPanelSlot* ShadeSlot = AddToCanvas(Root, Shade, FVector2D(0.5f, 1.f), FVector2D(0.5f, 1.f), FVector2D::ZeroVector))
		{
			ShadeSlot->SetAutoSize(false);
			ShadeSlot->SetSize(FVector2D(WDHUD::BottomShadeWidth, WDHUD::BottomShadeHeight));
		}
	}

	// 돈과 보상 알림은 오른쪽 아래 구석
	UVerticalBox* Column = WidgetTree->ConstructWidget<UVerticalBox>();
	AddToCanvas(Root, Column, FVector2D(1.f, 1.f), FVector2D(1.f, 1.f), FVector2D(-HUDMargin, -HUDMargin));

	RewardBox = WidgetTree->ConstructWidget<UVerticalBox>();
	Column->AddChildToVerticalBox(RewardBox);

	UBorder* MoneyPanel = MakePanel(*WidgetTree, HUDPanel, 8.f);
	MoneyText = MakeText(16, Money);
	MoneyPanel->SetContent(MoneyText);
	if (UVerticalBoxSlot* MoneySlot = Column->AddChildToVerticalBox(MoneyPanel))
	{
		MoneySlot->SetHorizontalAlignment(HAlign_Right);
		MoneySlot->SetPadding(FMargin(0.f, 4.f, 0.f, 0.f));
	}

	// 체력은 가운데 아래 스킬 바의 왼쪽
	// 바탕은 아래 그늘이 맡는다
	UBorder* VitalsPanel = MakePanel(*WidgetTree, FLinearColor::Transparent, 10.f);
	AddToCanvas(Root, VitalsPanel, FVector2D(0.5f, 1.f), FVector2D(1.f, 1.f), FVector2D(-BottomBarHalfWidth, -HUDBottomMargin));
	UHorizontalBox* VitalsRow = WidgetTree->ConstructWidget<UHorizontalBox>();
	VitalsPanel->SetContent(VitalsRow);

	UVerticalBox* Numbers = WidgetTree->ConstructWidget<UVerticalBox>();
	ArmorText = MakeText(14, Shield);
	ArmorText->SetJustification(ETextJustify::Right);
	Numbers->AddChildToVerticalBox(ArmorText);
	HealthText = MakeText(36, Health);
	HealthText->SetJustification(ETextJustify::Right);
	Numbers->AddChildToVerticalBox(HealthText);
	if (UHorizontalBoxSlot* NumberSlot = VitalsRow->AddChildToHorizontalBox(WDHUD::MakeSizeBox(*WidgetTree, Numbers, 76.f, 0.f)))
	{
		NumberSlot->SetVerticalAlignment(VAlign_Center);
	}
}

void UWDVitalsWidget::BindController(AWDPlayerController& Controller)
{
	Controller.OnRewardReceived.AddUObject(this, &ThisClass::HandleRewardReceived);
	Controller.OnSpectateChanged.AddUObject(this, &ThisClass::RebindVitals);
	RebindVitals();
}

void UWDVitalsWidget::UnbindController(AWDPlayerController& Controller)
{
	Controller.OnRewardReceived.RemoveAll(this);
	Controller.OnSpectateChanged.RemoveAll(this);
	StopTimer(RewardTimer);
}

void UWDVitalsWidget::OnPlayerStateChanged(AWDPlayerState* OldPlayerState, AWDPlayerState* NewPlayerState)
{
	if (OldPlayerState)
	{
		OldPlayerState->OnMoneyChanged.RemoveAll(this);
	}
	if (NewPlayerState)
	{
		NewPlayerState->OnMoneyChanged.AddUObject(this, &ThisClass::HandleMoneyChanged);
	}

	SetVisibility(NewPlayerState ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed);
	RebindVitals();
	RefreshMoney();
}

AWDPlayerState* UWDVitalsWidget::GetVitalsPlayer() const
{
	const AWDPlayerController* Controller = GetWDController();
	AWDPlayerState* Watched = Controller ? Controller->GetSpectatedPlayer() : nullptr;
	return Watched ? Watched : GetWDPlayerState();
}

void UWDVitalsWidget::RebindVitals()
{
	const FGameplayAttribute Attributes[] =
	{
		UWDAttributeSet::GetHealthAttribute(), UWDAttributeSet::GetMaxHealthAttribute(),
		UWDAttributeSet::GetArmorAttribute(), UWDAttributeSet::GetMaxArmorAttribute(),
	};

	AWDPlayerState* Shown = GetVitalsPlayer();
	UAbilitySystemComponent* NewAbilitySystem = Shown ? Shown->GetAbilitySystemComponent() : nullptr;
	VitalsPlayer = Shown;
	if (NewAbilitySystem != BoundAbilitySystem.Get())
	{
		if (UAbilitySystemComponent* AbilitySystem = BoundAbilitySystem.Get())
		{
			for (int32 Index = 0; Index < AttributeHandles.Num(); ++Index)
			{
				AbilitySystem->GetGameplayAttributeValueChangeDelegate(Attributes[Index]).Remove(AttributeHandles[Index]);
			}
		}
		AttributeHandles.Reset();
		BoundAbilitySystem = NewAbilitySystem;
		if (NewAbilitySystem)
		{
			for (const FGameplayAttribute& Attribute : Attributes)
			{
				AttributeHandles.Add(NewAbilitySystem->GetGameplayAttributeValueChangeDelegate(Attribute).AddUObject(this, &ThisClass::HandleAttributeChanged));
			}
		}
	}
	RefreshVitals();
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
	const AWDPlayerState* Shown = VitalsPlayer.Get();
	const UWDAttributeSet* AttributeSet = Shown ? Shown->GetAttributeSet() : nullptr;
	if (!AttributeSet)
	{
		return;
	}
	// 죽었는데 볼 팀원이 없으면 내 0을 띄워 두지 않는다
	const AWDCharacter* Character = GetCharacter();
	const bool bShowVitals = !(Shown == GetWDPlayerState() && Character && Character->IsDead());
	SetVisible(HealthText, bShowVitals);
	if (!bShowVitals)
	{
		if (ArmorText)
		{
			ArmorText->SetVisibility(ESlateVisibility::Hidden);
		}
		return;
	}

	const float CurrentHealth = AttributeSet->GetHealth();
	const float HealthFraction = AttributeSet->GetMaxHealth() > 0.f ? CurrentHealth / AttributeSet->GetMaxHealth() : 0.f;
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

	const int32 ArmorValue = FMath::CeilToInt(AttributeSet->GetArmor());
	if (ArmorText)
	{
		ArmorText->SetVisibility(AttributeSet->GetMaxArmor() > 0.f ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Hidden);
		if (ArmorValue != ShownArmor)
		{
			ShownArmor = ArmorValue;
			ArmorText->SetText(FText::AsNumber(ArmorValue));
		}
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
		// 수명의 마지막 3분의 1 동안 페이드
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
	// 돈 상한을 넘으면 경험치만 들어온다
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

// ---- 무기 정보

void UWDWeaponInfoWidget::BuildDefaultLayout(UCanvasPanel& Root)
{
	using namespace WDUIStyle;

	// 가운데 아래 스킬 바의 오른쪽
	UBorder* Frame = MakePanel(*WidgetTree, FLinearColor::Transparent, 10.f);
	AddToCanvas(Root, Frame, FVector2D(0.5f, 1.f), FVector2D(0.f, 1.f), FVector2D(BottomBarHalfWidth, -HUDBottomMargin));
	WeaponPanel = Frame;

	UVerticalBox* Column = WidgetTree->ConstructWidget<UVerticalBox>();
	Frame->SetContent(Column);

	WeaponNameText = MakeText(14, DimText);
	if (UVerticalBoxSlot* NameSlot = Column->AddChildToVerticalBox(WeaponNameText))
	{
		NameSlot->SetHorizontalAlignment(HAlign_Right);
	}

	UHorizontalBox* AmmoRow = WidgetTree->ConstructWidget<UHorizontalBox>();
	AmmoText = MakeText(36, Text);
	AmmoRow->AddChildToHorizontalBox(AmmoText);
	ReserveText = MakeText(18, DimText);
	if (UHorizontalBoxSlot* ReserveSlot = AmmoRow->AddChildToHorizontalBox(ReserveText))
	{
		ReserveSlot->SetVerticalAlignment(VAlign_Bottom);
		ReserveSlot->SetPadding(FMargin(6.f, 0.f, 0.f, 6.f));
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

		// 이미 진행 중인 재장전을 이어받는다
		const double SinceReload = GetWorldTime() - NewWeapon->GetLastReloadEffectTime();
		if (NewWeapon->GetLastReloadEffectTime() >= 0.0 && SinceReload < NewWeapon->GetLastReloadDuration())
		{
			bReloading = true;
			GetWorld()->GetTimerManager().SetTimer(ReloadTimer, this, &ThisClass::HandleReloadFinished, NewWeapon->GetLastReloadDuration() - static_cast<float>(SinceReload), false);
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
	GetWorld()->GetTimerManager().SetTimer(ReloadTimer, this, &ThisClass::HandleReloadFinished, FMath::Max(Weapon->GetLastReloadDuration(), KINDA_SMALL_NUMBER), false);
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
	// 능력은 충전 수만 세며 예비 탄이 없다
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

// ---- 능력

void UWDAbilitiesWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();
	// 카드는 첫 병사를 받을 때 만든다(첫 라운드 시작)
	UWDAssetPreloadSubsystem::Preload(this, { SlotMaterial.ToSoftObjectPath(), ActiveMaterial.ToSoftObjectPath() });
}

void UWDAbilitiesWidget::BuildDefaultLayout(UCanvasPanel& Root)
{
	using namespace WDUIStyle;

	CardRow = WidgetTree->ConstructWidget<UHorizontalBox>();
	AddToCanvas(Root, CardRow, FVector2D(0.5f, 1.f), FVector2D(0.5f, 1.f), FVector2D(0.f, -HUDBottomMargin));

	// 스킬 바 위: 시전 중인 장치 이름과 진행
	UVerticalBox* CastColumn = WidgetTree->ConstructWidget<UVerticalBox>();
	AddToCanvas(Root, CastColumn, FVector2D(0.5f, 1.f), FVector2D(0.5f, 1.f), FVector2D(0.f, -HUDBottomMargin - WDHUD::CastBarHeightAboveBar));
	CastText = MakeText(16, Text);
	if (UVerticalBoxSlot* CastTextSlot = CastColumn->AddChildToVerticalBox(CastText))
	{
		CastTextSlot->SetHorizontalAlignment(HAlign_Center);
		CastTextSlot->SetPadding(FMargin(0.f, 0.f, 0.f, 4.f));
	}
	CastBar = MakeBar(Text);
	CastColumn->AddChildToVerticalBox(WDHUD::MakeSizeBox(*WidgetTree, CastBar, 240.f, 6.f));
	CastPanel = CastColumn;
	SetVisible(CastPanel, false);

	AimTargetText = MakeText(18, Text);
	AimTargetText->SetJustification(ETextJustify::Center);
	AddToCanvas(Root, AimTargetText, FVector2D(0.5f, 0.5f), FVector2D(0.5f, 0.f), FVector2D(0.f, WDHUD::AimTargetOffset));
	SetVisible(AimTargetText, false);
}

void UWDAbilitiesWidget::NativeDestruct()
{
	BindAimDevice(nullptr);
	UnbindCards();
	StopTimer(CastTimer);
	Super::NativeDestruct();
}

void UWDAbilitiesWidget::OnCharacterChanged(AWDCharacter* OldCharacter, AWDCharacter* NewCharacter)
{
	if (OldCharacter)
	{
		OldCharacter->OnDied.RemoveAll(this);
		OldCharacter->OnCastChanged.RemoveAll(this);
		BindAimDevice(nullptr);
		OldCharacter->GetEquipment()->OnWeaponsChanged.RemoveAll(this);
		OldCharacter->GetEquipment()->OnWeaponChanged.RemoveAll(this);
	}
	if (NewCharacter)
	{
		NewCharacter->OnDied.AddUObject(this, &ThisClass::HandleCharacterStateChanged);
		NewCharacter->OnCastChanged.AddUObject(this, &ThisClass::HandleCastChanged);
		NewCharacter->GetEquipment()->OnWeaponsChanged.AddUObject(this, &ThisClass::HandleWeaponsChanged);
		NewCharacter->GetEquipment()->OnWeaponChanged.AddUObject(this, &ThisClass::HandleWeaponChanged);
	}
	RebuildCards();
	HandleCastChanged(NewCharacter);
	BindAimDevice(NewCharacter ? NewCharacter->GetEquipment()->GetCurrentWeapon() : nullptr);
}

void UWDAbilitiesWidget::HandleCastChanged(AWDCharacter* ChangedCharacter)
{
	const AWDCharacter* Character = GetCharacter();
	const bool bCasting = Character && Character->IsCasting();
	SetVisible(CastPanel, bCasting);
	if (!bCasting)
	{
		StopTimer(CastTimer);
		return;
	}
	if (CastText)
	{
		const AWDWeapon* Weapon = Character->GetEquipment()->GetCurrentWeapon();
		CastText->SetText(Weapon ? Weapon->DisplayName : FText::GetEmpty());
	}
	RefreshCast();
	StartTimer(CastTimer, this, &ThisClass::RefreshCast, WDHUD::CastRedrawInterval);
}

void UWDAbilitiesWidget::RefreshCast()
{
	const AWDCharacter* Character = GetCharacter();
	if (CastBar)
	{
		CastBar->SetPercent(Character ? Character->GetCastProgress() : 0.f);
	}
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
	BindAimDevice(NewWeapon);
	Refresh();
}

void UWDAbilitiesWidget::BindAimDevice(AWDWeapon* Weapon)
{
	if (AWDDeviceWeapon* Old = AimDevice.Get())
	{
		Old->OnAimTargetChanged.RemoveAll(this);
	}
	AWDDeviceWeapon* Device = Cast<AWDDeviceWeapon>(Weapon);
	AimDevice = Device && Device->UsesAimTarget() ? Device : nullptr;
	if (AimDevice.IsValid())
	{
		Device->OnAimTargetChanged.AddUObject(this, &ThisClass::HandleAimTargetChanged);
	}
	HandleAimTargetChanged(AimDevice.Get());
}

void UWDAbilitiesWidget::HandleAimTargetChanged(AWDDeviceWeapon* Device)
{
	const AWDCharacter* Target = Device ? Device->GetShownAimTarget() : nullptr;
	const APlayerState* TargetState = Target ? Target->GetPlayerState() : nullptr;
	SetVisible(AimTargetText, TargetState != nullptr);
	if (!TargetState || !AimTargetText)
	{
		return;
	}
	const FText Name = FText::AsCultureInvariant(TargetState->GetPlayerName());
	const FText Detail = Device->GetAimTargetDetail(*Target);
	SetTextIfChanged(AimTargetText.Get(), Detail.IsEmpty()
		? FText::Format(LOCTEXT("AimTarget", "{0} → {1}"), Device->DisplayName, Name)
		: FText::Format(LOCTEXT("AimTargetDetail", "{0} → {1}  ·  {2}"), Device->DisplayName, Name, Detail));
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
	TArray<AWDWeapon*, TInlineAllocator<8>> Shown;
	for (AWDWeapon* Weapon : Character->GetEquipment()->GetWeapons())
	{
		if (Weapon && !WDWeaponSlots::IsArmament(Weapon->Slot))
		{
			Shown.Add(Weapon);
		}
	}
	// 장비 목록은 받은 순서라 키 순서(슬롯 순서)로 놓는다
	Shown.Sort([](const AWDWeapon& A, const AWDWeapon& B) { return A.Slot < B.Slot; });

	UMaterialInterface* SlotFill = SlotMaterial.LoadSynchronous();
	UMaterialInterface* ActiveFrame = ActiveMaterial.LoadSynchronous();
	for (AWDWeapon* Weapon : Shown)
	{
		Weapon->OnAmmoChanged.AddUObject(this, &ThisClass::HandleAmmoChanged);
		Cards.Add(MakeCard(*Weapon, SlotFill, ActiveFrame));
	}
	Refresh();
}

UWDAbilitiesWidget::FCard UWDAbilitiesWidget::MakeCard(AWDWeapon& Weapon, UMaterialInterface* SlotFill, UMaterialInterface* ActiveFrame)
{
	using namespace WDUIStyle;

	FCard Card;
	Card.Weapon = &Weapon;

	// 칸: 아이콘(원형 쿨다운 포함) 위에 강조 테두리, 아이콘이 없으면 이름, 가운데 남은 초
	UOverlay* Face = WidgetTree->ConstructWidget<UOverlay>();
	UTexture2D* IconTexture = Weapon.Icon.LoadSynchronous();
	UImage* IconImage = WidgetTree->ConstructWidget<UImage>();
	if (SlotFill)
	{
		UMaterialInstanceDynamic* IconMaterial = UMaterialInstanceDynamic::Create(SlotFill, this);
		if (IconTexture)
		{
			IconMaterial->SetTextureParameterValue(IconParameter, IconTexture);
		}
		IconImage->SetBrushFromMaterial(IconMaterial);
		Card.IconMaterial = IconMaterial;
	}
	else
	{
		IconImage->SetColorAndOpacity(HUDPanel);
	}
	if (UOverlaySlot* IconSlot = Face->AddChildToOverlay(IconImage))
	{
		IconSlot->SetHorizontalAlignment(HAlign_Fill);
		IconSlot->SetVerticalAlignment(VAlign_Fill);
	}
	Card.Icon = IconImage;

	if (ActiveFrame)
	{
		UImage* ActiveImage = WidgetTree->ConstructWidget<UImage>();
		ActiveImage->SetBrushFromMaterial(ActiveFrame);
		if (UOverlaySlot* ActiveSlot = Face->AddChildToOverlay(ActiveImage))
		{
			ActiveSlot->SetHorizontalAlignment(HAlign_Fill);
			ActiveSlot->SetVerticalAlignment(VAlign_Fill);
		}
		Card.Active = ActiveImage;
	}

	UTextBlock* NameText = MakeText(12, Text);
	NameText->SetText(Weapon.DisplayName);
	NameText->SetJustification(ETextJustify::Center);
	NameText->SetAutoWrapText(true);
	SetVisible(NameText, !IconTexture);
	if (UOverlaySlot* NameSlot = Face->AddChildToOverlay(NameText))
	{
		NameSlot->SetHorizontalAlignment(HAlign_Center);
		NameSlot->SetVerticalAlignment(VAlign_Center);
		NameSlot->SetPadding(FMargin(6.f));
	}
	Card.NameText = NameText;

	UTextBlock* RechargeText = MakeText(22, Text);
	if (UOverlaySlot* RechargeSlot = Face->AddChildToOverlay(RechargeText))
	{
		RechargeSlot->SetHorizontalAlignment(HAlign_Center);
		RechargeSlot->SetVerticalAlignment(VAlign_Center);
	}
	Card.RechargeText = RechargeText;

	// 칸 아래: 키, 충전 점
	UVerticalBox* Column = WidgetTree->ConstructWidget<UVerticalBox>();
	if (UVerticalBoxSlot* FaceSlot = Column->AddChildToVerticalBox(WDHUD::MakeSizeBox(*WidgetTree, Face, SlotSize, SlotSize)))
	{
		FaceSlot->SetHorizontalAlignment(HAlign_Center);
	}
	UTextBlock* KeyText = MakeText(14, DimText);
	KeyText->SetText(WDHUD::GetSlotKeyName(GetWDController(), Weapon.Slot));
	if (UVerticalBoxSlot* KeySlot = Column->AddChildToVerticalBox(KeyText))
	{
		KeySlot->SetHorizontalAlignment(HAlign_Center);
		KeySlot->SetPadding(FMargin(0.f, 2.f, 0.f, 0.f));
	}
	Card.KeyText = KeyText;
	UHorizontalBox* PipRow = WidgetTree->ConstructWidget<UHorizontalBox>();
	if (UVerticalBoxSlot* PipSlot = Column->AddChildToVerticalBox(PipRow))
	{
		PipSlot->SetHorizontalAlignment(HAlign_Center);
		PipSlot->SetPadding(FMargin(0.f, 4.f, 0.f, 0.f));
	}
	Card.PipRow = PipRow;

	if (UHorizontalBoxSlot* CardSlot = CardRow->AddChildToHorizontalBox(Column))
	{
		CardSlot->SetPadding(FMargin(16.f, 0.f));
		CardSlot->SetVerticalAlignment(VAlign_Bottom);
	}
	return Card;
}

void UWDAbilitiesWidget::SetPips(FCard& Card, int32 Count, int32 Filled)
{
	using namespace WDUIStyle;

	UHorizontalBox* PipRow = Card.PipRow.Get();
	if (!PipRow)
	{
		return;
	}
	if (Card.Pips.Num() != Count)
	{
		PipRow->ClearChildren();
		Card.Pips.Reset();
		// 궁극기 포인트는 점이 많아 작게
		const float PipSize = Count > 4 ? 5.f : 7.f;
		for (int32 Index = 0; Index < Count; ++Index)
		{
			// 어두운 1px 테두리: 밝은 바닥 위에서 흰 점 · 빈 점이 묻히지 않게
			UBorder* Outline = MakePanel(*WidgetTree, FLinearColor(0.f, 0.f, 0.f, 0.7f), 1.f);
			UBorder* Pip = MakePanel(*WidgetTree, Text, 0.f);
			Outline->SetContent(Pip);
			if (UHorizontalBoxSlot* PipSlot = PipRow->AddChildToHorizontalBox(WDHUD::MakeSizeBox(*WidgetTree, Outline, PipSize + 2.f, PipSize + 2.f)))
			{
				PipSlot->SetPadding(FMargin(2.f, 0.f));
			}
			Card.Pips.Add(Pip);
		}
	}
	for (int32 Index = 0; Index < Card.Pips.Num(); ++Index)
	{
		if (UBorder* Pip = Card.Pips[Index].Get())
		{
			Pip->SetBrushColor(Index < Filled ? Text : FLinearColor(1.f, 1.f, 1.f, 0.3f));
		}
	}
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
	for (FCard& Card : Cards)
	{
		const AWDWeapon* Weapon = Card.Weapon.Get();
		if (!Weapon)
		{
			continue;
		}
		const FWDAgentAbility* Ability = Agent ? Agent->FindAbility(Weapon->Slot) : nullptr;
		const int32 UltimateCost = Ability ? Ability->UltimateCost : 0;
		const int32 Charges = Weapon->GetAmmo();
		const int32 Points = OwnerState ? FMath::Min(OwnerState->GetUltimatePoints(), UltimateCost) : 0;
		const bool bHeld = Weapon == Held;
		const bool bUsable = !Weapon->bUsesAmmo || Charges > 0;

		// 원형은 남은 비율: 돌아오는 충전의 남은 시간, 충전 안 된 궁극기는 모자란 포인트
		const double RechargeEnd = Weapon->GetRechargeEndTime();
		const float SecondsLeft = RechargeEnd > 0.0 ? FMath::Max(static_cast<float>(RechargeEnd - ServerTime), 0.f) : 0.f;
		float Remaining = 0.f;
		if (SecondsLeft > 0.f && Ability && Ability->RechargeTime > 0.f)
		{
			Remaining = FMath::Clamp(SecondsLeft / Ability->RechargeTime, 0.f, 1.f);
			bRecharging = true;
		}
		else if (UltimateCost > 0 && Charges == 0)
		{
			Remaining = 1.f - static_cast<float>(Points) / UltimateCost;
		}
		if (UMaterialInstanceDynamic* IconMaterial = Card.IconMaterial.Get())
		{
			IconMaterial->SetScalarParameterValue(CooldownParameter, Remaining);
		}
		if (UImage* IconImage = Card.Icon.Get(); IconImage && Card.IconMaterial.IsValid())
		{
			IconImage->SetColorAndOpacity(bUsable ? FLinearColor::White : FLinearColor(0.45f, 0.45f, 0.45f, 1.f));
		}
		SetVisible(Card.Active.Get(), bHeld || (UltimateCost > 0 && Charges > 0));
		if (UTextBlock* KeyText = Card.KeyText.Get())
		{
			// 쓸 수 있는 능력의 키는 밝게: 흐린 글은 모래 바닥 위에서 안 보인다
			KeyText->SetColorAndOpacity(FSlateColor(bHeld || bUsable ? Text : DimText));
		}
		if (UTextBlock* RechargeText = Card.RechargeText.Get())
		{
			SetVisible(RechargeText, SecondsLeft > 0.f);
			if (SecondsLeft > 0.f)
			{
				SetTextIfChanged(RechargeText, FText::AsNumber(FMath::CeilToInt(SecondsLeft)));
			}
		}
		// 점: 궁극기는 모은 포인트, 나머지는 충전 수. 폭탄은 충전이 없다
		if (UltimateCost > 0)
		{
			SetPips(Card, UltimateCost, Charges > 0 ? UltimateCost : Points);
		}
		else
		{
			SetPips(Card, Weapon->bUsesAmmo ? Weapon->MagazineSize : 0, Charges);
		}
	}

	if (bRecharging)
	{
		StartTimer(RechargeTimer, this, &ThisClass::Refresh, RechargeRedrawInterval);
	}
	else
	{
		StopTimer(RechargeTimer);
	}
}

// ---- 조준선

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
	SetSpreadTimer(0.f);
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

void UWDCrosshairWidget::HandleHitConfirmed(bool bKilled, bool bHeadshot)
{
	LastHitTime = GetWorldTime();
	bLastHitKilled = bKilled;
	bLastHitHeadshot = bHeadshot;
}

void UWDCrosshairWidget::UpdateSpread()
{
	const AWDCharacter* Character = GetCharacter();
	const AWDWeapon* Weapon = BoundWeapon.Get();
	bShowCrosshair = Character && !Character->IsDead() && Weapon && !IsScoreboardShown();
	if (!bShowCrosshair)
	{
		SetSpreadTimer(0.f);
		return;
	}

	// 조준하면 사라진다. 조준 시 자체 조준점이 보이기 때문
	const UWDFirstPersonAnimComponent* FirstPersonAnim = Character->GetFirstPersonAnim();
	const float AimAlpha = FirstPersonAnim ? FirstPersonAnim->GetAimAlpha() : (Character->IsAiming() ? 1.f : 0.f);
	Opacity = 1.f - AimAlpha;

	// 근접/투척 무기는 퍼짐이 없다. 점이 시야 중심을 표시
	bDot = Weapon->SpreadAngle <= 0.f || !WDWeaponSlots::IsArmament(Weapon->Slot) || Weapon->Slot == EWDWeaponSlot::Melee;
	SpreadAngle = Weapon->GetCurrentSpreadAngle();
	const APlayerController* Controller = GetOwningPlayer();
	const float FOV = Controller && Controller->PlayerCameraManager ? Controller->PlayerCameraManager->GetFOVAngle() : 90.f;
	HalfFOV = FMath::DegreesToRadians(FMath::Clamp(FOV, 5.f, 170.f) * 0.5f);

	const bool bBlooming = Weapon->GetSpreadBloom(GetWorldTime()) > 0.f;
	const bool bAimMoving = AimAlpha > 0.f && AimAlpha < 1.f;
	const UCharacterMovementComponent* Movement = Character->GetCharacterMovement();
	const bool bMoving = Movement && (Movement->IsFalling() || !Movement->Velocity.IsNearlyZero(1.f));
	if (bDot)
	{
		SetSpreadTimer(0.f);
	}
	else
	{
		SetSpreadTimer(bBlooming || bAimMoving || bMoving ? SpreadUpdateInterval : SpreadIdleInterval);
	}
}

void UWDCrosshairWidget::SetSpreadTimer(float Interval)
{
	if (Interval == SpreadTimerInterval)
	{
		return;
	}
	StopTimer(SpreadTimer);
	SpreadTimerInterval = Interval;
	if (Interval > 0.f)
	{
		StartTimer(SpreadTimer, this, &ThisClass::UpdateSpread, Interval);
	}
}

int32 UWDCrosshairWidget::NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	LayerId = Super::NativePaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, LayerId, InWidgetStyle, bParentEnabled);

	const FVector2f Size = AllottedGeometry.GetLocalSize();
	const FVector2f Center = Size * 0.5f;
	constexpr float Thickness = 2.f;

	const UWDGameUserSettings* Settings = UWDGameUserSettings::Get();
	if (bShowCrosshair && Opacity > KINDA_SMALL_NUMBER && Settings)
	{
		// 퍼짐 원뿔이 화면에서 덮는 반지름. 모양은 플레이어 설정(매 프레임 그리므로 바뀌면 바로 보임)
		const float SpreadPixels = bDot ? 0.f : FMath::Tan(FMath::DegreesToRadians(SpreadAngle)) / FMath::Tan(HalfFOV) * Size.X * 0.5f;
		LayerId = WDCrosshairPainter::Paint(OutDrawElements, LayerId, AllottedGeometry, Center, Settings->GetCrosshair(), SpreadPixels, bDot, Opacity);
	}

	const double HitAge = GetWorldTime() - LastHitTime;
	if (LastHitTime >= 0.0 && HitAge <= HitMarkerLifetime)
	{
		const float Alpha = 1.f - static_cast<float>(HitAge) / FMath::Max(HitMarkerLifetime, KINDA_SMALL_NUMBER);
		// 처치 빨강, 머리 노랑, 몸통 흰색. 머리 · 처치는 더 크고 굵어 연사 중에도 구분된다
		const FLinearColor Color = bLastHitKilled ? FLinearColor(1.f, 0.2f, 0.15f, Alpha)
			: bLastHitHeadshot ? FLinearColor(1.f, 0.82f, 0.2f, Alpha) : FLinearColor(1.f, 1.f, 1.f, Alpha);
		const float Inner = 6.f;
		const float Outer = 14.f * (bLastHitKilled ? 1.3f : 1.f) * (bLastHitHeadshot ? 1.15f : 1.f);
		const float MarkerThickness = Thickness * (bLastHitHeadshot || bLastHitKilled ? 1.5f : 1.f);
		for (const FVector2f Diagonal : { FVector2f(1.f, 1.f), FVector2f(1.f, -1.f), FVector2f(-1.f, 1.f), FVector2f(-1.f, -1.f) })
		{
			const FVector2f Direction = Diagonal.GetSafeNormal();
			WDUIStyle::DrawLine(OutDrawElements, LayerId, AllottedGeometry, Center + Direction * Inner, Center + Direction * Outer, Color, MarkerThickness);
		}
	}
	return LayerId;
}

// ---- 스코프

namespace WDScope
{
	/**
	 * Center 둘레의 호. 각도(라디안)는 화면 위쪽이 0, 시계 방향. 안쪽 · 바깥쪽 색 사이를 반지름 방향으로 섞고,
	 * 양 끝 Taper(호 길이 대비 비율)만큼은 투명으로 흐려진다.
	 */
	void DrawArc(FSlateWindowElementList& Out, int32 Layer, const FGeometry& Geometry, const FVector2f& Center, float InnerRadius, float OuterRadius,
		float StartAngle, float EndAngle, const FLinearColor& InnerColor, const FLinearColor& OuterColor, int32 Segments, float Taper = 0.f)
	{
		const FSlateRenderTransform& Transform = Geometry.GetAccumulatedRenderTransform();
		const FSlateResourceHandle Resource = FSlateApplication::Get().GetRenderer()->GetResourceHandle(*FCoreStyle::Get().GetBrush(TEXT("WhiteBrush")));

		TArray<FSlateVertex> Vertices;
		Vertices.Reserve((Segments + 1) * 2);
		TArray<SlateIndex> Indices;
		Indices.Reserve(Segments * 6);
		for (int32 Index = 0; Index <= Segments; ++Index)
		{
			const float Along = static_cast<float>(Index) / Segments;
			const float Angle = FMath::Lerp(StartAngle, EndAngle, Along);
			const FVector2f Direction(FMath::Sin(Angle), -FMath::Cos(Angle));
			const float EndFade = Taper > 0.f ? FMath::SmoothStep(0.f, Taper, FMath::Min(Along, 1.f - Along)) : 1.f;
			FLinearColor Inner = InnerColor;
			FLinearColor Outer = OuterColor;
			Inner.A *= EndFade;
			Outer.A *= EndFade;
			Vertices.Add(FSlateVertex::Make(Transform, Center + Direction * InnerRadius, FVector2f(0.5f), Inner.ToFColor(true)));
			Vertices.Add(FSlateVertex::Make(Transform, Center + Direction * OuterRadius, FVector2f(0.5f), Outer.ToFColor(true)));
			if (Index < Segments)
			{
				const SlateIndex Base = static_cast<SlateIndex>(Index * 2);
				Indices.Append({ Base, static_cast<SlateIndex>(Base + 1), static_cast<SlateIndex>(Base + 2),
					static_cast<SlateIndex>(Base + 2), static_cast<SlateIndex>(Base + 1), static_cast<SlateIndex>(Base + 3) });
			}
		}
		FSlateDrawElement::MakeCustomVerts(Out, Layer, Resource, Vertices, Indices, nullptr, 0, 0);
	}

	/** Center 둘레의 고리. 안쪽 · 바깥쪽 색 사이를 반지름 방향으로 섞는다. */
	void DrawRing(FSlateWindowElementList& Out, int32 Layer, const FGeometry& Geometry, const FVector2f& Center, float InnerRadius, float OuterRadius,
		const FLinearColor& InnerColor, const FLinearColor& OuterColor)
	{
		DrawArc(Out, Layer, Geometry, Center, InnerRadius, OuterRadius, 0.f, UE_TWO_PI, InnerColor, OuterColor, 96);
	}

	/** 화면 가장자리 빛: 대각선 절반 × InnerFraction에서 투명으로 시작해 모서리 조금 앞에서 Edge로 다 찬다. */
	void DrawEdgeGlow(FSlateWindowElementList& Out, int32 Layer, const FGeometry& Geometry, float InnerFraction, const FLinearColor& Edge)
	{
		const FVector2f Size = Geometry.GetLocalSize();
		const float Corner = Size.Size() * 0.5f;
		const float Inner = Corner * InnerFraction;
		const float Full = FMath::Max(Corner * 0.9f, Inner + 1.f);
		const FLinearColor Clear(Edge.R, Edge.G, Edge.B, 0.f);
		DrawRing(Out, Layer, Geometry, Size * 0.5f, Inner, Full, Clear, Edge);
		DrawRing(Out, Layer, Geometry, Size * 0.5f, Full, Corner, Edge, Edge);
	}
}

void UWDScopeWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();
	SetVisibility(ESlateVisibility::Collapsed);
}

void UWDScopeWidget::OnCharacterChanged(AWDCharacter* OldCharacter, AWDCharacter* NewCharacter)
{
	if (UWDFirstPersonAnimComponent* FirstPersonAnim = OldCharacter ? OldCharacter->GetFirstPersonAnim() : nullptr)
	{
		FirstPersonAnim->OnScopedChanged.RemoveAll(this);
	}
	if (UWDFirstPersonAnimComponent* FirstPersonAnim = NewCharacter ? NewCharacter->GetFirstPersonAnim() : nullptr)
	{
		FirstPersonAnim->OnScopedChanged.AddUObject(this, &ThisClass::HandleScopedChanged);
	}
	HandleScopedChanged();
}

void UWDScopeWidget::OnGameStateChanged(AWDGameState* OldGameState, AWDGameState* NewGameState)
{
	if (OldGameState)
	{
		OldGameState->OnPhaseChanged.RemoveAll(this);
	}
	if (NewGameState)
	{
		NewGameState->OnPhaseChanged.AddUObject(this, &ThisClass::HandlePhaseChanged);
	}
	RefreshStage();
}

void UWDScopeWidget::HandlePhaseChanged(AWDGameState* ChangedGameState)
{
	RefreshStage();
}

void UWDScopeWidget::RefreshStage()
{
	const AWDGameState* WDGameState = GetWDGameState();
	const bool bMatchOver = WDGameState && WDGameState->GetMatchState() == MatchState::WaitingPostMatch;
	AWDMenuStage* Stage = bMatchOver ? AWDMenuStage::FindStage(GetWorld(), EWDMenuStageLineup::Victory) : nullptr;
	if (BoundStage.Get() != Stage)
	{
		if (AWDMenuStage* Old = BoundStage.Get())
		{
			Old->OnHighlightChanged.RemoveAll(this);
		}
		BoundStage = Stage;
		if (Stage)
		{
			Stage->OnHighlightChanged.AddUObject(this, &ThisClass::HandleHighlightChanged);
		}
	}
	HandleHighlightChanged();
}

void UWDScopeWidget::HandleHighlightChanged()
{
	const AWDHighlightReplay* Replay = BoundStage.IsValid() ? BoundStage->GetHighlightReplay() : nullptr;
	SetHighlightSubject(Replay ? Replay->GetFirstPersonSubject() : nullptr);
}

void UWDScopeWidget::SetHighlightSubject(AWDCharacter* Subject)
{
	if (HighlightSubject.Get() != Subject)
	{
		if (UWDFirstPersonAnimComponent* FirstPersonAnim = HighlightSubject.IsValid() ? HighlightSubject->GetFirstPersonAnim() : nullptr)
		{
			FirstPersonAnim->OnScopedChanged.RemoveAll(this);
		}
		HighlightSubject = Subject;
		if (UWDFirstPersonAnimComponent* FirstPersonAnim = Subject ? Subject->GetFirstPersonAnim() : nullptr)
		{
			FirstPersonAnim->OnScopedChanged.AddUObject(this, &ThisClass::HandleScopedChanged);
		}
	}
	// 재생이 끝나면 스코프를 낀 채 모형이 먼저 사라져(약한 포인터가 이미 null) 바뀐 것이 없어 보여도 다시 판단한다
	HandleScopedChanged();
}

void UWDScopeWidget::HandleScopedChanged()
{
	const AWDCharacter* Character = HighlightSubject.IsValid() ? HighlightSubject.Get() : GetCharacter();
	const UWDFirstPersonAnimComponent* FirstPersonAnim = Character ? Character->GetFirstPersonAnim() : nullptr;
	const bool bScoped = FirstPersonAnim && FirstPersonAnim->IsScoped();
	if (bScoped)
	{
		ScopedTime = GetWorldTime();
	}
	SetVisibility(bScoped ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
}

int32 UWDScopeWidget::NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	LayerId = Super::NativePaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, LayerId, InWidgetStyle, bParentEnabled);

	const FVector2f Size = AllottedGeometry.GetLocalSize();
	const FVector2f Center = Size * 0.5f;
	const float Radius = Size.Y * LensDiameter * 0.5f;
	const FLinearColor Black = FLinearColor::Black;
	const FLinearColor Clear(0.f, 0.f, 0.f, 0.f);

	// 렌즈 밖은 화면 끝까지 덮고, 가장자리 안쪽은 조금 어둡게 번진다
	WDScope::DrawRing(OutDrawElements, LayerId, AllottedGeometry, Center, Radius, Size.Size(), Black, Black);
	WDScope::DrawRing(OutDrawElements, LayerId, AllottedGeometry, Center, Radius * 0.9f, Radius, Clear, FLinearColor(0.f, 0.f, 0.f, 0.85f));

	// 바깥은 굵은 기둥, 안쪽은 가는 선과 눈금, 중심은 비운다
	const FLinearColor LineColor(0.f, 0.f, 0.f, 0.9f);
	constexpr float CenterGap = 6.f;
	const float PostStart = Radius * 0.55f;
	for (const FVector2f Direction : { FVector2f(1.f, 0.f), FVector2f(-1.f, 0.f), FVector2f(0.f, 1.f), FVector2f(0.f, -1.f) })
	{
		WDUIStyle::DrawLine(OutDrawElements, LayerId, AllottedGeometry, Center + Direction * PostStart, Center + Direction * Radius, LineColor, 6.f);
		WDUIStyle::DrawLine(OutDrawElements, LayerId, AllottedGeometry, Center + Direction * CenterGap, Center + Direction * PostStart, LineColor, 1.5f);
		const FVector2f Across(-Direction.Y, Direction.X);
		for (int32 Mark = 1; Mark <= 4; ++Mark)
		{
			const FVector2f At = Center + Direction * (Radius * 0.11f * Mark);
			const float HalfLength = Mark % 2 == 0 ? 8.f : 4.f;
			WDUIStyle::DrawLine(OutDrawElements, LayerId, AllottedGeometry, At - Across * HalfLength, At + Across * HalfLength, LineColor, 1.5f);
		}
	}
	WDUIStyle::DrawBox(OutDrawElements, LayerId, AllottedGeometry, Center - FVector2f(1.5f), FVector2f(3.f), FLinearColor(1.f, 0.15f, 0.1f, 0.9f));

	// 들자마자 렌즈가 검은 데서 밝아진다. HUD는 매 프레임 다시 그려지므로 타이머 없이 시간으로 계산한다
	const float FadeAge = static_cast<float>(GetWorldTime() - ScopedTime);
	if (FadeInTime > 0.f && FadeAge < FadeInTime)
	{
		WDUIStyle::DrawBox(OutDrawElements, LayerId + 1, AllottedGeometry, FVector2f::ZeroVector, Size, FLinearColor(0.f, 0.f, 0.f, 1.f - FadeAge / FadeInTime));
		++LayerId;
	}
	return LayerId;
}

// ---- 시야 좁힘

void UWDNearsightWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();
	SetVisibility(ESlateVisibility::Collapsed);
}

void UWDNearsightWidget::OnCharacterChanged(AWDCharacter* OldCharacter, AWDCharacter* NewCharacter)
{
	if (OldCharacter)
	{
		OldCharacter->OnNearsighted.RemoveAll(this);
	}
	if (NewCharacter)
	{
		NewCharacter->OnNearsighted.AddUObject(this, &ThisClass::HandleNearsighted);
	}
	HandleNearsighted(NewCharacter);
}

float UWDNearsightWidget::GetTimeLeft() const
{
	const AWDCharacter* Character = GetCharacter();
	const UWorld* World = GetWorld();
	const AGameStateBase* GameState = World ? World->GetGameState() : nullptr;
	if (!Character || !GameState || Character->IsDead())
	{
		return 0.f;
	}
	return static_cast<float>(Character->GetNearsightedUntil() - GameState->GetServerWorldTimeSeconds());
}

void UWDNearsightWidget::HandleNearsighted(AWDCharacter* Character)
{
	const float Left = Character == GetCharacter() ? GetTimeLeft() : 0.f;
	if (Left <= 0.f)
	{
		GetWorld()->GetTimerManager().ClearTimer(HideTimer);
		SetVisibility(ESlateVisibility::Collapsed);
		return;
	}
	SetVisibility(ESlateVisibility::HitTestInvisible);
	// 늘어나면 다시 걸어 끝 시각을 맞춘다. 죽어도 다음 캐릭터 변경에서 꺼진다
	GetWorld()->GetTimerManager().SetTimer(HideTimer, FTimerDelegate::CreateWeakLambda(this, [this]() { HandleNearsighted(GetCharacter()); }), Left + 0.05f, false);
}

int32 UWDNearsightWidget::NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	LayerId = Super::NativePaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, LayerId, InWidgetStyle, bParentEnabled);

	const float Left = GetTimeLeft();
	if (Left <= 0.f)
	{
		return LayerId;
	}
	// 끝나기 전 FadeOutTime 동안 걷힌다. HUD는 매 프레임 다시 그려지므로 시간으로 계산한다
	const float Strength = FadeOutTime > 0.f ? FMath::Clamp(Left / FadeOutTime, 0.f, 1.f) : 1.f;
	const FVector2f Size = AllottedGeometry.GetLocalSize();
	const FVector2f Center = Size * 0.5f;
	const float Clear = Size.Y * ClearDiameter * 0.5f;
	const float Dark = FMath::Lerp(Size.Size() * 0.5f, Clear * 1.8f, Strength);
	const FLinearColor Shade(0.02f, 0.03f, 0.05f, 0.97f * Strength);
	WDScope::DrawRing(OutDrawElements, LayerId, AllottedGeometry, Center, Clear, Dark, FLinearColor(Shade.R, Shade.G, Shade.B, 0.f), Shade);
	WDScope::DrawRing(OutDrawElements, LayerId, AllottedGeometry, Center, Dark, Size.Size(), Shade, Shade);
	return LayerId;
}

// ---- 회복 화면

void UWDHealScreenWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();
	SetVisibility(ESlateVisibility::Collapsed);
}

void UWDHealScreenWidget::NativeDestruct()
{
	Unbind(BoundCharacter.Get());
	StopTimer(HideTimer);
	Super::NativeDestruct();
}

void UWDHealScreenWidget::OnCharacterChanged(AWDCharacter* OldCharacter, AWDCharacter* NewCharacter)
{
	Unbind(OldCharacter);
	Bind(NewCharacter);
	bHealing = false;
	HandleHealingChanged();
}

void UWDHealScreenWidget::Bind(AWDCharacter* Character)
{
	if (UWDHealCueComponent* Cue = Character ? Character->GetHealCue() : nullptr)
	{
		Cue->OnHealingChanged.AddUObject(this, &ThisClass::HandleHealingChanged);
		BoundCharacter = Character;
	}
}

void UWDHealScreenWidget::Unbind(AWDCharacter* Character)
{
	if (UWDHealCueComponent* Cue = Character ? Character->GetHealCue() : nullptr)
	{
		Cue->OnHealingChanged.RemoveAll(this);
	}
	BoundCharacter.Reset();
}

void UWDHealScreenWidget::HandleHealingChanged()
{
	const AWDCharacter* Character = GetCharacter();
	const UWDHealCueComponent* Cue = Character ? Character->GetHealCue() : nullptr;
	const bool bNow = Cue && Cue->IsHealing() && !Character->IsDead();
	if (bNow == bHealing)
	{
		return;
	}
	bHealing = bNow;
	ChangedTime = GetWorldTime();
	StopTimer(HideTimer);
	if (bHealing)
	{
		SetVisibility(ESlateVisibility::HitTestInvisible);
		return;
	}
	GetWorld()->GetTimerManager().SetTimer(HideTimer, FTimerDelegate::CreateWeakLambda(this, [this]()
	{
		SetVisibility(ESlateVisibility::Collapsed);
	}), FMath::Max(FadeOutTime, 0.01f), false);
}

int32 UWDHealScreenWidget::NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	LayerId = Super::NativePaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, LayerId, InWidgetStyle, bParentEnabled);

	// HUD는 매 프레임 다시 그려지므로 켜고 꺼진 뒤 지난 시간으로 계산한다
	const double Now = GetWorldTime();
	const float Age = static_cast<float>(Now - ChangedTime);
	const float Fade = bHealing
		? (FadeInTime > 0.f ? FMath::Clamp(Age / FadeInTime, 0.f, 1.f) : 1.f)
		: (FadeOutTime > 0.f ? 1.f - FMath::Clamp(Age / FadeOutTime, 0.f, 1.f) : 0.f);
	if (Fade <= 0.f)
	{
		return LayerId;
	}
	const float Pulse = 0.7f + 0.3f * FMath::Sin(static_cast<float>(Now) * UE_TWO_PI * PulseRate);
	WDScope::DrawEdgeGlow(OutDrawElements, LayerId, AllottedGeometry, InnerRadius, FLinearColor(Color.R, Color.G, Color.B, Color.A * Fade * Pulse));
	return LayerId;
}

// ---- 아드레날린 화면

void UWDSurgeScreenWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();
	SetVisibility(ESlateVisibility::Collapsed);
}

void UWDSurgeScreenWidget::NativeDestruct()
{
	OnCharacterChanged(BoundCharacter.Get(), nullptr);
	StopTimer(HideTimer);
	Super::NativeDestruct();
}

void UWDSurgeScreenWidget::OnCharacterChanged(AWDCharacter* OldCharacter, AWDCharacter* NewCharacter)
{
	if (AWDCharacter* Old = BoundCharacter.Get())
	{
		Old->OnSurgeChanged.RemoveAll(this);
		Old->OnDied.RemoveAll(this);
	}
	BoundCharacter = NewCharacter;
	if (NewCharacter)
	{
		NewCharacter->OnSurgeChanged.AddUObject(this, &ThisClass::HandleSurgeChanged);
		NewCharacter->OnDied.AddUObject(this, &ThisClass::HandleSurgeChanged);
	}
	StartTime = -1.0;
	HandleSurgeChanged(NewCharacter);
}

void UWDSurgeScreenWidget::HandleSurgeChanged(AWDCharacter* Character)
{
	const AWDCharacter* Current = GetCharacter();
	const float Left = Current && Character == Current ? Current->GetSurgeTimeLeft() : 0.f;
	StopTimer(HideTimer);
	if (Left <= 0.f)
	{
		SetVisibility(ESlateVisibility::Collapsed);
		return;
	}
	// 소유 클라이언트는 예측 때와 서버 복제 때 두 번 온다: 이미 켜져 있으면 번쩍임을 다시 하지 않는다(처치로 늘 때는 다시)
	if (StartTime < 0.0 || GetVisibility() == ESlateVisibility::Collapsed || GetWorldTime() - StartTime > 0.5)
	{
		StartTime = GetWorldTime();
	}
	SetVisibility(ESlateVisibility::HitTestInvisible);
	GetWorld()->GetTimerManager().SetTimer(HideTimer, FTimerDelegate::CreateWeakLambda(this, [this]() { HandleSurgeChanged(GetCharacter()); }), Left + 0.05f, false);
}

int32 UWDSurgeScreenWidget::NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	LayerId = Super::NativePaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, LayerId, InWidgetStyle, bParentEnabled);

	const AWDCharacter* Character = GetCharacter();
	const float Left = Character ? Character->GetSurgeTimeLeft() : 0.f;
	if (Left <= 0.f)
	{
		return LayerId;
	}
	// HUD는 매 프레임 다시 그려지므로 시간 · 속도로 계산한다
	const double Now = GetWorldTime();
	const float NowSeconds = static_cast<float>(Now);
	const float Fade = FadeOutTime > 0.f ? FMath::Clamp(Left / FadeOutTime, 0.f, 1.f) : 1.f;
	const float Burst = FMath::Clamp(1.f - static_cast<float>(Now - StartTime) / 0.6f, 0.f, 1.f);

	const float Phase = FMath::Frac(NowSeconds * HeartRate / 60.f);
	const float Beat = FMath::Exp(-FMath::Square(Phase / 0.08f)) + FMath::Exp(-FMath::Square((Phase - 1.f) / 0.08f));
	const float EdgeAlpha = Color.A * Fade * (0.6f + 0.4f * Beat) + 0.35f * FMath::Square(Burst);
	WDScope::DrawEdgeGlow(OutDrawElements, LayerId, AllottedGeometry, FMath::Lerp(0.55f, 0.35f, Burst), FLinearColor(Color.R, Color.G, Color.B, EdgeAlpha));

	// 속도선: 화면 가운데에서 나가는 방향으로 가장자리 근처를 흐른다. 선마다 각도 · 위상 · 길이가 다르다
	const float Speed = Character->GetVelocity().Size2D();
	const float Streak = FMath::Clamp(Speed / FullStreakSpeed, 0.f, 1.f) * Fade;
	if (Streak <= 0.01f || StreakCount <= 0)
	{
		return LayerId;
	}
	const FVector2f Size = AllottedGeometry.GetLocalSize();
	const FVector2f Center = Size * 0.5f;
	const float Corner = Size.Size() * 0.5f;
	const FRandomStream Seeds(7);
	for (int32 Index = 0; Index < StreakCount; ++Index)
	{
		const float Angle = Seeds.FRand() * UE_TWO_PI;
		const float Offset = Seeds.FRand();
		const float Rate = Seeds.FRandRange(1.2f, 2.2f);
		const float Length = Seeds.FRandRange(0.08f, 0.18f) * Corner;
		const float Travel = FMath::Frac(NowSeconds * Rate + Offset);
		// 가장자리 안쪽(대각선 절반의 0.5)에서 나와 바깥으로 빠진다
		const float From = Corner * (0.5f + 0.45f * Travel);
		const FVector2f Direction(FMath::Sin(Angle), -FMath::Cos(Angle));
		const float Alpha = 0.35f * Streak * FMath::Sin(Travel * UE_PI);
		WDUIStyle::DrawLine(OutDrawElements, LayerId, AllottedGeometry, Center + Direction * From, Center + Direction * (From + Length * Streak),
			FLinearColor(1.f, 0.75f, 0.45f, Alpha), 2.f);
	}
	return LayerId;
}

// ---- 섬광 화면

void UWDFlashScreenWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();
	SetVisibility(ESlateVisibility::Collapsed);
	AfterimageBrush.DrawAs = ESlateBrushDrawType::Image;
}

void UWDFlashScreenWidget::NativeDestruct()
{
	StopTimer(HideTimer);
	Super::NativeDestruct();
}

void UWDFlashScreenWidget::BindController(AWDPlayerController& Controller)
{
	if (UWDFlashEffectComponent* Flash = Controller.GetFlashEffect())
	{
		Flash->OnFlashed.AddUObject(this, &ThisClass::HandleFlashed);
	}
}

void UWDFlashScreenWidget::UnbindController(AWDPlayerController& Controller)
{
	if (UWDFlashEffectComponent* Flash = Controller.GetFlashEffect())
	{
		Flash->OnFlashed.RemoveAll(this);
	}
}

const UWDFlashEffectComponent* UWDFlashScreenWidget::GetFlash() const
{
	const AWDPlayerController* Controller = GetWDController();
	return Controller ? Controller->GetFlashEffect() : nullptr;
}

void UWDFlashScreenWidget::HandleFlashed()
{
	const UWDFlashEffectComponent* Flash = GetFlash();
	if (Flash && Flash->IsFlashing(GetWorldTime()))
	{
		SetVisibility(ESlateVisibility::HitTestInvisible);
		// 다 걷혔는지 가끔 다시 보고 끈다(섬광이 겹쳐 늘어날 수 있어 끝 시각 타이머 대신)
		StartTimer(HideTimer, this, &ThisClass::HandleFlashed, 0.25f);
		return;
	}
	StopTimer(HideTimer);
	SetVisibility(ESlateVisibility::Collapsed);
}

int32 UWDFlashScreenWidget::NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	LayerId = Super::NativePaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, LayerId, InWidgetStyle, bParentEnabled);

	const UWDFlashEffectComponent* Flash = GetFlash();
	const double Now = GetWorldTime();
	if (!Flash || !Flash->IsFlashing(Now))
	{
		return LayerId;
	}
	const FVector2f Size = AllottedGeometry.GetLocalSize();

	const float Whiteness = Flash->GetWhiteness(Now);
	if (Whiteness > 0.f)
	{
		WDUIStyle::DrawBox(OutDrawElements, LayerId, AllottedGeometry, FVector2f::ZeroVector, Size, FLinearColor(VeilColor.R, VeilColor.G, VeilColor.B, Whiteness));
	}

	// 흰 막 위에 반투명으로 얹으면 바랜 장면이 되고, 흰 막이 걷힌 뒤엔 실제 장면 위에 유령처럼 겹친다
	UTextureRenderTarget2D* Afterimage = Flash->GetAfterimage();
	const float Ghost = Flash->GetAfterimageOpacity(Now);
	if (Afterimage && Ghost > 0.f)
	{
		AfterimageBrush.SetResourceObject(Afterimage);
		AfterimageBrush.ImageSize = FVector2D(Afterimage->SizeX, Afterimage->SizeY);
		++LayerId;
		FSlateDrawElement::MakeBox(OutDrawElements, LayerId, AllottedGeometry.ToPaintGeometry(), &AfterimageBrush, ESlateDrawEffect::None,
			FLinearColor(AfterimageTint.R, AfterimageTint.G, AfterimageTint.B, Ghost));
	}

	FVector2D BurnAt;
	const float Burn = Flash->GetBurnOpacity(Now, BurnAt);
	if (Burn > 0.f)
	{
		++LayerId;
		const FVector2f Center(BurnAt.X * Size.X, BurnAt.Y * Size.Y);
		const float Radius = Size.Y * BurnRadius;
		const FLinearColor Core(BurnCoreColor.R, BurnCoreColor.G, BurnCoreColor.B, Burn);
		const FLinearColor Halo(BurnHaloColor.R, BurnHaloColor.G, BurnHaloColor.B, Burn * 0.35f);
		WDScope::DrawRing(OutDrawElements, LayerId, AllottedGeometry, Center, Radius * 0.6f, Radius * 2.4f, Halo, FLinearColor(Halo.R, Halo.G, Halo.B, 0.f));
		WDScope::DrawRing(OutDrawElements, LayerId, AllottedGeometry, Center, 0.f, Radius, Core, FLinearColor(Core.R, Core.G, Core.B, 0.f));
	}
	return LayerId;
}

// ---- 피해 방향 표시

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

void UWDDamageIndicatorWidget::OnPlayerStateChanged(AWDPlayerState* OldPlayerState, AWDPlayerState* NewPlayerState)
{
	if (UAbilitySystemComponent* AbilitySystem = BoundAbilitySystem.Get())
	{
		AbilitySystem->GetGameplayAttributeValueChangeDelegate(UWDAttributeSet::GetHealthAttribute()).Remove(HealthHandle);
	}
	HealthHandle.Reset();
	BoundAbilitySystem.Reset();
	if (UAbilitySystemComponent* AbilitySystem = NewPlayerState ? NewPlayerState->GetAbilitySystemComponent() : nullptr)
	{
		BoundAbilitySystem = AbilitySystem;
		HealthHandle = AbilitySystem->GetGameplayAttributeValueChangeDelegate(UWDAttributeSet::GetHealthAttribute())
			.AddUObject(this, &ThisClass::HandleHealthChanged);
	}
	RefreshLowHealth();
}

void UWDDamageIndicatorWidget::NativeDestruct()
{
	OnPlayerStateChanged(nullptr, nullptr);
	StopTimer(PruneTimer);
	Indicators.Reset();
	Super::NativeDestruct();
}

void UWDDamageIndicatorWidget::HandleDamageTaken(const FVector& SourceLocation, float Damage)
{
	// 발생원마다 표시 하나. 같은 위치의 연타는 기존 표시를 갱신하고 피해를 더한다(진하기)
	const double Now = GetWorldTime();
	FIndicator* Existing = Indicators.FindByPredicate([&SourceLocation](const FIndicator& Indicator)
	{
		return FVector::DistSquared(Indicator.SourceLocation, SourceLocation) < FMath::Square(100.f);
	});
	if (Existing)
	{
		// 지난 연타는 사라지는 만큼만 남긴다
		const float Remaining = 1.f - static_cast<float>(Now - Existing->Time) / FMath::Max(IndicatorLifetime, KINDA_SMALL_NUMBER);
		Existing->Damage = Existing->Damage * FMath::Clamp(Remaining, 0.f, 1.f) + Damage;
		Existing->SourceLocation = SourceLocation;
		Existing->Time = Now;
	}
	else
	{
		Indicators.Add({ SourceLocation, Now, Damage });
	}

	// 번쩍임은 남은 것보다 이번 것이 세면 갈아 끼운다
	const float Strength = FMath::Clamp(Damage / FullDamage, 0.35f, 1.f);
	const float Left = IsFlashing(Now) ? HitStrength * (1.f - static_cast<float>(Now - HitTime) / HitFlashTime) : 0.f;
	if (Strength >= Left)
	{
		HitTime = Now;
		HitStrength = Strength;
	}

	SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	StartTimer(PruneTimer, this, &ThisClass::PruneIndicators, WDHUD::FadeInterval);
}

void UWDDamageIndicatorWidget::HandleHealthChanged(const FOnAttributeChangeData& Data)
{
	RefreshLowHealth();
}

void UWDDamageIndicatorWidget::RefreshLowHealth()
{
	const AWDPlayerState* WDPlayerState = GetWDPlayerState();
	const UWDAttributeSet* AttributeSet = WDPlayerState ? WDPlayerState->GetAttributeSet() : nullptr;
	const float Fraction = AttributeSet && AttributeSet->GetMaxHealth() > 0.f ? AttributeSet->GetHealth() / AttributeSet->GetMaxHealth() : 1.f;
	// 죽으면(0) 끈다. 경계에서 0.4로 시작해 거의 없을 때 1
	LowHealthStrength = Fraction > 0.f && Fraction <= LowHealthFraction ? 1.f - 0.6f * Fraction / LowHealthFraction : 0.f;
	if (LowHealthStrength > 0.f)
	{
		SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	}
	else
	{
		PruneIndicators();
	}
}

bool UWDDamageIndicatorWidget::IsFlashing(double Now) const
{
	return HitTime >= 0.0 && Now - HitTime < HitFlashTime;
}

void UWDDamageIndicatorWidget::PruneIndicators()
{
	const double Now = GetWorldTime();
	Indicators.RemoveAll([this, Now](const FIndicator& Indicator) { return Now - Indicator.Time > IndicatorLifetime; });
	if (Indicators.IsEmpty() && !IsFlashing(Now))
	{
		StopTimer(PruneTimer);
		if (LowHealthStrength <= 0.f)
		{
			SetVisibility(ESlateVisibility::Collapsed);
		}
	}
}

int32 UWDDamageIndicatorWidget::NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	LayerId = Super::NativePaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, LayerId, InWidgetStyle, bParentEnabled);

	const double Now = GetWorldTime();
	const float NowSeconds = static_cast<float>(Now);

	// 체력이 적으면 두 번 뛰는 심장 박동(쿵-쿵, 쉼)으로 가장자리가 붉게 뛴다
	if (LowHealthStrength > 0.f)
	{
		const float Phase = FMath::Frac(NowSeconds * HeartRate / 60.f);
		const float Beat = FMath::Exp(-FMath::Square(Phase / 0.07f)) + 0.6f * FMath::Exp(-FMath::Square((Phase - 0.2f) / 0.07f))
			+ FMath::Exp(-FMath::Square((Phase - 1.f) / 0.07f));
		const float Alpha = LowHealthColor.A * LowHealthStrength * (0.45f + 0.55f * FMath::Min(Beat, 1.f));
		WDScope::DrawEdgeGlow(OutDrawElements, LayerId, AllottedGeometry, FMath::Lerp(0.55f, 0.4f, LowHealthStrength),
			FLinearColor(LowHealthColor.R, LowHealthColor.G, LowHealthColor.B, Alpha));
	}
	// 맞는 순간: 빨리 차올라 HitFlashTime 동안 빠진다
	if (IsFlashing(Now))
	{
		const float Age = static_cast<float>(Now - HitTime) / HitFlashTime;
		const float Alpha = HitFlashColor.A * HitStrength * FMath::Min(Age / 0.08f, 1.f) * FMath::Square(1.f - Age);
		WDScope::DrawEdgeGlow(OutDrawElements, LayerId, AllottedGeometry, FMath::Lerp(0.6f, 0.45f, HitStrength),
			FLinearColor(HitFlashColor.R, HitFlashColor.G, HitFlashColor.B, Alpha));
	}

	const APlayerController* Controller = GetOwningPlayer();
	if (Indicators.IsEmpty() || !Controller)
	{
		return LayerId;
	}

	FVector ViewLocation;
	FRotator ViewRotation;
	Controller->GetPlayerViewPoint(ViewLocation, ViewRotation);

	// 쐐기: 안쪽은 투명, 바깥으로 진해지고 바깥 끝에 밝은 테. 양 끝은 흐려진다
	const FVector2f Center = AllottedGeometry.GetLocalSize() * 0.5f;
	constexpr float InnerRadius = 120.f;
	constexpr float OuterRadius = 185.f;
	constexpr float RimWidth = 5.f;
	const FLinearColor Rim(1.f, 0.35f, 0.25f, 1.f);

	for (const FIndicator& Indicator : Indicators)
	{
		const FVector ToSource = Indicator.SourceLocation - ViewLocation;
		// 발밑 수류탄처럼 바로 그 자리의 피해는 방향이 없다. 조준선 전체에 고리를 그린다
		const bool bAround = ToSource.SizeSquared2D() < FMath::Square(50.f);
		// 정면이 0, 화면에서 시계 방향
		const float Angle = bAround ? 0.f : FMath::DegreesToRadians(FRotator::NormalizeAxis(ToSource.Rotation().Yaw - ViewRotation.Yaw));
		const float Strength = FMath::Clamp(Indicator.Damage / FullDamage, 0.4f, 1.f);
		const float HalfAngle = bAround ? UE_PI : FMath::DegreesToRadians(FMath::Lerp(16.f, 26.f, Strength));
		const int32 Segments = bAround ? 64 : 16;
		const float Taper = bAround ? 0.f : 0.3f;

		const float Life = 1.f - static_cast<float>(Now - Indicator.Time) / FMath::Max(IndicatorLifetime, KINDA_SMALL_NUMBER);
		// 처음 0.1초는 바깥으로 튀어나왔다 자리 잡는다
		const float Pop = 1.f + 0.12f * FMath::Clamp(1.f - static_cast<float>(Now - Indicator.Time) / 0.1f, 0.f, 1.f);
		const float Alpha = FMath::Clamp(Life, 0.f, 1.f) * Strength;
		FLinearColor Body = WDUIStyle::Damage;
		Body.A = 0.75f * Alpha;
		FLinearColor Clear = Body;
		Clear.A = 0.f;
		FLinearColor RimColor = Rim;
		RimColor.A = 0.9f * Alpha;

		WDScope::DrawArc(OutDrawElements, LayerId, AllottedGeometry, Center, InnerRadius * Pop, OuterRadius * Pop,
			Angle - HalfAngle, Angle + HalfAngle, Clear, Body, Segments, Taper);
		WDScope::DrawArc(OutDrawElements, LayerId, AllottedGeometry, Center, OuterRadius * Pop, (OuterRadius + RimWidth) * Pop,
			Angle - HalfAngle, Angle + HalfAngle, RimColor, RimColor, Segments, Taper);
	}
	return LayerId;
}

#undef LOCTEXT_NAMESPACE
