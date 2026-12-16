// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/WDMainMenuWidget.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/SizeBox.h"
#include "Components/Spacer.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Engine/GameInstance.h"
#include "Game/WDGameInstance.h"
#include "Game/WDGameMode.h"
#include "Game/WDMapSettings.h"
#include "Game/WDPractice.h"
#include "GeneralProjectSettings.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Online/WDSessionSubsystem.h"
#include "UI/WDLayoutHUD.h"
#include "UI/WDProfileWidget.h"
#include "UI/WDSettingsWidget.h"
#include "UI/WDUIStyle.h"

#define LOCTEXT_NAMESPACE "WDMainMenu"

namespace WDMainMenuStyle
{
	using namespace WDUIStyle;

	// 뒤의 무대(AWDMenuStage)가 비치게 옅게
	inline const FLinearColor HomeBackdrop(0.01f, 0.015f, 0.03f, 0.15f);

	constexpr float TopBarHeight = 64.f;
	constexpr float BodyPadding = 48.f;
	constexpr float ColumnWidth = 380.f;
	constexpr float PlayHeight = 72.f;
	constexpr float ButtonHeight = 44.f;
	constexpr float ButtonGap = 8.f;
	constexpr float SideWidth = 380.f;

	void AddStacked(UWidgetTree& Tree, UVerticalBox& Column, UWidget* Content, float Height)
	{
		USizeBox* Size = Tree.ConstructWidget<USizeBox>();
		Size->SetWidthOverride(ColumnWidth);
		Size->SetHeightOverride(Height);
		// 보조 버튼은 반투명이라 밝은 무대 바닥 위에서 글이 묻힌다: 어두운 바탕을 깐다
		UBorder* Backing = MakePanel(Tree, Panel, 0.f);
		Backing->SetContent(Content);
		Size->SetContent(Backing);
		if (UVerticalBoxSlot* StackSlot = Column.AddChildToVerticalBox(Size))
		{
			StackSlot->SetHorizontalAlignment(HAlign_Left);
			StackSlot->SetPadding(FMargin(0.f, ButtonGap, 0.f, 0.f));
		}
	}
}

UWDMainMenuWidget::UWDMainMenuWidget(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	SettingsClass = UWDSettingsWidget::StaticClass();
	// 메뉴 맵의 루트. 뒤에 돌아갈 곳이 없다
	CloseKeys.Reset();
}

void UWDMainMenuWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();

	if (WidgetTree && !WidgetTree->RootWidget)
	{
		BuildDefaultLayout();
	}
	if (PlayButton)
	{
		PlayButton->OnClicked.AddUniqueDynamic(this, &ThisClass::HandlePlayClicked);
	}
	if (PracticeButton)
	{
		PracticeButton->OnClicked.AddUniqueDynamic(this, &ThisClass::HandlePracticeClicked);
	}
	if (SettingsButton)
	{
		SettingsButton->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleSettingsClicked);
	}
	if (QuitButton)
	{
		QuitButton->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleQuitClicked);
	}
}

void UWDMainMenuWidget::BuildDefaultLayout()
{
	using namespace WDMainMenuStyle;

	UBorder* Root = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("Root"));
	Root->SetBrushColor(HomeBackdrop);
	Root->SetPadding(FMargin(0.f));
	WidgetTree->RootWidget = Root;

	UVerticalBox* Page = WidgetTree->ConstructWidget<UVerticalBox>();
	Root->SetContent(Page);

	UBorder* TopBar = MakePanel(*WidgetTree, Panel, 0.f);
	TopBar->SetPadding(FMargin(BodyPadding * 0.75f, 0.f));
	TopBar->SetVerticalAlignment(VAlign_Center);
	USizeBox* TopHeight = WidgetTree->ConstructWidget<USizeBox>();
	TopHeight->SetHeightOverride(TopBarHeight);
	TopHeight->SetContent(TopBar);
	Page->AddChildToVerticalBox(TopHeight);
	UHorizontalBox* TopRow = WidgetTree->ConstructWidget<UHorizontalBox>();
	TopBar->SetContent(TopRow);
	UTextBlock* Logo = MakeText(*WidgetTree, 26, Text);
	Logo->SetText(FText::AsCultureInvariant(TEXT("MULTIFPS")));
	if (UHorizontalBoxSlot* LogoSlot = TopRow->AddChildToHorizontalBox(Logo))
	{
		LogoSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		LogoSlot->SetVerticalAlignment(VAlign_Center);
	}
	// 나눠 준 빌드를 구분한다(프로젝트 설정 > 설명 > 프로젝트 버전, DefaultGame.ini)
	UTextBlock* Version = MakeText(*WidgetTree, 12, DimText);
	Version->SetText(FText::AsCultureInvariant(FString::Printf(TEXT("v%s"), *GetDefault<UGeneralProjectSettings>()->ProjectVersion)));
	if (UHorizontalBoxSlot* VersionSlot = TopRow->AddChildToHorizontalBox(Version))
	{
		VersionSlot->SetVerticalAlignment(VAlign_Center);
	}

	// 본문: 왼쪽 아래 버튼 줄, 오른쪽 프로필
	UHorizontalBox* Body = WidgetTree->ConstructWidget<UHorizontalBox>();
	if (UVerticalBoxSlot* BodySlot = Page->AddChildToVerticalBox(Body))
	{
		BodySlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		BodySlot->SetPadding(FMargin(BodyPadding));
	}

	UVerticalBox* Column = WidgetTree->ConstructWidget<UVerticalBox>();
	if (UHorizontalBoxSlot* ColumnSlot = Body->AddChildToHorizontalBox(Column))
	{
		ColumnSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	}
	USpacer* Gap = WidgetTree->ConstructWidget<USpacer>();
	if (UVerticalBoxSlot* GapSlot = Column->AddChildToVerticalBox(Gap))
	{
		GapSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	}
	PlayButton = MakeButton(*WidgetTree, LOCTEXT("PlayBots", "START BOT MATCH"), 26);
	AddStacked(*WidgetTree, *Column, PlayButton, PlayHeight);
	PracticeButton = MakeQuietButton(*WidgetTree, LOCTEXT("Practice", "PRACTICE"), 16);
	AddStacked(*WidgetTree, *Column, PracticeButton, ButtonHeight);
	SettingsButton = MakeQuietButton(*WidgetTree, LOCTEXT("Settings", "SETTINGS"), 16);
	AddStacked(*WidgetTree, *Column, SettingsButton, ButtonHeight);
	QuitButton = MakeQuietButton(*WidgetTree, LOCTEXT("Quit", "QUIT"), 16);
	AddStacked(*WidgetTree, *Column, QuitButton, ButtonHeight);
	MessageText = MakeText(*WidgetTree, 12, Text);
	MessageText->SetAutoWrapText(true);
	if (UVerticalBoxSlot* MessageSlot = Column->AddChildToVerticalBox(MessageText))
	{
		MessageSlot->SetPadding(FMargin(0.f, RowSpacing * 2.f, 0.f, 0.f));
	}

	USizeBox* SideSize = WidgetTree->ConstructWidget<USizeBox>();
	SideSize->SetWidthOverride(SideWidth);
	if (UHorizontalBoxSlot* SideSlot = Body->AddChildToHorizontalBox(SideSize))
	{
		SideSlot->SetPadding(FMargin(BodyPadding, 0.f, 0.f, 0.f));
	}
	ProfilePanel = WidgetTree->ConstructWidget<UWDProfileWidget>(UWDProfileWidget::StaticClass(), TEXT("ProfilePanel"));
	SideSize->SetContent(ProfilePanel);
}

void UWDMainMenuWidget::NativeOnActivated()
{
	// 로비를 거친 게임에서 돌아왔으면 그 세션에서 나온다
	if (UWDSessionSubsystem* Sessions = UWDSessionSubsystem::Get(this))
	{
		Sessions->LeaveGame();
	}

	// 접속 실패나 끊김 후 여기로 돌아왔다
	UWDGameInstance* GameInstance = Cast<UWDGameInstance>(GetGameInstance());
	const FText Error = GameInstance ? GameInstance->TakeLastError() : FText::GetEmpty();
	ShowMessage(Error, WDUIStyle::Bad);

	Super::NativeOnActivated();
}

UWidget* UWDMainMenuWidget::NativeGetDesiredFocusTarget() const
{
	return PlayButton ? PlayButton.Get() : Super::NativeGetDesiredFocusTarget();
}

void UWDMainMenuWidget::ShowMessage(const FText& Message, const FLinearColor& Color)
{
	if (MessageText)
	{
		MessageText->SetText(Message);
		MessageText->SetColorAndOpacity(FSlateColor(Color));
	}
}

bool UWDMainMenuWidget::TravelTo(const FString& Map, const FString& Options, const FText& NoMapMessage)
{
	if (Map.IsEmpty())
	{
		ShowMessage(NoMapMessage, WDUIStyle::Bad);
		return false;
	}
	// 맵이 열릴 때까지 한 번 더 눌러도 두 번 열지 않게
	for (UButton* Travel : { PlayButton.Get(), PracticeButton.Get() })
	{
		if (Travel)
		{
			Travel->SetIsEnabled(false);
		}
	}
	UGameplayStatics::OpenLevel(this, FName(*Map), true, Options);
	return true;
}

void UWDMainMenuWidget::HandlePlayClicked()
{
	const TArray<FWDMatchMap>& Maps = GetDefault<UWDMapSettings>()->MatchMaps;
	const FString Map = Maps.IsEmpty() ? FString() : UWDMapSettings::GetMapName(Maps[0].Map);
	if (TravelTo(Map, AWDGameMode::FromMenuOption, LOCTEXT("NoMatchMap", "No match map is set up.")))
	{
		ShowMessage(LOCTEXT("StartingBots", "Starting a bot match..."), WDUIStyle::Text);
	}
}

void UWDMainMenuWidget::HandlePracticeClicked()
{
	TravelTo(UWDMapSettings::GetMapName(GetDefault<UWDMapSettings>()->PracticeMap), WDPractice::Option,
		LOCTEXT("NoPracticeMap", "No practice range map is set up."));
}

void UWDMainMenuWidget::HandleSettingsClicked()
{
	const APlayerController* Controller = GetOwningPlayer();
	if (AWDLayoutHUD* HUD = Controller ? Controller->GetHUD<AWDLayoutHUD>() : nullptr)
	{
		HUD->PushMenu(SettingsClass);
	}
}

void UWDMainMenuWidget::HandleQuitClicked()
{
	UKismetSystemLibrary::QuitGame(this, GetOwningPlayer(), EQuitPreference::Quit, false);
}

#undef LOCTEXT_NAMESPACE
