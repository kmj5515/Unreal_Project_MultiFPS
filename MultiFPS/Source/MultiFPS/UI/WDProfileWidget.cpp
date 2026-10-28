// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/WDProfileWidget.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/EditableTextBox.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/ProgressBar.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Progression/WDProfileSubsystem.h"
#include "UI/WDUIStyle.h"

#define LOCTEXT_NAMESPACE "WDProfile"

namespace WDProfileStyle
{
	using namespace WDUIStyle;

	constexpr float PanelWidth = 340.f;
	constexpr float NameLabelWidth = 70.f;
	constexpr float BarHeight = 8.f;
}

void UWDProfileWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();

	// A Blueprint subclass with its own layout already has a root
	if (WidgetTree && !WidgetTree->RootWidget)
	{
		BuildDefaultLayout();
	}
	if (NameBox)
	{
		NameBox->OnTextCommitted.AddUniqueDynamic(this, &ThisClass::HandleNameCommitted);
	}
}

void UWDProfileWidget::BuildDefaultLayout()
{
	using namespace WDProfileStyle;

	UBorder* Background = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("Root"));
	Background->SetBrushColor(Panel);
	Background->SetPadding(FMargin(PanelPadding));
	WidgetTree->RootWidget = Background;

	USizeBox* Width = WidgetTree->ConstructWidget<USizeBox>();
	Width->SetWidthOverride(PanelWidth);
	Background->SetContent(Width);

	UVerticalBox* Rows = WidgetTree->ConstructWidget<UVerticalBox>();
	Width->SetContent(Rows);

	UTextBlock* Title = MakeText(*WidgetTree, 20, Text);
	Title->SetText(LOCTEXT("Title", "PROFILE"));
	Rows->AddChildToVerticalBox(Title);

	UHorizontalBox* NameRow = WidgetTree->ConstructWidget<UHorizontalBox>();
	UTextBlock* NameLabel = MakeText(*WidgetTree, 13, DimText);
	NameLabel->SetText(LOCTEXT("Name", "NAME"));
	AddColumn(*WidgetTree, NameRow, NameLabel, NameLabelWidth);
	NameBox = MakeTextBox(*WidgetTree, 14);
	NameBox->SetHintText(LOCTEXT("NameHint", "Your name in games"));
	if (UHorizontalBoxSlot* NameSlot = NameRow->AddChildToHorizontalBox(NameBox))
	{
		NameSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		NameSlot->SetVerticalAlignment(VAlign_Center);
	}
	if (UVerticalBoxSlot* NameRowSlot = Rows->AddChildToVerticalBox(NameRow))
	{
		NameRowSlot->SetPadding(FMargin(0.f, PanelPadding * 0.5f, 0.f, PanelPadding * 0.5f));
	}

	LevelText = MakeText(*WidgetTree, 18, Warning);
	Rows->AddChildToVerticalBox(LevelText);
	ExperienceBar = MakeBar(*WidgetTree, Warning);
	USizeBox* BarBox = WidgetTree->ConstructWidget<USizeBox>();
	BarBox->SetHeightOverride(BarHeight);
	BarBox->SetContent(ExperienceBar);
	if (UVerticalBoxSlot* BarSlot = Rows->AddChildToVerticalBox(BarBox))
	{
		BarSlot->SetPadding(FMargin(0.f, RowSpacing * 0.5f));
	}
	ExperienceText = MakeText(*WidgetTree, 12, DimText);
	Rows->AddChildToVerticalBox(ExperienceText);

	UVerticalBox* Stats = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("StatList"));
	if (UVerticalBoxSlot* StatsSlot = Rows->AddChildToVerticalBox(Stats))
	{
		StatsSlot->SetPadding(FMargin(0.f, PanelPadding * 0.5f, 0.f, 0.f));
	}
	StatList = Stats;
}

void UWDProfileWidget::NativeConstruct()
{
	Super::NativeConstruct();

	if (UWDProfileSubsystem* Profiles = UWDProfileSubsystem::Get(this))
	{
		Profiles->OnProfileChanged.AddUObject(this, &ThisClass::Refresh);
	}
	Refresh();
}

void UWDProfileWidget::NativeDestruct()
{
	if (UWDProfileSubsystem* Profiles = UWDProfileSubsystem::Get(this))
	{
		Profiles->OnProfileChanged.RemoveAll(this);
	}
	Super::NativeDestruct();
}

void UWDProfileWidget::Refresh()
{
	const UWDProfileSubsystem* Profiles = UWDProfileSubsystem::Get(this);
	if (!Profiles)
	{
		return;
	}
	const FWDPlayerProfile& Profile = Profiles->GetProfile();

	// Not while the player is typing a new one
	if (NameBox && !NameBox->HasKeyboardFocus())
	{
		NameBox->SetText(FText::AsCultureInvariant(Profile.DisplayName));
	}

	const int32 Level = Profiles->GetLevel();
	if (LevelText)
	{
		LevelText->SetText(FText::Format(LOCTEXT("Level", "LEVEL {0}"), FText::AsNumber(Level)));
	}
	const bool bMaxLevel = Level >= WDProgression::GetMaxLevel();
	const int32 LevelStart = WDProgression::GetLevelExperience(Level);
	const int32 LevelEnd = WDProgression::GetLevelExperience(Level + 1);
	if (ExperienceBar)
	{
		ExperienceBar->SetPercent(bMaxLevel ? 1.f : static_cast<float>(Profile.Experience - LevelStart) / FMath::Max(LevelEnd - LevelStart, 1));
	}
	if (ExperienceText)
	{
		ExperienceText->SetText(bMaxLevel
			? FText::Format(LOCTEXT("MaxLevel", "{0} XP  (max level)"), FText::AsNumber(Profile.Experience))
			: FText::Format(LOCTEXT("ToNextLevel", "{0} / {1} XP"), FText::AsNumber(Profile.Experience), FText::AsNumber(LevelEnd)));
	}

	if (!StatList)
	{
		return;
	}
	StatList->ClearChildren();
	const FText None = FText::AsCultureInvariant(TEXT("-"));
	FNumberFormattingOptions Ratio;
	Ratio.SetMinimumFractionalDigits(2).SetMaximumFractionalDigits(2);

	AddStat(LOCTEXT("Matches", "MATCHES"), FText::AsNumber(Profile.Matches));
	AddStat(LOCTEXT("Record", "WINS / LOSSES / DRAWS"), FText::Format(LOCTEXT("RecordValue", "{0} / {1} / {2}"),
		FText::AsNumber(Profile.Victories), FText::AsNumber(Profile.Defeats), FText::AsNumber(Profile.Draws)));
	AddStat(LOCTEXT("WinRate", "WIN RATE"), Profile.Matches > 0 ? FText::AsPercent(static_cast<float>(Profile.Victories) / Profile.Matches) : None);
	AddStat(LOCTEXT("KillsDeaths", "KILLS / DEATHS"), FText::Format(LOCTEXT("KillsDeathsValue", "{0} / {1}"),
		FText::AsNumber(Profile.Kills), FText::AsNumber(Profile.Deaths)));
	AddStat(LOCTEXT("KillDeathRatio", "K/D"), Profile.Deaths > 0
		? FText::AsNumber(static_cast<double>(Profile.Kills) / Profile.Deaths, &Ratio)
		: (Profile.Kills > 0 ? FText::AsNumber(Profile.Kills) : None));
	AddStat(LOCTEXT("Revives", "REVIVES"), FText::AsNumber(Profile.Revives));
	AddStat(LOCTEXT("VehiclesDestroyed", "VEHICLES DESTROYED"), FText::AsNumber(Profile.VehiclesDestroyed));
	AddStat(LOCTEXT("Transports", "TEAMMATES CARRIED"), FText::AsNumber(Profile.Transports));
	AddStat(LOCTEXT("ZoneTime", "TIME HOLDING ZONES"), FText::Format(LOCTEXT("ZoneTimeValue", "{0} min"), FText::AsNumber(FMath::FloorToInt(Profile.ZoneTime / 60.f))));
}

void UWDProfileWidget::AddStat(const FText& Label, const FText& Value)
{
	using namespace WDProfileStyle;

	UHorizontalBox* StatRow = WidgetTree->ConstructWidget<UHorizontalBox>();
	UTextBlock* LabelBlock = MakeText(*WidgetTree, 12, DimText);
	LabelBlock->SetText(Label);
	if (UHorizontalBoxSlot* LabelSlot = StatRow->AddChildToHorizontalBox(LabelBlock))
	{
		LabelSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	}
	UTextBlock* ValueBlock = MakeText(*WidgetTree, 13, Text);
	ValueBlock->SetText(Value);
	StatRow->AddChildToHorizontalBox(ValueBlock);
	if (UVerticalBoxSlot* StatSlot = Cast<UVerticalBoxSlot>(StatList->AddChild(StatRow)))
	{
		StatSlot->SetPadding(FMargin(0.f, 2.f));
	}
}

void UWDProfileWidget::HandleNameCommitted(const FText& InText, ETextCommit::Type CommitMethod)
{
	if (UWDProfileSubsystem* Profiles = UWDProfileSubsystem::Get(this))
	{
		Profiles->SetDisplayName(InText.ToString());
		// Shows the name as kept, trimmed and cut to length
		if (NameBox)
		{
			NameBox->SetText(FText::AsCultureInvariant(Profiles->GetProfile().DisplayName));
		}
	}
}

#undef LOCTEXT_NAMESPACE
