// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "WDVehicleHUDWidget.generated.h"

class UBorder;
class UHorizontalBox;
class UPanelWidget;
class UProgressBar;
class UTextBlock;
class UVerticalBox;
class UWDVehicleHealthComponent;
class UWDVehicleSeatComponent;
struct FOnAttributeChangeData;

/**
 * Vehicle panel shown while the local player is aboard: name, seats, health and the gauges a subclass adds.
 * AWDHUD creates it when the player gets in and removes it when they get out; the vehicle names the class
 * through IWDVehicleInterface.
 *
 * Nothing here ticks. Seats and health update from the vehicle's events. Only values that change continuously
 * (speed, engine, altitude) are read, on a timer at GaugeUpdateInterval that runs while the widget is on screen,
 * and text is only set when the shown value changes.
 *
 * Without a designer layout the widget builds a default one in code. A Blueprint subclass can supply its own
 * layout instead and bind any of the BindWidgetOptional widgets by name.
 */
UCLASS(Abstract, meta = (DisableNativeTick))
class MULTIFPS_API UWDVehicleHUDWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	/** Vehicle must implement IWDVehicleInterface. */
	void SetVehicle(AActor* InVehicle);
	AActor* GetVehicle() const { return Vehicle.Get(); }

protected:
	virtual void NativeOnInitialized() override;
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;

	/** Adds this vehicle type's gauges to the default layout. */
	virtual void BuildDefaultGauges(UPanelWidget* Container) {}

	/** Reads the continuous values. Called on the gauge timer and once when the vehicle is set. */
	virtual void UpdateGauges() {}

	/** The vehicle was assigned, for Blueprint layouts. */
	UFUNCTION(BlueprintImplementableEvent, Category = "Vehicle HUD")
	void OnVehicleAssigned(AActor* NewVehicle);

	/** Seat index of the local player, or INDEX_NONE. */
	int32 GetLocalSeatIndex() const;
	UWDVehicleSeatComponent* GetSeats() const { return Seats.Get(); }

	// Helpers for building the default layout
	UTextBlock* MakeText(int32 FontSize, const FLinearColor& Color);
	UProgressBar* MakeBar(const FLinearColor& Color);
	/** A row with a dim label and a value text, added to Container; returns the value text. */
	UTextBlock* AddGaugeRow(UPanelWidget* Container, const FText& Label);
	/** A row with a dim label and a bar, added to Container; returns the bar. */
	UProgressBar* AddBarRow(UPanelWidget* Container, const FText& Label, const FLinearColor& Color);

	/** Sets Text only when the value differs from the one shown, so unchanged readouts do no work. Format adds the unit; none shows the bare number. */
	static void SetIntText(UTextBlock* Text, int32 Value, int32& ShownValue, FText (*Format)(int32) = nullptr);

	/** Seconds between gauge reads. 0 reads them only once. */
	UPROPERTY(EditDefaultsOnly, Category = "Vehicle HUD", meta = (ClampMin = "0", Units = "s"))
	float GaugeUpdateInterval = 0.1f;

	UPROPERTY(BlueprintReadOnly, Category = "Vehicle HUD", meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> VehicleNameText;

	/** One numbered box per seat; the number is the key that switches to it. */
	UPROPERTY(BlueprintReadOnly, Category = "Vehicle HUD", meta = (BindWidgetOptional))
	TObjectPtr<UHorizontalBox> SeatBox;

	UPROPERTY(BlueprintReadOnly, Category = "Vehicle HUD", meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> HealthText;

	UPROPERTY(BlueprintReadOnly, Category = "Vehicle HUD", meta = (BindWidgetOptional))
	TObjectPtr<UProgressBar> HealthBar;

private:
	void BuildDefaultLayout();

	void BindVehicle();
	void UnbindVehicle();

	UFUNCTION()
	void HandleSeatsChanged(UWDVehicleSeatComponent* SeatComponent);
	void HandleHealthChanged(const FOnAttributeChangeData& Data);
	void HandleGaugeTimer();

	void RefreshSeats();
	void RefreshHealth();

	TWeakObjectPtr<AActor> Vehicle;
	TWeakObjectPtr<UWDVehicleSeatComponent> Seats;
	TWeakObjectPtr<UWDVehicleHealthComponent> Health;

	/** Background of each box in SeatBox, recoloured when the seats change. */
	UPROPERTY(Transient)
	TArray<TObjectPtr<UBorder>> SeatCells;

	FDelegateHandle HealthChangedHandle;
	FDelegateHandle MaxHealthChangedHandle;
	FTimerHandle GaugeTimer;
	bool bBound = false;

	int32 ShownHealth = INDEX_NONE;
};

/** Speed, gear and engine revs. */
UCLASS(meta = (DisableNativeTick))
class MULTIFPS_API UWDGroundVehicleHUDWidget : public UWDVehicleHUDWidget
{
	GENERATED_BODY()

protected:
	virtual void BuildDefaultGauges(UPanelWidget* Container) override;
	virtual void UpdateGauges() override;

	UPROPERTY(BlueprintReadOnly, Category = "Vehicle HUD", meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> SpeedText;

	UPROPERTY(BlueprintReadOnly, Category = "Vehicle HUD", meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> GearText;

	UPROPERTY(BlueprintReadOnly, Category = "Vehicle HUD", meta = (BindWidgetOptional))
	TObjectPtr<UProgressBar> RPMBar;

private:
	int32 ShownSpeed = INDEX_NONE;
	int32 ShownGear = MIN_int32;
	/** Revs in percent, so the bar moves in whole steps. */
	int32 ShownRPM = INDEX_NONE;
};

/** Airspeed, height above ground, climb rate, engine and throttle, and a stall warning. */
UCLASS(meta = (DisableNativeTick))
class MULTIFPS_API UWDAircraftHUDWidget : public UWDVehicleHUDWidget
{
	GENERATED_BODY()

protected:
	virtual void BuildDefaultGauges(UPanelWidget* Container) override;
	virtual void UpdateGauges() override;

	/** Height above ground is traced down this far; beyond it the readout shows dashes. */
	UPROPERTY(EditDefaultsOnly, Category = "Vehicle HUD", meta = (ClampMin = "0", Units = "cm"))
	float AltitudeTraceDistance = 100000.f;

	/** The stall warning stays off below this height, so a parked aircraft does not show it. */
	UPROPERTY(EditDefaultsOnly, Category = "Vehicle HUD", meta = (ClampMin = "0", Units = "cm"))
	float StallWarningMinAltitude = 500.f;

	UPROPERTY(BlueprintReadOnly, Category = "Vehicle HUD", meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> SpeedText;

	UPROPERTY(BlueprintReadOnly, Category = "Vehicle HUD", meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> AltitudeText;

	UPROPERTY(BlueprintReadOnly, Category = "Vehicle HUD", meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> ClimbText;

	UPROPERTY(BlueprintReadOnly, Category = "Vehicle HUD", meta = (BindWidgetOptional))
	TObjectPtr<UProgressBar> EngineBar;

	/** Shown only to the pilot, the one machine besides the server that knows the throttle. */
	UPROPERTY(BlueprintReadOnly, Category = "Vehicle HUD", meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> ThrottleText;

	UPROPERTY(BlueprintReadOnly, Category = "Vehicle HUD", meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> StallText;

private:
	int32 ShownSpeed = INDEX_NONE;
	/** Metres, or MIN_int32 for out of range. */
	int32 ShownAltitude = INDEX_NONE;
	/** Tenths of m/s. */
	int32 ShownClimb = MIN_int32;
	int32 ShownEngine = INDEX_NONE;
	int32 ShownThrottle = MIN_int32;
	bool bShowingThrottle = true;
	bool bShowingStall = true;
};
