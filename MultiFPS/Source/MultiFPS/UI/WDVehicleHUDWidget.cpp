// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/WDVehicleHUDWidget.h"
#include "AbilitySystem/WDAttributeSet.h"
#include "Aircraft/WDAircraft.h"
#include "Blueprint/WidgetTree.h"
#include "ChaosWheeledVehicleMovementComponent.h"
#include "Character/WDCharacter.h"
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
#include "Engine/World.h"
#include "GameplayEffectTypes.h"
#include "Player/WDPlayerState.h"
#include "TimerManager.h"
#include "UI/WDUIStyle.h"
#include "Vehicle/WDVehicleHealthComponent.h"
#include "Vehicle/WDVehicleInterface.h"
#include "Vehicle/WDVehicleSeatComponent.h"
#include "Vehicle/WDWheeledVehicle.h"

// Matches the player HUD (WDUIStyle)
namespace WDVehicleHUDStyle
{
	const FLinearColor Text(0.95f, 0.95f, 0.95f);
	const FLinearColor DimText(0.65f, 0.65f, 0.65f);
	const FLinearColor Health(0.85f, 0.85f, 0.85f);
	const FLinearColor LowHealth(0.9f, 0.2f, 0.15f);
	const FLinearColor Friendly(0.4f, 0.75f, 1.f);
	const FLinearColor Warning(1.f, 0.8f, 0.2f);
	const FLinearColor Panel(0.f, 0.f, 0.f, 0.45f);
	const FLinearColor SeatFree(1.f, 1.f, 1.f, 0.15f);
	const FLinearColor SeatTaken(1.f, 1.f, 1.f, 0.7f);
	const FLinearColor BarBackground(1.f, 1.f, 1.f, 0.15f);

	constexpr float Margin = 40.f;
	constexpr float PanelWidth = 320.f;
	constexpr float PanelPadding = 10.f;
	constexpr float RowSpacing = 4.f;
	constexpr float SeatCellSize = 22.f;
	constexpr float BarHeight = 8.f;
	constexpr float LowHealthFraction = 0.3f;
	constexpr float CmPerSecToKmPerHour = 0.036f;
}

void UWDVehicleHUDWidget::SetVehicle(AActor* InVehicle)
{
	if (Vehicle.Get() == InVehicle)
	{
		return;
	}

	const bool bWasBound = bBound;
	UnbindVehicle();

	const IWDVehicleInterface* VehicleInterface = Cast<IWDVehicleInterface>(InVehicle);
	Vehicle = VehicleInterface ? InVehicle : nullptr;
	Seats = VehicleInterface ? VehicleInterface->GetVehicleSeats() : nullptr;
	Health = VehicleInterface ? VehicleInterface->GetVehicleHealth() : nullptr;

	if (VehicleNameText)
	{
		VehicleNameText->SetText(VehicleInterface ? VehicleInterface->GetVehicleDisplayName() : FText::GetEmpty());
	}

	if (bWasBound || IsConstructed())
	{
		BindVehicle();
	}
	OnVehicleAssigned(Vehicle.Get());
}

void UWDVehicleHUDWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();

	// A Blueprint subclass with its own layout already has a root
	if (WidgetTree && !WidgetTree->RootWidget)
	{
		BuildDefaultLayout();
	}
}

void UWDVehicleHUDWidget::NativeConstruct()
{
	Super::NativeConstruct();
	BindVehicle();
}

void UWDVehicleHUDWidget::NativeDestruct()
{
	UnbindVehicle();
	Super::NativeDestruct();
}

void UWDVehicleHUDWidget::BindVehicle()
{
	if (bBound || !Vehicle.IsValid())
	{
		return;
	}
	bBound = true;

	if (UWDVehicleSeatComponent* SeatComponent = Seats.Get())
	{
		SeatComponent->OnSeatsChanged.AddDynamic(this, &ThisClass::HandleSeatsChanged);
	}
	if (UWDVehicleHealthComponent* HealthComponent = Health.Get())
	{
		HealthChangedHandle = HealthComponent->GetGameplayAttributeValueChangeDelegate(UWDAttributeSet::GetHealthAttribute())
			.AddUObject(this, &ThisClass::HandleHealthChanged);
		MaxHealthChangedHandle = HealthComponent->GetGameplayAttributeValueChangeDelegate(UWDAttributeSet::GetMaxHealthAttribute())
			.AddUObject(this, &ThisClass::HandleHealthChanged);
	}

	RefreshSeats();
	RefreshHealth();
	UpdateGauges();

	if (GaugeUpdateInterval > 0.f)
	{
		if (UWorld* World = GetWorld())
		{
			World->GetTimerManager().SetTimer(GaugeTimer, this, &ThisClass::HandleGaugeTimer, GaugeUpdateInterval, true);
		}
	}
}

void UWDVehicleHUDWidget::UnbindVehicle()
{
	if (!bBound)
	{
		return;
	}
	bBound = false;

	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(GaugeTimer);
	}
	if (UWDVehicleSeatComponent* SeatComponent = Seats.Get())
	{
		SeatComponent->OnSeatsChanged.RemoveDynamic(this, &ThisClass::HandleSeatsChanged);
	}
	if (UWDVehicleHealthComponent* HealthComponent = Health.Get())
	{
		HealthComponent->GetGameplayAttributeValueChangeDelegate(UWDAttributeSet::GetHealthAttribute()).Remove(HealthChangedHandle);
		HealthComponent->GetGameplayAttributeValueChangeDelegate(UWDAttributeSet::GetMaxHealthAttribute()).Remove(MaxHealthChangedHandle);
	}
	HealthChangedHandle.Reset();
	MaxHealthChangedHandle.Reset();
}

void UWDVehicleHUDWidget::HandleSeatsChanged(UWDVehicleSeatComponent* SeatComponent)
{
	RefreshSeats();
}

void UWDVehicleHUDWidget::HandleHealthChanged(const FOnAttributeChangeData& Data)
{
	RefreshHealth();
}

void UWDVehicleHUDWidget::HandleGaugeTimer()
{
	// The vehicle can go before AWDHUD removes the widget
	if (Vehicle.IsValid())
	{
		UpdateGauges();
	}
}

int32 UWDVehicleHUDWidget::GetLocalSeatIndex() const
{
	const UWDVehicleSeatComponent* SeatComponent = Seats.Get();
	const APlayerState* LocalPlayerState = GetOwningPlayerState();
	if (!SeatComponent || !LocalPlayerState)
	{
		return INDEX_NONE;
	}
	for (int32 SeatIndex = 0; SeatIndex < SeatComponent->GetNumSeats(); ++SeatIndex)
	{
		const AWDCharacter* Occupant = SeatComponent->GetOccupant(SeatIndex);
		if (Occupant && Occupant->GetWDPlayerState() == LocalPlayerState)
		{
			return SeatIndex;
		}
	}
	return INDEX_NONE;
}

void UWDVehicleHUDWidget::RefreshSeats()
{
	const UWDVehicleSeatComponent* SeatComponent = Seats.Get();
	if (!SeatBox || !SeatComponent)
	{
		return;
	}

	const int32 NumSeats = SeatComponent->GetNumSeats();
	if (SeatCells.Num() != NumSeats)
	{
		SeatBox->ClearChildren();
		SeatCells.Reset();
		for (int32 SeatIndex = 0; SeatIndex < NumSeats; ++SeatIndex)
		{
			USizeBox* Cell = WidgetTree->ConstructWidget<USizeBox>();
			Cell->SetWidthOverride(WDVehicleHUDStyle::SeatCellSize);
			Cell->SetHeightOverride(WDVehicleHUDStyle::SeatCellSize);

			UBorder* Background = WidgetTree->ConstructWidget<UBorder>();
			Background->SetHorizontalAlignment(HAlign_Center);
			Background->SetVerticalAlignment(VAlign_Center);
			Background->SetPadding(FMargin(0.f));
			// The number is the key that switches to the seat
			UTextBlock* Number = MakeText(11, WDVehicleHUDStyle::Text);
			Number->SetText(FText::AsNumber(SeatIndex + 1));
			Background->SetContent(Number);
			Cell->SetContent(Background);

			if (UHorizontalBoxSlot* CellSlot = SeatBox->AddChildToHorizontalBox(Cell))
			{
				CellSlot->SetPadding(FMargin(SeatIndex > 0 ? 3.f : 0.f, 0.f, 0.f, 0.f));
				CellSlot->SetVerticalAlignment(VAlign_Center);
			}
			SeatCells.Add(Background);
		}
	}

	const int32 LocalSeat = GetLocalSeatIndex();
	for (int32 SeatIndex = 0; SeatIndex < SeatCells.Num(); ++SeatIndex)
	{
		const bool bLocal = SeatIndex == LocalSeat;
		const bool bTaken = SeatComponent->GetOccupant(SeatIndex) != nullptr;
		const FLinearColor Fill = bLocal ? WDVehicleHUDStyle::Friendly : (bTaken ? WDVehicleHUDStyle::SeatTaken : WDVehicleHUDStyle::SeatFree);
		SeatCells[SeatIndex]->SetBrushColor(Fill);
		if (UTextBlock* Number = Cast<UTextBlock>(SeatCells[SeatIndex]->GetContent()))
		{
			Number->SetColorAndOpacity(FSlateColor(bLocal || bTaken ? FLinearColor::Black : WDVehicleHUDStyle::Text));
		}
	}
}

void UWDVehicleHUDWidget::RefreshHealth()
{
	const UWDVehicleHealthComponent* HealthComponent = Health.Get();
	if (!HealthComponent)
	{
		return;
	}

	const float MaxHealth = HealthComponent->GetMaxHealth();
	const float CurrentHealth = HealthComponent->GetHealth();
	const float Fraction = MaxHealth > 0.f ? FMath::Clamp(CurrentHealth / MaxHealth, 0.f, 1.f) : 0.f;
	const FLinearColor Color = Fraction <= WDVehicleHUDStyle::LowHealthFraction ? WDVehicleHUDStyle::LowHealth : WDVehicleHUDStyle::Health;

	if (HealthBar)
	{
		HealthBar->SetPercent(Fraction);
		HealthBar->SetFillColorAndOpacity(Color);
	}
	if (HealthText)
	{
		SetIntText(HealthText, FMath::CeilToInt(CurrentHealth), ShownHealth);
		HealthText->SetColorAndOpacity(FSlateColor(Color));
	}
}

void UWDVehicleHUDWidget::SetIntText(UTextBlock* Text, int32 Value, int32& ShownValue, FText (*Format)(int32))
{
	if (Text && Value != ShownValue)
	{
		ShownValue = Value;
		Text->SetText(Format ? Format(Value) : FText::AsNumber(Value));
	}
}

void UWDVehicleHUDWidget::BuildDefaultLayout()
{
	using namespace WDVehicleHUDStyle;

	UCanvasPanel* Root = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("Root"));
	WidgetTree->RootWidget = Root;

	UBorder* Background = WidgetTree->ConstructWidget<UBorder>();
	Background->SetBrushColor(Panel);
	Background->SetPadding(FMargin(PanelPadding));
	// Bottom centre, clear of the vitals on the left and the weapon on the right
	if (UCanvasPanelSlot* PanelSlot = Root->AddChildToCanvas(Background))
	{
		PanelSlot->SetAnchors(FAnchors(0.5f, 1.f));
		PanelSlot->SetAlignment(FVector2D(0.5f, 1.f));
		PanelSlot->SetPosition(FVector2D(0.f, -Margin));
		PanelSlot->SetAutoSize(true);
	}

	// Fixed width so the panel does not shift as the readouts change
	USizeBox* Width = WidgetTree->ConstructWidget<USizeBox>();
	Width->SetWidthOverride(PanelWidth);
	Background->SetContent(Width);

	UVerticalBox* Rows = WidgetTree->ConstructWidget<UVerticalBox>();
	Width->SetContent(Rows);

	// Name and seats
	UHorizontalBox* Header = WidgetTree->ConstructWidget<UHorizontalBox>();
	VehicleNameText = MakeText(14, Text);
	if (UHorizontalBoxSlot* NameSlot = Header->AddChildToHorizontalBox(VehicleNameText))
	{
		NameSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		NameSlot->SetVerticalAlignment(VAlign_Center);
	}
	SeatBox = WidgetTree->ConstructWidget<UHorizontalBox>();
	if (UHorizontalBoxSlot* SeatSlot = Header->AddChildToHorizontalBox(SeatBox))
	{
		SeatSlot->SetVerticalAlignment(VAlign_Center);
	}
	Rows->AddChildToVerticalBox(Header);

	UVerticalBox* Gauges = WidgetTree->ConstructWidget<UVerticalBox>();
	if (UVerticalBoxSlot* GaugeSlot = Rows->AddChildToVerticalBox(Gauges))
	{
		GaugeSlot->SetPadding(FMargin(0.f, RowSpacing * 2.f));
	}
	BuildDefaultGauges(Gauges);

	// Health: number, then the bar
	UHorizontalBox* HealthRow = WidgetTree->ConstructWidget<UHorizontalBox>();
	HealthText = MakeText(16, WDVehicleHUDStyle::Health);
	HealthText->SetMinDesiredWidth(48.f);
	if (UHorizontalBoxSlot* TextSlot = HealthRow->AddChildToHorizontalBox(HealthText))
	{
		TextSlot->SetVerticalAlignment(VAlign_Center);
	}
	USizeBox* BarHeightBox = WidgetTree->ConstructWidget<USizeBox>();
	BarHeightBox->SetHeightOverride(BarHeight * 1.5f);
	HealthBar = MakeBar(WDVehicleHUDStyle::Health);
	BarHeightBox->SetContent(HealthBar);
	if (UHorizontalBoxSlot* BarSlot = HealthRow->AddChildToHorizontalBox(BarHeightBox))
	{
		BarSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		BarSlot->SetVerticalAlignment(VAlign_Center);
	}
	Rows->AddChildToVerticalBox(HealthRow);
}

UTextBlock* UWDVehicleHUDWidget::MakeText(int32 FontSize, const FLinearColor& Color)
{
	UTextBlock* Text = WidgetTree->ConstructWidget<UTextBlock>();
	FSlateFontInfo Font = Text->GetFont();
	Font.Size = FontSize;
	Text->SetFont(Font);
	Text->SetColorAndOpacity(FSlateColor(Color));
	return Text;
}

UProgressBar* UWDVehicleHUDWidget::MakeBar(const FLinearColor& Color)
{
	UProgressBar* Bar = WidgetTree->ConstructWidget<UProgressBar>();
	FProgressBarStyle Style = Bar->GetWidgetStyle();
	Style.BackgroundImage = FSlateColorBrush(WDVehicleHUDStyle::BarBackground);
	Style.FillImage = FSlateColorBrush(FLinearColor::White);
	Bar->SetWidgetStyle(Style);
	Bar->SetFillColorAndOpacity(Color);
	Bar->SetPercent(0.f);
	return Bar;
}

UTextBlock* UWDVehicleHUDWidget::AddGaugeRow(UPanelWidget* Container, const FText& Label)
{
	UHorizontalBox* Row = WidgetTree->ConstructWidget<UHorizontalBox>();
	UTextBlock* LabelText = MakeText(11, WDVehicleHUDStyle::DimText);
	LabelText->SetText(Label);
	if (UHorizontalBoxSlot* LabelSlot = Row->AddChildToHorizontalBox(LabelText))
	{
		LabelSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		LabelSlot->SetVerticalAlignment(VAlign_Center);
	}
	UTextBlock* Value = MakeText(16, WDVehicleHUDStyle::Text);
	Value->SetJustification(ETextJustify::Right);
	if (UHorizontalBoxSlot* ValueSlot = Row->AddChildToHorizontalBox(Value))
	{
		ValueSlot->SetVerticalAlignment(VAlign_Center);
	}
	if (UVerticalBoxSlot* RowSlot = Cast<UVerticalBoxSlot>(Container->AddChild(Row)))
	{
		RowSlot->SetPadding(FMargin(0.f, WDVehicleHUDStyle::RowSpacing * 0.5f));
	}
	return Value;
}

UProgressBar* UWDVehicleHUDWidget::AddBarRow(UPanelWidget* Container, const FText& Label, const FLinearColor& Color)
{
	UHorizontalBox* Row = WidgetTree->ConstructWidget<UHorizontalBox>();
	UTextBlock* LabelText = MakeText(11, WDVehicleHUDStyle::DimText);
	LabelText->SetText(Label);
	LabelText->SetMinDesiredWidth(60.f);
	if (UHorizontalBoxSlot* LabelSlot = Row->AddChildToHorizontalBox(LabelText))
	{
		LabelSlot->SetVerticalAlignment(VAlign_Center);
	}
	USizeBox* BarHeightBox = WidgetTree->ConstructWidget<USizeBox>();
	BarHeightBox->SetHeightOverride(WDVehicleHUDStyle::BarHeight);
	UProgressBar* Bar = MakeBar(Color);
	BarHeightBox->SetContent(Bar);
	if (UHorizontalBoxSlot* BarSlot = Row->AddChildToHorizontalBox(BarHeightBox))
	{
		BarSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		BarSlot->SetVerticalAlignment(VAlign_Center);
	}
	if (UVerticalBoxSlot* RowSlot = Cast<UVerticalBoxSlot>(Container->AddChild(Row)))
	{
		RowSlot->SetPadding(FMargin(0.f, WDVehicleHUDStyle::RowSpacing * 0.5f));
	}
	return Bar;
}

// ---------------------------------------------------------------------------------------------------------------------
// Ground vehicle

void UWDGroundVehicleHUDWidget::BuildDefaultGauges(UPanelWidget* Container)
{
	SpeedText = AddGaugeRow(Container, NSLOCTEXT("WDVehicleHUD", "Speed", "SPEED"));
	GearText = AddGaugeRow(Container, NSLOCTEXT("WDVehicleHUD", "Gear", "GEAR"));
	RPMBar = AddBarRow(Container, NSLOCTEXT("WDVehicleHUD", "RPM", "RPM"), WDVehicleHUDStyle::Warning);
}

void UWDGroundVehicleHUDWidget::UpdateGauges()
{
	const AWDWheeledVehicle* WheeledVehicle = Cast<AWDWheeledVehicle>(GetVehicle());
	if (!WheeledVehicle)
	{
		return;
	}

	// From the replicated body, so passengers see the same speed as the driver
	const float ForwardSpeed = FVector::DotProduct(WheeledVehicle->GetVelocity(), WheeledVehicle->GetActorForwardVector());
	SetIntText(SpeedText, FMath::RoundToInt(FMath::Abs(ForwardSpeed) * WDVehicleHUDStyle::CmPerSecToKmPerHour), ShownSpeed, &WDUIStyle::FormatSpeed);

	const UChaosWheeledVehicleMovementComponent* Movement = WheeledVehicle->GetChaosMovement();
	if (!Movement)
	{
		return;
	}

	const int32 Gear = Movement->GetCurrentGear();
	if (GearText && Gear != ShownGear)
	{
		ShownGear = Gear;
		GearText->SetText(Gear < 0 ? NSLOCTEXT("WDVehicleHUD", "Reverse", "R") : (Gear == 0 ? NSLOCTEXT("WDVehicleHUD", "Neutral", "N") : FText::AsNumber(Gear)));
	}

	const float MaxRPM = Movement->GetEngineMaxRotationSpeed();
	const int32 RPMPercent = MaxRPM > 0.f ? FMath::Clamp(FMath::RoundToInt(Movement->GetEngineRotationSpeed() / MaxRPM * 100.f), 0, 100) : 0;
	if (RPMBar && RPMPercent != ShownRPM)
	{
		ShownRPM = RPMPercent;
		RPMBar->SetPercent(RPMPercent / 100.f);
	}
}

// ---------------------------------------------------------------------------------------------------------------------
// Aircraft

void UWDAircraftHUDWidget::BuildDefaultGauges(UPanelWidget* Container)
{
	SpeedText = AddGaugeRow(Container, NSLOCTEXT("WDVehicleHUD", "Airspeed", "AIRSPEED"));
	AltitudeText = AddGaugeRow(Container, NSLOCTEXT("WDVehicleHUD", "Altitude", "ALTITUDE"));
	ClimbText = AddGaugeRow(Container, NSLOCTEXT("WDVehicleHUD", "Climb", "CLIMB"));
	ThrottleText = AddGaugeRow(Container, NSLOCTEXT("WDVehicleHUD", "Throttle", "THROTTLE"));
	EngineBar = AddBarRow(Container, NSLOCTEXT("WDVehicleHUD", "Engine", "ENGINE"), WDVehicleHUDStyle::Warning);

	StallText = MakeText(16, WDVehicleHUDStyle::LowHealth);
	StallText->SetText(NSLOCTEXT("WDVehicleHUD", "Stall", "STALL"));
	StallText->SetJustification(ETextJustify::Center);
	Container->AddChild(StallText);
}

void UWDAircraftHUDWidget::UpdateGauges()
{
	const AWDAircraft* Aircraft = Cast<AWDAircraft>(GetVehicle());
	if (!Aircraft)
	{
		return;
	}

	const FVector Velocity = Aircraft->GetVelocity();
	SetIntText(SpeedText, FMath::RoundToInt(Velocity.Size() * WDVehicleHUDStyle::CmPerSecToKmPerHour), ShownSpeed, &WDUIStyle::FormatSpeed);

	// Height of the hull's underside above whatever is below it
	float Altitude = -1.f;
	if (UWorld* World = GetWorld())
	{
		const FVector Start = Aircraft->GetActorLocation();
		const FVector End = Start - FVector(0.f, 0.f, AltitudeTraceDistance);
		FCollisionQueryParams Params(SCENE_QUERY_STAT(WDVehicleHUDAltitude), false, Aircraft);
		TArray<AActor*> Riders;
		Aircraft->GetAttachedActors(Riders);
		Params.AddIgnoredActors(Riders);
		FHitResult Hit;
		if (World->LineTraceSingleByChannel(Hit, Start, End, ECC_Visibility, Params))
		{
			const float HullHalfHeight = Aircraft->GetRootComponent() ? Aircraft->GetRootComponent()->Bounds.BoxExtent.Z : 0.f;
			Altitude = FMath::Max(0.f, Hit.Distance - HullHalfHeight);
		}
	}
	const int32 AltitudeMetres = Altitude >= 0.f ? FMath::RoundToInt(Altitude / 100.f) : MIN_int32;
	if (AltitudeText && AltitudeMetres != ShownAltitude)
	{
		ShownAltitude = AltitudeMetres;
		AltitudeText->SetText(AltitudeMetres == MIN_int32 ? NSLOCTEXT("WDUnits", "AltitudeUnknown", "--- m") : WDUIStyle::FormatAltitude(AltitudeMetres));
	}

	const int32 ClimbTenths = FMath::RoundToInt(Velocity.Z / 10.f);
	if (ClimbText && ClimbTenths != ShownClimb)
	{
		ShownClimb = ClimbTenths;
		ClimbText->SetText(WDUIStyle::FormatClimbRate(ClimbTenths / 10.f));
	}

	const int32 EnginePercent = FMath::RoundToInt(Aircraft->GetEngineSpool() * 100.f);
	if (EngineBar && EnginePercent != ShownEngine)
	{
		ShownEngine = EnginePercent;
		EngineBar->SetPercent(EnginePercent / 100.f);
	}

	const bool bPilot = Aircraft->IsLocallyControlled();
	if (ThrottleText)
	{
		if (bPilot != bShowingThrottle)
		{
			bShowingThrottle = bPilot;
			// The throttle row is the value's parent
			UWidget* Row = ThrottleText->GetParent() ? static_cast<UWidget*>(ThrottleText->GetParent()) : ThrottleText.Get();
			Row->SetVisibility(bPilot ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed);
		}
		if (bPilot)
		{
			SetIntText(ThrottleText, FMath::RoundToInt(Aircraft->GetThrottleInput() * 100.f), ShownThrottle, &WDUIStyle::FormatPercent);
		}
	}

	const float StallSpeed = Aircraft->GetStallSpeed();
	const float ForwardSpeed = FVector::DotProduct(Velocity, Aircraft->GetActorForwardVector());
	const bool bAirborne = Altitude < 0.f || Altitude > StallWarningMinAltitude;
	const bool bStall = StallSpeed > 0.f && bAirborne && ForwardSpeed < StallSpeed;
	if (StallText && bStall != bShowingStall)
	{
		bShowingStall = bStall;
		StallText->SetVisibility(bStall ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed);
	}
}
