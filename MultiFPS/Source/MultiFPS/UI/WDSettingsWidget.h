// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "InputCoreTypes.h"
#include "UI/WDMenuWidget.h"
#include "UserSettings/EnhancedInputUserSettings.h"
#include "WDSettingsWidget.generated.h"

class UButton;
class USlider;
class UPanelWidget;
class UTextBlock;
class UWidgetSwitcher;

DECLARE_DELEGATE_OneParam(FWDOnSettingChoiceChanged, int32 /*Index*/);
DECLARE_DELEGATE_OneParam(FWDOnSettingValueChanged, float /*Value*/);
DECLARE_DELEGATE_TwoParams(FWDOnKeySlotClicked, FName /*MappingName*/, EPlayerMappableKeySlot /*Slot*/);

/**
 * A setting picked from a short list: its name, then the choice between previous and next buttons, which wrap.
 *
 * Without a designer layout the widget builds a default one in code. A Blueprint subclass can supply its own
 * layout instead and bind any of the BindWidgetOptional widgets by name.
 */
UCLASS(meta = (DisableNativeTick))
class MULTIFPS_API UWDSettingChoiceWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	/** An empty Label leaves out the label column, for a choice in a narrow row. */
	void Setup(const FText& Label, const TArray<FText>& InOptions, int32 Selected);
	/** Shows Index without telling OnChanged. */
	void SetSelected(int32 Index);
	int32 GetSelected() const { return Selected; }

	FWDOnSettingChoiceChanged OnChanged;

protected:
	virtual void NativeOnInitialized() override;

	UPROPERTY(BlueprintReadOnly, Category = "Settings", meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> LabelText;

	UPROPERTY(BlueprintReadOnly, Category = "Settings", meta = (BindWidgetOptional))
	TObjectPtr<UButton> PreviousButton;

	UPROPERTY(BlueprintReadOnly, Category = "Settings", meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> ValueText;

	UPROPERTY(BlueprintReadOnly, Category = "Settings", meta = (BindWidgetOptional))
	TObjectPtr<UButton> NextButton;

private:
	void BuildDefaultLayout();
	UFUNCTION()
	void HandlePrevious();
	UFUNCTION()
	void HandleNext();
	void Step(int32 Delta);

	TArray<FText> Options;
	int32 Selected = 0;
};

/**
 * A setting on a scale: its name, a slider and the value, as a percentage or a multiplier.
 *
 * Without a designer layout the widget builds a default one in code. A Blueprint subclass can supply its own
 * layout instead and bind any of the BindWidgetOptional widgets by name.
 */
/** How a slider shows its value. */
enum class EWDSettingValueFormat : uint8
{
	/** x1.00 */
	Multiplier,
	/** 0 to 1 as 0% to 100% */
	Percent,
	/** Whole degrees */
	Degrees,
};

UCLASS(meta = (DisableNativeTick))
class MULTIFPS_API UWDSettingSliderWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	void Setup(const FText& Label, float Min, float Max, float Step, EWDSettingValueFormat InFormat);
	/** Shows Value without telling OnChanged. */
	void SetValue(float Value);

	FWDOnSettingValueChanged OnChanged;

protected:
	virtual void NativeOnInitialized() override;

	UPROPERTY(BlueprintReadOnly, Category = "Settings", meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> LabelText;

	UPROPERTY(BlueprintReadOnly, Category = "Settings", meta = (BindWidgetOptional))
	TObjectPtr<USlider> ValueSlider;

	UPROPERTY(BlueprintReadOnly, Category = "Settings", meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> ValueText;

private:
	void BuildDefaultLayout();
	UFUNCTION()
	void HandleSliderChanged(float Value);
	void ShowValue(float Value);

	EWDSettingValueFormat Format = EWDSettingValueFormat::Multiplier;
};

/**
 * One rebindable control: its name and a button for each of its two key slots. Clicking a slot asks the settings
 * screen to wait for the new key.
 *
 * Without a designer layout the widget builds a default one in code. A Blueprint subclass can supply its own
 * layout instead and bind any of the BindWidgetOptional widgets by name.
 */
UCLASS(meta = (DisableNativeTick))
class MULTIFPS_API UWDKeyBindingWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	void Setup(FName InMappingName, const FText& Label);
	/** The keys in the first and second slot; an invalid key shows as unbound. WaitingSlot shows as waiting for a key. */
	void SetKeys(const FKey& Primary, const FKey& Secondary, EPlayerMappableKeySlot WaitingSlot);

	FName GetMappingName() const { return MappingName; }

	FWDOnKeySlotClicked OnSlotClicked;

protected:
	virtual void NativeOnInitialized() override;

	UPROPERTY(BlueprintReadOnly, Category = "Settings", meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> LabelText;

	UPROPERTY(BlueprintReadOnly, Category = "Settings", meta = (BindWidgetOptional))
	TObjectPtr<UButton> PrimaryButton;

	UPROPERTY(BlueprintReadOnly, Category = "Settings", meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> PrimaryText;

	UPROPERTY(BlueprintReadOnly, Category = "Settings", meta = (BindWidgetOptional))
	TObjectPtr<UButton> SecondaryButton;

	UPROPERTY(BlueprintReadOnly, Category = "Settings", meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> SecondaryText;

private:
	void BuildDefaultLayout();
	UFUNCTION()
	void HandlePrimaryClicked();
	UFUNCTION()
	void HandleSecondaryClicked();

	FName MappingName;
};

/**
 * The settings screen, on the menu layer in a match (from the game menu) and in the main menu. Pages: general
 * (language), controls (look sensitivity and the rebindable keys), video and audio.
 *
 * Changes take effect as they are made and are saved when the screen closes: video, look and volume to
 * UWDGameUserSettings, keys to Enhanced Input's user settings, the language by WDLanguage. The keys listed are the
 * player mappable ones of every project input config (UWDInputSettings), in their mapping contexts' order and
 * grouped by their display category.
 *
 * Without a designer layout the widget builds a default one in code. A Blueprint subclass can supply its own
 * layout instead and bind any of the BindWidgetOptional widgets by name; each page's rows go into its panel.
 */
UCLASS(meta = (DisableNativeTick))
class MULTIFPS_API UWDSettingsWidget : public UWDMenuWidget
{
	GENERATED_BODY()

public:
	UWDSettingsWidget(const FObjectInitializer& ObjectInitializer);

protected:
	virtual void NativeOnInitialized() override;
	virtual void NativeOnActivated() override;
	virtual void NativeOnDeactivated() override;
	virtual UWidget* NativeGetDesiredFocusTarget() const override;
	virtual const UInputAction* GetToggleAction(const UWDPlayerInputConfig& Config) const override;
	/** While waiting for a key, takes the next key or mouse button before anything else sees it. */
	virtual FReply NativeOnPreviewKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent) override;
	virtual FReply NativeOnPreviewMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;

	UPROPERTY(EditDefaultsOnly, Category = "Settings")
	TSubclassOf<UWDSettingChoiceWidget> ChoiceClass;

	UPROPERTY(EditDefaultsOnly, Category = "Settings")
	TSubclassOf<UWDSettingSliderWidget> SliderClass;

	UPROPERTY(EditDefaultsOnly, Category = "Settings")
	TSubclassOf<UWDKeyBindingWidget> KeyBindingClass;

	/** Frame rate caps offered, 0 for none. */
	UPROPERTY(EditDefaultsOnly, Category = "Settings")
	TArray<int32> FrameRateLimits;

	/** Render scales offered in percent, 0 to follow the graphics quality. */
	UPROPERTY(EditDefaultsOnly, Category = "Settings")
	TArray<float> RenderScales;

	/** Shows one page each, in the order of the page buttons. */
	UPROPERTY(BlueprintReadOnly, Category = "Settings", meta = (BindWidgetOptional))
	TObjectPtr<UWidgetSwitcher> PageSwitcher;

	UPROPERTY(BlueprintReadOnly, Category = "Settings", meta = (BindWidgetOptional))
	TObjectPtr<UPanelWidget> PageButtonList;

	UPROPERTY(BlueprintReadOnly, Category = "Settings", meta = (BindWidgetOptional))
	TObjectPtr<UPanelWidget> GeneralList;

	UPROPERTY(BlueprintReadOnly, Category = "Settings", meta = (BindWidgetOptional))
	TObjectPtr<UPanelWidget> ControlsList;

	UPROPERTY(BlueprintReadOnly, Category = "Settings", meta = (BindWidgetOptional))
	TObjectPtr<UPanelWidget> VideoList;

	UPROPERTY(BlueprintReadOnly, Category = "Settings", meta = (BindWidgetOptional))
	TObjectPtr<UPanelWidget> AudioList;

	/** Puts the current page's settings, or every key on the controls page, back to the defaults. */
	UPROPERTY(BlueprintReadOnly, Category = "Settings", meta = (BindWidgetOptional))
	TObjectPtr<UButton> ResetButton;

	UPROPERTY(BlueprintReadOnly, Category = "Settings", meta = (BindWidgetOptional))
	TObjectPtr<UButton> BackButton;

	/** What a key change did, or what to press while waiting for a key. */
	UPROPERTY(BlueprintReadOnly, Category = "Settings", meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> MessageText;

private:
	enum class EPage : uint8 { General, Controls, Video, Audio };

	void BuildDefaultLayout();
	/** Creates the rows once, the first time the screen opens. */
	void BuildRows();
	void BuildKeyRows();
	/** Shows the saved values on every row. */
	void RefreshRows();
	void RefreshKeyRows();
	void ShowPage(EPage Page);
	void ShowMessage(const FText& Message, const FLinearColor& Color);

	UWDSettingChoiceWidget* AddChoice(UPanelWidget* List, const FText& Label, const TArray<FText>& Options);
	UWDSettingSliderWidget* AddSlider(UPanelWidget* List, const FText& Label, float Min, float Max, float Step, EWDSettingValueFormat Format);
	void AddHeader(UPanelWidget* List, const FText& Label);

	UFUNCTION()
	void HandleGeneralPageClicked() { ShowPage(EPage::General); }
	UFUNCTION()
	void HandleControlsPageClicked() { ShowPage(EPage::Controls); }
	UFUNCTION()
	void HandleVideoPageClicked() { ShowPage(EPage::Video); }
	UFUNCTION()
	void HandleAudioPageClicked() { ShowPage(EPage::Audio); }
	UFUNCTION()
	void HandleResetClicked();
	UFUNCTION()
	void HandleBackClicked();
	void HandleKeySlotClicked(FName MappingName, EPlayerMappableKeySlot KeySlot);
	/** Maps Key to the slot waiting for one; an invalid key clears it. */
	void FinishKeyCapture(const FKey& Key);
	void CancelKeyCapture();

	void HandleLanguageChanged(int32 Index);
	void HandleQualityChanged(int32 Index);
	void HandleRenderScaleChanged(int32 Index);
	void HandleWindowModeChanged(int32 Index);
	void HandleResolutionChanged(int32 Index);
	void HandleVSyncChanged(int32 Index);
	void HandleFrameRateChanged(int32 Index);
	/** Applies and saves the video settings after a change. */
	void ApplyVideo();

	UEnhancedInputUserSettings* GetInputUserSettings() const;

	EPage CurrentPage = EPage::General;
	bool bRowsBuilt = false;

	TArray<FString> Languages;
	TArray<FIntPoint> Resolutions;

	UPROPERTY(Transient)
	TObjectPtr<UWDSettingChoiceWidget> LanguageChoice;
	UPROPERTY(Transient)
	TObjectPtr<UWDSettingChoiceWidget> EnemyColorChoice;
	UPROPERTY(Transient)
	TObjectPtr<UWDSettingSliderWidget> LookSlider;
	UPROPERTY(Transient)
	TObjectPtr<UWDSettingSliderWidget> AimSlider;
	UPROPERTY(Transient)
	TObjectPtr<UWDSettingChoiceWidget> InvertChoice;
	UPROPERTY(Transient)
	TObjectPtr<UWDSettingChoiceWidget> QualityChoice;
	UPROPERTY(Transient)
	TObjectPtr<UWDSettingChoiceWidget> RenderScaleChoice;
	UPROPERTY(Transient)
	TObjectPtr<UWDSettingChoiceWidget> WindowModeChoice;
	UPROPERTY(Transient)
	TObjectPtr<UWDSettingChoiceWidget> ResolutionChoice;
	UPROPERTY(Transient)
	TObjectPtr<UWDSettingChoiceWidget> VSyncChoice;
	UPROPERTY(Transient)
	TObjectPtr<UWDSettingChoiceWidget> FrameRateChoice;
	UPROPERTY(Transient)
	TObjectPtr<UWDSettingSliderWidget> VolumeSlider;
	/** One for each of UWDAudioSettings' volume categories, by its Name. */
	UPROPERTY(Transient)
	TMap<FName, TObjectPtr<UWDSettingSliderWidget>> CategoryVolumeSliders;

	UPROPERTY(Transient)
	TObjectPtr<UWDSettingSliderWidget> FieldOfViewSlider;
	UPROPERTY(Transient)
	TArray<TObjectPtr<UWDKeyBindingWidget>> KeyRows;
	UPROPERTY(Transient)
	TArray<TObjectPtr<UButton>> PageButtons;

	/** The control and slot waiting for a key; None when not waiting. */
	FName WaitingMapping;
	EPlayerMappableKeySlot WaitingSlot = EPlayerMappableKeySlot::Unspecified;
};
