// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/WDSettingsWidget.h"
#include "Audio/WDAudioSettings.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/ScrollBox.h"
#include "Components/SizeBox.h"
#include "Components/Slider.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Components/WidgetSwitcher.h"
#include "Engine/LocalPlayer.h"
#include "EnhancedInputSubsystems.h"
#include "Input/WDInputConfig.h"
#include "Internationalization/Culture.h"
#include "Input/WDInputHelpers.h"
#include "InputMappingContext.h"
#include "Kismet/KismetSystemLibrary.h"
#include "PlayerMappableKeySettings.h"
#include "Settings/WDGameUserSettings.h"
#include "UI/WDLanguage.h"
#include "UI/WDUIStyle.h"

#define LOCTEXT_NAMESPACE "WDSettings"

namespace WDSettingsStyle
{
	using namespace WDUIStyle;

	constexpr float PanelWidth = 720.f;
	constexpr float PageHeight = 480.f;
	constexpr float LabelWidth = 280.f;
	constexpr float ArrowWidth = 40.f;
	constexpr float KeyWidth = 150.f;
	constexpr float ValueWidth = 70.f;
	constexpr float ButtonGap = 4.f;
	constexpr int32 RowFontSize = 13;

	/** A row: Label in a fixed column, the control filling the rest. */
	UHorizontalBox* MakeRow(UWidgetTree& Tree, UTextBlock*& OutLabel)
	{
		UHorizontalBox* RowBox = Tree.ConstructWidget<UHorizontalBox>();
		OutLabel = MakeText(Tree, RowFontSize, Text);
		AddColumn(Tree, RowBox, OutLabel, LabelWidth);
		return RowBox;
	}

	void AddFill(UHorizontalBox* Box, UWidget* Content)
	{
		if (UHorizontalBoxSlot* FillSlot = Box->AddChildToHorizontalBox(Content))
		{
			FillSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
			FillSlot->SetVerticalAlignment(VAlign_Center);
			FillSlot->SetPadding(FMargin(ButtonGap, 0.f));
		}
	}

	/** What Key shows as on a binding button. */
	FText DescribeKey(const FKey& Key)
	{
		return Key.IsValid() ? Key.GetDisplayName(false) : LOCTEXT("Unbound", "-");
	}

	int32 FindLanguageIndex(const TArray<FString>& Languages, const FString& Current)
	{
		// The current culture may be regional ("ko-KR") while the game has the language ("ko")
		int32 Best = INDEX_NONE;
		for (int32 Index = 0; Index < Languages.Num(); ++Index)
		{
			if (Languages[Index] == Current)
			{
				return Index;
			}
			if (Current.StartsWith(Languages[Index] + TEXT("-")))
			{
				Best = Index;
			}
		}
		return Best;
	}
}

// ---- Choice

void UWDSettingChoiceWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();

	if (WidgetTree && !WidgetTree->RootWidget)
	{
		BuildDefaultLayout();
	}
	if (PreviousButton)
	{
		PreviousButton->OnClicked.AddUniqueDynamic(this, &ThisClass::HandlePrevious);
	}
	if (NextButton)
	{
		NextButton->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleNext);
	}
}

void UWDSettingChoiceWidget::BuildDefaultLayout()
{
	using namespace WDSettingsStyle;

	UTextBlock* Label = nullptr;
	UHorizontalBox* RowBox = MakeRow(*WidgetTree, Label);
	WidgetTree->RootWidget = RowBox;
	LabelText = Label;

	PreviousButton = MakeButton(*WidgetTree, FText::AsCultureInvariant(TEXT("<")), RowFontSize);
	AddColumn(*WidgetTree, RowBox, PreviousButton, ArrowWidth);
	ValueText = MakeText(*WidgetTree, RowFontSize, Text);
	ValueText->SetJustification(ETextJustify::Center);
	ValueText->SetClipping(EWidgetClipping::ClipToBounds);
	ValueText->SetTextOverflowPolicy(ETextOverflowPolicy::Ellipsis);
	AddFill(RowBox, ValueText);
	NextButton = MakeButton(*WidgetTree, FText::AsCultureInvariant(TEXT(">")), RowFontSize);
	AddColumn(*WidgetTree, RowBox, NextButton, ArrowWidth);
}

void UWDSettingChoiceWidget::Setup(const FText& Label, const TArray<FText>& InOptions, int32 InSelected)
{
	if (LabelText)
	{
		LabelText->SetText(Label);
		// Without a label its column goes too
		UWidget* LabelColumn = LabelText;
		if (USizeBox* Column = Cast<USizeBox>(LabelText->GetParent()))
		{
			LabelColumn = Column;
		}
		LabelColumn->SetVisibility(Label.IsEmpty() ? ESlateVisibility::Collapsed : ESlateVisibility::SelfHitTestInvisible);
	}
	Options = InOptions;
	SetSelected(InSelected);
}

void UWDSettingChoiceWidget::SetSelected(int32 Index)
{
	Selected = Options.IsValidIndex(Index) ? Index : 0;
	if (ValueText)
	{
		ValueText->SetText(Options.IsValidIndex(Selected) ? Options[Selected] : FText::GetEmpty());
	}
}

void UWDSettingChoiceWidget::HandlePrevious()
{
	Step(-1);
}

void UWDSettingChoiceWidget::HandleNext()
{
	Step(1);
}

void UWDSettingChoiceWidget::Step(int32 Delta)
{
	if (Options.Num() < 2)
	{
		return;
	}
	SetSelected((Selected + Delta + Options.Num()) % Options.Num());
	OnChanged.ExecuteIfBound(Selected);
}

// ---- Slider

void UWDSettingSliderWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();

	if (WidgetTree && !WidgetTree->RootWidget)
	{
		BuildDefaultLayout();
	}
	if (ValueSlider)
	{
		ValueSlider->OnValueChanged.AddUniqueDynamic(this, &ThisClass::HandleSliderChanged);
	}
}

void UWDSettingSliderWidget::BuildDefaultLayout()
{
	using namespace WDSettingsStyle;

	UTextBlock* Label = nullptr;
	UHorizontalBox* RowBox = MakeRow(*WidgetTree, Label);
	WidgetTree->RootWidget = RowBox;
	LabelText = Label;

	ValueSlider = WidgetTree->ConstructWidget<USlider>();
	ValueSlider->SetSliderBarColor(DimText);
	ValueSlider->SetSliderHandleColor(ButtonHovered);
	AddFill(RowBox, ValueSlider);
	ValueText = MakeText(*WidgetTree, RowFontSize, Text);
	ValueText->SetJustification(ETextJustify::Right);
	AddColumn(*WidgetTree, RowBox, ValueText, ValueWidth);
}

void UWDSettingSliderWidget::Setup(const FText& Label, float Min, float Max, float Step, EWDSettingValueFormat InFormat)
{
	if (LabelText)
	{
		LabelText->SetText(Label);
	}
	Format = InFormat;
	if (ValueSlider)
	{
		ValueSlider->SetMinValue(Min);
		ValueSlider->SetMaxValue(Max);
		ValueSlider->SetStepSize(Step);
	}
}

void UWDSettingSliderWidget::SetValue(float Value)
{
	if (ValueSlider)
	{
		ValueSlider->SetValue(Value);
	}
	ShowValue(Value);
}

void UWDSettingSliderWidget::HandleSliderChanged(float Value)
{
	ShowValue(Value);
	OnChanged.ExecuteIfBound(Value);
}

void UWDSettingSliderWidget::ShowValue(float Value)
{
	if (!ValueText)
	{
		return;
	}
	switch (Format)
	{
	case EWDSettingValueFormat::Percent:
		ValueText->SetText(WDUIStyle::FormatPercent(FMath::RoundToInt(Value * 100.f)));
		break;
	case EWDSettingValueFormat::Degrees:
		ValueText->SetText(FText::Format(LOCTEXT("Degrees", "{0}°"), FText::AsNumber(FMath::RoundToInt(Value))));
		break;
	default:
	{
		FNumberFormattingOptions Options;
		Options.SetMinimumFractionalDigits(2).SetMaximumFractionalDigits(2);
		ValueText->SetText(FText::Format(LOCTEXT("Multiplier", "x{0}"), FText::AsNumber(Value, &Options)));
		break;
	}
	}
}

// ---- Key binding

void UWDKeyBindingWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();

	if (WidgetTree && !WidgetTree->RootWidget)
	{
		BuildDefaultLayout();
	}
	if (PrimaryButton)
	{
		PrimaryButton->OnClicked.AddUniqueDynamic(this, &ThisClass::HandlePrimaryClicked);
	}
	if (SecondaryButton)
	{
		SecondaryButton->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleSecondaryClicked);
	}
}

void UWDKeyBindingWidget::BuildDefaultLayout()
{
	using namespace WDSettingsStyle;

	UTextBlock* Label = nullptr;
	UHorizontalBox* RowBox = MakeRow(*WidgetTree, Label);
	WidgetTree->RootWidget = RowBox;
	LabelText = Label;

	PrimaryButton = MakeButton(*WidgetTree, FText::GetEmpty(), RowFontSize);
	PrimaryText = Cast<UTextBlock>(PrimaryButton->GetContent());
	AddColumn(*WidgetTree, RowBox, PrimaryButton, KeyWidth);
	SecondaryButton = MakeButton(*WidgetTree, FText::GetEmpty(), RowFontSize);
	SecondaryText = Cast<UTextBlock>(SecondaryButton->GetContent());
	if (UHorizontalBoxSlot* GapSlot = Cast<UHorizontalBoxSlot>(RowBox->GetSlots().Last()))
	{
		GapSlot->SetPadding(FMargin(0.f, 0.f, ButtonGap * 2.f, 0.f));
	}
	AddColumn(*WidgetTree, RowBox, SecondaryButton, KeyWidth);
}

void UWDKeyBindingWidget::Setup(FName InMappingName, const FText& Label)
{
	MappingName = InMappingName;
	if (LabelText)
	{
		LabelText->SetText(Label);
	}
}

void UWDKeyBindingWidget::SetKeys(const FKey& Primary, const FKey& Secondary, EPlayerMappableKeySlot WaitingSlot)
{
	const FText Waiting = LOCTEXT("PressKey", "...");
	if (PrimaryText)
	{
		PrimaryText->SetText(WaitingSlot == EPlayerMappableKeySlot::First ? Waiting : WDSettingsStyle::DescribeKey(Primary));
	}
	if (SecondaryText)
	{
		SecondaryText->SetText(WaitingSlot == EPlayerMappableKeySlot::Second ? Waiting : WDSettingsStyle::DescribeKey(Secondary));
	}
}

void UWDKeyBindingWidget::HandlePrimaryClicked()
{
	OnSlotClicked.ExecuteIfBound(MappingName, EPlayerMappableKeySlot::First);
}

void UWDKeyBindingWidget::HandleSecondaryClicked()
{
	OnSlotClicked.ExecuteIfBound(MappingName, EPlayerMappableKeySlot::Second);
}

// ---- Settings

UWDSettingsWidget::UWDSettingsWidget(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	ChoiceClass = UWDSettingChoiceWidget::StaticClass();
	SliderClass = UWDSettingSliderWidget::StaticClass();
	KeyBindingClass = UWDKeyBindingWidget::StaticClass();
	FrameRateLimits = { 30, 60, 120, 144, 240, 0 };
	// The engine's upscaling presets: native, quality, balanced, performance
	RenderScales = { 0.f, 100.f, 66.662f, 58.328f, 50.f };
}

void UWDSettingsWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();

	if (WidgetTree && !WidgetTree->RootWidget)
	{
		BuildDefaultLayout();
	}
	if (ResetButton)
	{
		ResetButton->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleResetClicked);
	}
	if (BackButton)
	{
		BackButton->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleBackClicked);
	}
}

void UWDSettingsWidget::BuildDefaultLayout()
{
	using namespace WDSettingsStyle;

	// Dims what is behind and catches clicks beside the panel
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

	UTextBlock* Title = MakeText(*WidgetTree, 20, Text);
	Title->SetText(LOCTEXT("Title", "SETTINGS"));
	Rows->AddChildToVerticalBox(Title);
	CloseHintText = MakeText(*WidgetTree, 11, DimText);
	Rows->AddChildToVerticalBox(CloseHintText);

	// A button per page, in EPage order
	UHorizontalBox* Pages = WidgetTree->ConstructWidget<UHorizontalBox>();
	if (UVerticalBoxSlot* PagesSlot = Rows->AddChildToVerticalBox(Pages))
	{
		PagesSlot->SetPadding(FMargin(0.f, PanelPadding * 0.5f, 0.f, 0.f));
	}
	PageButtonList = Pages;
	const FText PageNames[] =
	{
		LOCTEXT("PageGeneral", "GENERAL"),
		LOCTEXT("PageControls", "CONTROLS"),
		LOCTEXT("PageVideo", "VIDEO"),
		LOCTEXT("PageAudio", "AUDIO"),
	};
	for (const FText& PageName : PageNames)
	{
		UButton* PageButton = MakeButton(*WidgetTree, PageName, 13);
		if (UHorizontalBoxSlot* ButtonSlot = Pages->AddChildToHorizontalBox(PageButton))
		{
			ButtonSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
			ButtonSlot->SetPadding(FMargin(ButtonGap, 0.f));
		}
		PageButtons.Add(PageButton);
	}
	PageButtons[0]->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleGeneralPageClicked);
	PageButtons[1]->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleControlsPageClicked);
	PageButtons[2]->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleVideoPageClicked);
	PageButtons[3]->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleAudioPageClicked);

	// The pages, each scrolling on its own
	USizeBox* Height = WidgetTree->ConstructWidget<USizeBox>();
	Height->SetHeightOverride(PageHeight);
	if (UVerticalBoxSlot* PageSlot = Rows->AddChildToVerticalBox(Height))
	{
		PageSlot->SetPadding(FMargin(0.f, PanelPadding * 0.5f));
	}
	UWidgetSwitcher* Switcher = WidgetTree->ConstructWidget<UWidgetSwitcher>(UWidgetSwitcher::StaticClass(), TEXT("PageSwitcher"));
	Height->SetContent(Switcher);
	PageSwitcher = Switcher;
	TObjectPtr<UPanelWidget>* const Lists[] = { &GeneralList, &ControlsList, &VideoList, &AudioList };
	for (TObjectPtr<UPanelWidget>* List : Lists)
	{
		UScrollBox* Scroll = WidgetTree->ConstructWidget<UScrollBox>();
		Switcher->AddChild(Scroll);
		UVerticalBox* PageRows = WidgetTree->ConstructWidget<UVerticalBox>();
		Scroll->AddChild(PageRows);
		*List = PageRows;
	}

	UHorizontalBox* Footer = WidgetTree->ConstructWidget<UHorizontalBox>();
	ResetButton = MakeButton(*WidgetTree, LOCTEXT("Reset", "RESET TO DEFAULTS"));
	BackButton = MakeButton(*WidgetTree, LOCTEXT("Back", "BACK"));
	for (UButton* FooterButton : { ResetButton.Get(), BackButton.Get() })
	{
		if (UHorizontalBoxSlot* ButtonSlot = Footer->AddChildToHorizontalBox(FooterButton))
		{
			ButtonSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
			ButtonSlot->SetPadding(FMargin(ButtonGap, 0.f));
		}
	}
	Rows->AddChildToVerticalBox(Footer);

	MessageText = MakeText(*WidgetTree, 12, Text);
	if (UVerticalBoxSlot* MessageSlot = Rows->AddChildToVerticalBox(MessageText))
	{
		MessageSlot->SetPadding(FMargin(0.f, RowSpacing, 0.f, 0.f));
	}
}

void UWDSettingsWidget::NativeOnActivated()
{
	// The keys of contexts not in use yet, e.g. vehicles', and in the main menu all of them
	WDInput::RegisterPlayerMappableKeys(GetOwningLocalPlayer());

	BuildRows();
	RefreshRows();
	ShowMessage(FText::GetEmpty(), WDUIStyle::Text);
	ShowPage(CurrentPage);

	Super::NativeOnActivated();
}

void UWDSettingsWidget::NativeOnDeactivated()
{
	CancelKeyCapture();

	if (UWDGameUserSettings* Settings = UWDGameUserSettings::Get())
	{
		Settings->SaveSettings();
	}
	if (UEnhancedInputUserSettings* InputSettings = GetInputUserSettings())
	{
		InputSettings->AsyncSaveSettings();
	}

	Super::NativeOnDeactivated();
}

UWidget* UWDSettingsWidget::NativeGetDesiredFocusTarget() const
{
	const int32 Page = static_cast<int32>(CurrentPage);
	return PageButtons.IsValidIndex(Page) ? PageButtons[Page].Get() : Super::NativeGetDesiredFocusTarget();
}

const UInputAction* UWDSettingsWidget::GetToggleAction(const UWDPlayerInputConfig& Config) const
{
	return Config.MenuAction;
}

FReply UWDSettingsWidget::NativeOnPreviewKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent)
{
	if (WaitingMapping.IsNone())
	{
		return Super::NativeOnPreviewKeyDown(InGeometry, InKeyEvent);
	}

	const FKey Key = InKeyEvent.GetKey();
	if (Key == EKeys::Escape)
	{
		CancelKeyCapture();
	}
	else if (Key == EKeys::BackSpace || Key == EKeys::Delete)
	{
		FinishKeyCapture(EKeys::Invalid);
	}
	else if (!Key.IsGamepadKey())
	{
		FinishKeyCapture(Key);
	}
	// Whatever it was, the menu's own keys must not act on it
	return FReply::Handled();
}

FReply UWDSettingsWidget::NativeOnPreviewMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
	if (WaitingMapping.IsNone())
	{
		return Super::NativeOnPreviewMouseButtonDown(InGeometry, InMouseEvent);
	}
	FinishKeyCapture(InMouseEvent.GetEffectingButton());
	return FReply::Handled();
}

void UWDSettingsWidget::BuildRows()
{
	if (bRowsBuilt || !ChoiceClass || !SliderClass)
	{
		return;
	}
	bRowsBuilt = true;

	const FText Off = LOCTEXT("Off", "Off");
	const FText On = LOCTEXT("On", "On");

	// General
	Languages = WDLanguage::GetAvailableLanguages();
	TArray<FText> LanguageNames;
	for (const FString& Culture : Languages)
	{
		LanguageNames.Add(WDLanguage::GetLanguageDisplayName(Culture));
	}
	LanguageChoice = AddChoice(GeneralList, LOCTEXT("Language", "Language"), LanguageNames);
	if (LanguageChoice)
	{
		LanguageChoice->OnChanged.BindUObject(this, &ThisClass::HandleLanguageChanged);
	}
	EnemyColorChoice = AddChoice(GeneralList, LOCTEXT("EnemyColor", "Enemy colour"), UWDGameUserSettings::GetEnemyColorNames());
	if (EnemyColorChoice)
	{
		EnemyColorChoice->OnChanged.BindWeakLambda(this, [](int32 Index)
		{
			if (UWDGameUserSettings* Settings = UWDGameUserSettings::Get())
			{
				Settings->SetEnemyColorIndex(Index);
			}
		});
	}

	// Controls: look, then the keys
	AddHeader(ControlsList, LOCTEXT("LookHeader", "Look"));
	LookSlider = AddSlider(ControlsList, LOCTEXT("LookSensitivity", "Mouse sensitivity"), UWDGameUserSettings::MinSensitivity, UWDGameUserSettings::MaxSensitivity, 0.05f, EWDSettingValueFormat::Multiplier);
	if (LookSlider)
	{
		LookSlider->OnChanged.BindWeakLambda(this, [](float Value)
		{
			if (UWDGameUserSettings* Settings = UWDGameUserSettings::Get())
			{
				Settings->SetLookSensitivity(Value);
			}
		});
	}
	AimSlider = AddSlider(ControlsList, LOCTEXT("AimSensitivity", "Aiming sensitivity"), UWDGameUserSettings::MinSensitivity, UWDGameUserSettings::MaxSensitivity, 0.05f, EWDSettingValueFormat::Multiplier);
	if (AimSlider)
	{
		AimSlider->OnChanged.BindWeakLambda(this, [](float Value)
		{
			if (UWDGameUserSettings* Settings = UWDGameUserSettings::Get())
			{
				Settings->SetAimSensitivity(Value);
			}
		});
	}
	InvertChoice = AddChoice(ControlsList, LOCTEXT("InvertLook", "Invert vertical look"), { Off, On });
	if (InvertChoice)
	{
		InvertChoice->OnChanged.BindWeakLambda(this, [](int32 Index)
		{
			if (UWDGameUserSettings* Settings = UWDGameUserSettings::Get())
			{
				Settings->SetLookInverted(Index == 1);
			}
		});
	}
	BuildKeyRows();

	// Video
	FieldOfViewSlider = AddSlider(VideoList, LOCTEXT("FieldOfView", "Field of view"),
		UWDGameUserSettings::MinFieldOfView, UWDGameUserSettings::MaxFieldOfView, 1.f, EWDSettingValueFormat::Degrees);
	if (FieldOfViewSlider)
	{
		FieldOfViewSlider->OnChanged.BindWeakLambda(this, [](float Value)
		{
			if (UWDGameUserSettings* Settings = UWDGameUserSettings::Get())
			{
				Settings->SetFieldOfView(Value);
			}
		});
	}
	QualityChoice = AddChoice(VideoList, LOCTEXT("Quality", "Graphics quality"),
		{ LOCTEXT("QualityLow", "Low"), LOCTEXT("QualityMedium", "Medium"), LOCTEXT("QualityHigh", "High"), LOCTEXT("QualityEpic", "Epic") });
	if (QualityChoice)
	{
		QualityChoice->OnChanged.BindUObject(this, &ThisClass::HandleQualityChanged);
	}
	TArray<FText> RenderScaleNames;
	for (const float ScaleOption : RenderScales)
	{
		RenderScaleNames.Add(ScaleOption > 0.f ? WDUIStyle::FormatPercent(FMath::RoundToInt(ScaleOption)) : LOCTEXT("RenderScaleAuto", "Auto (by quality)"));
	}
	RenderScaleChoice = AddChoice(VideoList, LOCTEXT("RenderScale", "Render resolution"), RenderScaleNames);
	if (RenderScaleChoice)
	{
		RenderScaleChoice->OnChanged.BindUObject(this, &ThisClass::HandleRenderScaleChanged);
	}
	WindowModeChoice = AddChoice(VideoList, LOCTEXT("WindowMode", "Display mode"),
		{ LOCTEXT("Fullscreen", "Fullscreen"), LOCTEXT("Borderless", "Borderless window"), LOCTEXT("Windowed", "Windowed") });
	if (WindowModeChoice)
	{
		WindowModeChoice->OnChanged.BindUObject(this, &ThisClass::HandleWindowModeChanged);
	}
	UKismetSystemLibrary::GetSupportedFullscreenResolutions(Resolutions);
	if (const UWDGameUserSettings* Settings = UWDGameUserSettings::Get())
	{
		Resolutions.AddUnique(Settings->GetScreenResolution());
	}
	Resolutions.Sort([](const FIntPoint& A, const FIntPoint& B) { return A.X != B.X ? A.X < B.X : A.Y < B.Y; });
	TArray<FText> ResolutionNames;
	for (const FIntPoint& Resolution : Resolutions)
	{
		ResolutionNames.Add(FText::Format(LOCTEXT("ResolutionFormat", "{0} x {1}"), FText::AsNumber(Resolution.X, &FNumberFormattingOptions::DefaultNoGrouping()),
			FText::AsNumber(Resolution.Y, &FNumberFormattingOptions::DefaultNoGrouping())));
	}
	ResolutionChoice = AddChoice(VideoList, LOCTEXT("Resolution", "Resolution"), ResolutionNames);
	if (ResolutionChoice)
	{
		ResolutionChoice->OnChanged.BindUObject(this, &ThisClass::HandleResolutionChanged);
	}
	VSyncChoice = AddChoice(VideoList, LOCTEXT("VSync", "Vertical sync"), { Off, On });
	if (VSyncChoice)
	{
		VSyncChoice->OnChanged.BindUObject(this, &ThisClass::HandleVSyncChanged);
	}
	TArray<FText> FrameRateNames;
	for (const int32 Limit : FrameRateLimits)
	{
		FrameRateNames.Add(Limit > 0 ? FText::AsNumber(Limit) : LOCTEXT("Unlimited", "Unlimited"));
	}
	FrameRateChoice = AddChoice(VideoList, LOCTEXT("FrameRate", "Frame rate limit"), FrameRateNames);
	if (FrameRateChoice)
	{
		FrameRateChoice->OnChanged.BindUObject(this, &ThisClass::HandleFrameRateChanged);
	}

	// Audio
	VolumeSlider = AddSlider(AudioList, LOCTEXT("MasterVolume", "Master volume"), 0.f, 1.f, 0.05f, EWDSettingValueFormat::Percent);
	if (VolumeSlider)
	{
		VolumeSlider->OnChanged.BindWeakLambda(this, [](float Value)
		{
			if (UWDGameUserSettings* Settings = UWDGameUserSettings::Get())
			{
				Settings->SetMasterVolume(Value);
			}
		});
	}
	for (const FWDVolumeCategory& Category : GetDefault<UWDAudioSettings>()->VolumeCategories)
	{
		UWDSettingSliderWidget* CategorySlider = AddSlider(AudioList, Category.DisplayName, 0.f, 1.f, 0.05f, EWDSettingValueFormat::Percent);
		if (!CategorySlider)
		{
			continue;
		}
		CategoryVolumeSliders.Add(Category.Name, CategorySlider);
		CategorySlider->OnChanged.BindWeakLambda(this, [CategoryName = Category.Name](float Value)
		{
			if (UWDGameUserSettings* Settings = UWDGameUserSettings::Get())
			{
				Settings->SetCategoryVolume(CategoryName, Value);
			}
		});
	}
}

void UWDSettingsWidget::BuildKeyRows()
{
	if (!KeyBindingClass || !ControlsList)
	{
		return;
	}

	// The rebindable mappings in the contexts' order, a row per mapping name, grouped by category
	TArray<FText> Categories;
	TMap<FString, TArray<TPair<FName, FText>>> RowsByCategory;
	TSet<FName> Seen;
	for (const UInputMappingContext* Context : WDInput::GetProjectContexts())
	{
		for (const FEnhancedActionKeyMapping& Mapping : Context->GetMappings())
		{
			const FName MappingName = Mapping.GetMappingName();
			if (!Mapping.IsPlayerMappable() || MappingName.IsNone() || Seen.Contains(MappingName))
			{
				continue;
			}
			Seen.Add(MappingName);
			const FText& Category = Mapping.GetDisplayCategory();
			TArray<TPair<FName, FText>>* CategoryRows = RowsByCategory.Find(Category.ToString());
			if (!CategoryRows)
			{
				Categories.Add(Category);
				CategoryRows = &RowsByCategory.Add(Category.ToString());
			}
			CategoryRows->Emplace(MappingName, Mapping.GetDisplayName());
		}
	}

	for (const FText& Category : Categories)
	{
		AddHeader(ControlsList, Category);
		for (const TPair<FName, FText>& KeyRowDef : RowsByCategory[Category.ToString()])
		{
			UWDKeyBindingWidget* KeyRow = CreateWidget<UWDKeyBindingWidget>(this, KeyBindingClass);
			if (!KeyRow)
			{
				continue;
			}
			KeyRow->Setup(KeyRowDef.Key, KeyRowDef.Value);
			KeyRow->OnSlotClicked.BindUObject(this, &ThisClass::HandleKeySlotClicked);
			if (UVerticalBoxSlot* KeySlot = Cast<UVerticalBoxSlot>(ControlsList->AddChild(KeyRow)))
			{
				KeySlot->SetPadding(FMargin(0.f, WDUIStyle::RowSpacing * 0.5f));
			}
			KeyRows.Add(KeyRow);
		}
	}
}

void UWDSettingsWidget::RefreshRows()
{
	if (LanguageChoice)
	{
		LanguageChoice->SetSelected(WDSettingsStyle::FindLanguageIndex(Languages, WDLanguage::GetCurrentLanguage()));
	}

	if (const UWDGameUserSettings* Settings = UWDGameUserSettings::Get())
	{
		if (LookSlider)
		{
			LookSlider->SetValue(Settings->GetLookSensitivity());
		}
		if (AimSlider)
		{
			AimSlider->SetValue(Settings->GetAimSensitivity());
		}
		if (InvertChoice)
		{
			InvertChoice->SetSelected(Settings->IsLookInverted() ? 1 : 0);
		}
		if (EnemyColorChoice)
		{
			EnemyColorChoice->SetSelected(Settings->GetEnemyColorIndex());
		}
		if (FieldOfViewSlider)
		{
			FieldOfViewSlider->SetValue(Settings->GetFieldOfView());
		}
		if (QualityChoice)
		{
			// Custom levels, mixed by hand, show as the nearest
			QualityChoice->SetSelected(FMath::Clamp(Settings->GetGraphicsQuality(), 0, 3));
		}
		if (RenderScaleChoice)
		{
			const int32 Index = RenderScales.IndexOfByPredicate([CurrentScale = Settings->GetRenderScale()](float Option) { return FMath::IsNearlyEqual(Option, CurrentScale, 0.01f); });
			RenderScaleChoice->SetSelected(Index != INDEX_NONE ? Index : 0);
		}
		if (WindowModeChoice)
		{
			WindowModeChoice->SetSelected(static_cast<int32>(Settings->GetFullscreenMode()));
		}
		if (ResolutionChoice)
		{
			ResolutionChoice->SetSelected(Resolutions.IndexOfByKey(Settings->GetScreenResolution()));
		}
		if (VSyncChoice)
		{
			VSyncChoice->SetSelected(Settings->IsVSyncEnabled() ? 1 : 0);
		}
		if (FrameRateChoice)
		{
			const int32 Limit = FMath::RoundToInt(Settings->GetFrameRateLimit());
			const int32 Index = FrameRateLimits.IndexOfByKey(Limit);
			FrameRateChoice->SetSelected(Index != INDEX_NONE ? Index : FrameRateLimits.IndexOfByKey(0));
		}
		if (VolumeSlider)
		{
			VolumeSlider->SetValue(Settings->GetMasterVolume());
		}
		for (const TPair<FName, TObjectPtr<UWDSettingSliderWidget>>& CategorySlider : CategoryVolumeSliders)
		{
			CategorySlider.Value->SetValue(Settings->GetCategoryVolume(CategorySlider.Key));
		}
	}

	RefreshKeyRows();
}

void UWDSettingsWidget::RefreshKeyRows()
{
	const UEnhancedInputUserSettings* InputSettings = GetInputUserSettings();
	for (UWDKeyBindingWidget* KeyRow : KeyRows)
	{
		// Most controls have no second key, so look through the row rather than asking for each slot
		const FName MappingName = KeyRow->GetMappingName();
		FKey Primary;
		FKey Secondary;
		if (InputSettings)
		{
			for (const FPlayerKeyMapping& Mapping : InputSettings->FindMappingsInRow(MappingName))
			{
				if (Mapping.GetSlot() == EPlayerMappableKeySlot::First)
				{
					Primary = Mapping.GetCurrentKey();
				}
				else if (Mapping.GetSlot() == EPlayerMappableKeySlot::Second)
				{
					Secondary = Mapping.GetCurrentKey();
				}
			}
		}
		KeyRow->SetKeys(Primary, Secondary, MappingName == WaitingMapping ? WaitingSlot : EPlayerMappableKeySlot::Unspecified);
	}
}

void UWDSettingsWidget::ShowPage(EPage Page)
{
	CancelKeyCapture();
	CurrentPage = Page;
	const int32 PageIndex = static_cast<int32>(Page);
	if (PageSwitcher)
	{
		PageSwitcher->SetActiveWidgetIndex(PageIndex);
	}
	for (int32 Index = 0; Index < PageButtons.Num(); ++Index)
	{
		if (UTextBlock* Label = Cast<UTextBlock>(PageButtons[Index]->GetContent()))
		{
			Label->SetColorAndOpacity(FSlateColor(Index == PageIndex ? WDUIStyle::Money : WDUIStyle::Text));
		}
	}
}

void UWDSettingsWidget::ShowMessage(const FText& Message, const FLinearColor& Color)
{
	if (MessageText)
	{
		MessageText->SetText(Message);
		MessageText->SetColorAndOpacity(FSlateColor(Color));
	}
}

UWDSettingChoiceWidget* UWDSettingsWidget::AddChoice(UPanelWidget* List, const FText& Label, const TArray<FText>& Options)
{
	UWDSettingChoiceWidget* Choice = List && ChoiceClass ? CreateWidget<UWDSettingChoiceWidget>(this, ChoiceClass) : nullptr;
	if (Choice)
	{
		Choice->Setup(Label, Options, 0);
		if (UVerticalBoxSlot* ChoiceSlot = Cast<UVerticalBoxSlot>(List->AddChild(Choice)))
		{
			ChoiceSlot->SetPadding(FMargin(0.f, WDUIStyle::RowSpacing * 0.5f));
		}
	}
	return Choice;
}

UWDSettingSliderWidget* UWDSettingsWidget::AddSlider(UPanelWidget* List, const FText& Label, float Min, float Max, float Step, EWDSettingValueFormat Format)
{
	UWDSettingSliderWidget* Slider = List && SliderClass ? CreateWidget<UWDSettingSliderWidget>(this, SliderClass) : nullptr;
	if (Slider)
	{
		Slider->Setup(Label, Min, Max, Step, Format);
		if (UVerticalBoxSlot* SliderSlot = Cast<UVerticalBoxSlot>(List->AddChild(Slider)))
		{
			SliderSlot->SetPadding(FMargin(0.f, WDUIStyle::RowSpacing * 0.5f));
		}
	}
	return Slider;
}

void UWDSettingsWidget::AddHeader(UPanelWidget* List, const FText& Label)
{
	if (!List)
	{
		return;
	}
	UTextBlock* Header = WDUIStyle::MakeText(*WidgetTree, 12, WDUIStyle::DimText);
	Header->SetText(Label.ToUpper());
	if (UVerticalBoxSlot* HeaderSlot = Cast<UVerticalBoxSlot>(List->AddChild(Header)))
	{
		HeaderSlot->SetPadding(FMargin(0.f, WDUIStyle::RowPadding, 0.f, WDUIStyle::RowSpacing * 0.5f));
	}
}

void UWDSettingsWidget::HandleResetClicked()
{
	CancelKeyCapture();
	UWDGameUserSettings* Settings = UWDGameUserSettings::Get();
	switch (CurrentPage)
	{
	case EPage::General:
		// The system's language when the game has it, as on first start
		if (!WDLanguage::SetLanguage(FInternationalization::Get().GetDefaultLanguage()->GetTwoLetterISOLanguageName()))
		{
			WDLanguage::SetLanguage(TEXT("en"));
		}
		break;
	case EPage::Controls:
		if (Settings)
		{
			Settings->SetLookSensitivity(1.f);
			Settings->SetAimSensitivity(1.f);
			Settings->SetLookInverted(false);
		}
		if (UEnhancedInputUserSettings* InputSettings = GetInputUserSettings())
		{
			FGameplayTagContainer Failure;
			InputSettings->ResetKeyProfileIdToDefault(InputSettings->GetActiveKeyProfileId(), Failure);
			InputSettings->ApplySettings();
		}
		break;
	case EPage::Video:
		if (Settings)
		{
			Settings->SetFieldOfView(UWDGameUserSettings::DefaultFieldOfView);
			Settings->SetRenderScale(0.f);
			Settings->SetOverallScalabilityLevel(3);
			Settings->SetFullscreenMode(Settings->GetDefaultWindowMode());
			Settings->SetScreenResolution(Settings->GetDefaultResolution());
			Settings->SetVSyncEnabled(false);
			Settings->SetFrameRateLimit(0.f);
			ApplyVideo();
		}
		break;
	case EPage::Audio:
		if (Settings)
		{
			Settings->SetMasterVolume(1.f);
			for (const TPair<FName, TObjectPtr<UWDSettingSliderWidget>>& CategorySlider : CategoryVolumeSliders)
			{
				Settings->SetCategoryVolume(CategorySlider.Key, 1.f);
			}
		}
		break;
	}
	RefreshRows();
	ShowMessage(LOCTEXT("ResetDone", "Defaults restored."), WDUIStyle::Text);
}

void UWDSettingsWidget::HandleBackClicked()
{
	DeactivateWidget();
}

void UWDSettingsWidget::HandleKeySlotClicked(FName MappingName, EPlayerMappableKeySlot KeySlot)
{
	WaitingMapping = MappingName;
	WaitingSlot = KeySlot;
	RefreshKeyRows();
	ShowMessage(LOCTEXT("WaitingForKey", "Press a key or mouse button. Esc cancels, Backspace clears."), WDUIStyle::Warning);
}

void UWDSettingsWidget::FinishKeyCapture(const FKey& Key)
{
	UEnhancedInputUserSettings* InputSettings = GetInputUserSettings();
	const FName MappingName = WaitingMapping;
	const EPlayerMappableKeySlot KeySlot = WaitingSlot;
	WaitingMapping = NAME_None;
	WaitingSlot = EPlayerMappableKeySlot::Unspecified;
	if (!InputSettings || MappingName.IsNone())
	{
		RefreshKeyRows();
		return;
	}

	FMapPlayerKeyArgs Args;
	Args.MappingName = MappingName;
	Args.Slot = KeySlot;
	Args.NewKey = Key;
	Args.bCreateMatchingSlotIfNeeded = true;
	FGameplayTagContainer Failure;
	if (Key.IsValid())
	{
		InputSettings->MapPlayerKey(Args, Failure);
	}
	else
	{
		InputSettings->UnMapPlayerKey(Args, Failure);
	}
	InputSettings->ApplySettings();
	RefreshKeyRows();

	if (!Failure.IsEmpty())
	{
		ShowMessage(LOCTEXT("KeyFailed", "That key cannot be used here."), WDUIStyle::Bad);
		return;
	}

	// Other controls on the same key still work, which is wanted across on foot and vehicles; name them so it is seen
	TArray<FText> Others;
	const UEnhancedPlayerMappableKeyProfile* Profile = Key.IsValid() ? InputSettings->GetActiveKeyProfile() : nullptr;
	TArray<FName> SharingNames;
	if (Profile && Profile->GetMappingNamesForKey(Key, SharingNames) > 0)
	{
		for (const FName& Other : SharingNames)
		{
			const TSet<FPlayerKeyMapping>& OtherMappings = InputSettings->FindMappingsInRow(Other);
			if (Other != MappingName && !OtherMappings.IsEmpty())
			{
				Others.Add(OtherMappings.begin()->GetDisplayName());
			}
		}
	}
	ShowMessage(Others.IsEmpty() ? FText::GetEmpty()
		: FText::Format(LOCTEXT("KeyShared", "{0} is also used for: {1}"), Key.GetDisplayName(false), FText::Join(LOCTEXT("ListSeparator", ", "), Others)),
		WDUIStyle::Warning);
}

void UWDSettingsWidget::CancelKeyCapture()
{
	if (WaitingMapping.IsNone())
	{
		return;
	}
	WaitingMapping = NAME_None;
	WaitingSlot = EPlayerMappableKeySlot::Unspecified;
	RefreshKeyRows();
	ShowMessage(FText::GetEmpty(), WDUIStyle::Text);
}

void UWDSettingsWidget::HandleLanguageChanged(int32 Index)
{
	if (Languages.IsValidIndex(Index))
	{
		WDLanguage::SetLanguage(Languages[Index]);
	}
}

void UWDSettingsWidget::HandleQualityChanged(int32 Index)
{
	if (UWDGameUserSettings* Settings = UWDGameUserSettings::Get())
	{
		Settings->SetOverallScalabilityLevel(Index);
		ApplyVideo();
	}
}

void UWDSettingsWidget::HandleRenderScaleChanged(int32 Index)
{
	UWDGameUserSettings* Settings = UWDGameUserSettings::Get();
	if (Settings && RenderScales.IsValidIndex(Index))
	{
		Settings->SetRenderScale(RenderScales[Index]);
		ApplyVideo();
	}
}

void UWDSettingsWidget::HandleWindowModeChanged(int32 Index)
{
	if (UWDGameUserSettings* Settings = UWDGameUserSettings::Get())
	{
		Settings->SetFullscreenMode(EWindowMode::ConvertIntToWindowMode(Index));
		ApplyVideo();
	}
}

void UWDSettingsWidget::HandleResolutionChanged(int32 Index)
{
	UWDGameUserSettings* Settings = UWDGameUserSettings::Get();
	if (Settings && Resolutions.IsValidIndex(Index))
	{
		Settings->SetScreenResolution(Resolutions[Index]);
		ApplyVideo();
	}
}

void UWDSettingsWidget::HandleVSyncChanged(int32 Index)
{
	if (UWDGameUserSettings* Settings = UWDGameUserSettings::Get())
	{
		Settings->SetVSyncEnabled(Index == 1);
		ApplyVideo();
	}
}

void UWDSettingsWidget::HandleFrameRateChanged(int32 Index)
{
	UWDGameUserSettings* Settings = UWDGameUserSettings::Get();
	if (Settings && FrameRateLimits.IsValidIndex(Index))
	{
		Settings->SetFrameRateLimit(static_cast<float>(FrameRateLimits[Index]));
		ApplyVideo();
	}
}

void UWDSettingsWidget::ApplyVideo()
{
	if (UWDGameUserSettings* Settings = UWDGameUserSettings::Get())
	{
		Settings->ApplySettings(false);
	}
}

UEnhancedInputUserSettings* UWDSettingsWidget::GetInputUserSettings() const
{
	const ULocalPlayer* LocalPlayer = GetOwningLocalPlayer();
	const UEnhancedInputLocalPlayerSubsystem* InputSubsystem = LocalPlayer ? LocalPlayer->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>() : nullptr;
	return InputSubsystem ? InputSubsystem->GetUserSettings() : nullptr;
}

#undef LOCTEXT_NAMESPACE
