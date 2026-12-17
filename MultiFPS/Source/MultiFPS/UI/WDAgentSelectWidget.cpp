// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/WDAgentSelectWidget.h"
#include "Game/WDMenuStage.h"
#include "Blueprint/WidgetTree.h"
#include "Brushes/SlateColorBrush.h"
#include "Character/WDAgentDefinition.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Image.h"
#include "Components/SizeBox.h"
#include "Components/Spacer.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "Sound/SoundBase.h"
#include "Kismet/GameplayStatics.h"
#include "Components/AudioComponent.h"
#include "Game/WDGameState.h"
#include "Player/WDPlayerController.h"
#include "Player/WDPlayerState.h"
#include "TimerManager.h"
#include "UI/WDHUDCommon.h"
#include "UI/WDUIStyle.h"
#include "Weapon/WDWeapon.h"

#define LOCTEXT_NAMESPACE "WDAgentSelect"

namespace WDAgentSelectStyle
{
	using namespace WDUIStyle;

	// 1080p 기준 크기
	constexpr float ContentWidth = 1480.f;
	constexpr float CardWidth = 156.f;
	constexpr float FeaturePortraitSize = 260.f;
	constexpr float DescriptionWidth = 620.f;
	// 설명은 14pt 세 줄로 높이를 고정한다(요원마다 상세 칸 크기가 바뀌지 않게, 넘치면 말줄임).
	// 한 줄 27px: 한글 대체 글꼴은 줄 높이가 커서 22px이면 셋째 줄이 잘려 둘째 줄에서 말줄임된다
	constexpr float DescriptionHeight = 3 * 27.f;
	constexpr float TeamWidth = 340.f;
	constexpr float AbilityIconSize = 52.f;
	constexpr float TeamPortraitSize = 44.f;
	constexpr float ConfirmWidth = 300.f;
	constexpr float ConfirmHeight = 54.f;

	/** 불투명: 뒤의 HUD가 비치지 않게. */
	const FLinearColor Screen(0.012f, 0.016f, 0.024f, 1.f);
	/** 뒤에 3D 무대(AWDMenuStage)가 있을 때. 글이 읽힐 만큼만 비친다. */
	const FLinearColor ScreenOverStage(0.012f, 0.016f, 0.024f, 0.7f);
	const FLinearColor Surface(1.f, 1.f, 1.f, 0.035f);
	const FLinearColor SurfaceStrong(1.f, 1.f, 1.f, 0.07f);
	const FLinearColor CardNormal(0.06f, 0.07f, 0.09f, 1.f);
	const FLinearColor CardHovered(0.13f, 0.15f, 0.19f, 1.f);
	const FLinearColor CardPressed(0.04f, 0.05f, 0.06f, 1.f);
	const FLinearColor Chosen(1.f, 0.8f, 0.32f, 1.f);
	const FLinearColor NoFrame(0.f, 0.f, 0.f, 0.f);

	FLinearColor GetRoleColor(EWDAgentRole Role)
	{
		return UWDAgentDefinition::GetRoleColor(Role);
	}

	UTextBlock* MakeBoldText(UWidgetTree& Tree, int32 FontSize, const FLinearColor& Color)
	{
		UTextBlock* Block = MakeText(Tree, FontSize, Color);
		FSlateFontInfo Font = Block->GetFont();
		Font.TypefaceFontName = TEXT("Bold");
		Block->SetFont(Font);
		return Block;
	}

	USizeBox* MakeSized(UWidgetTree& Tree, UWidget* Content, float Width, float Height)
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

	USpacer* MakeGap(UWidgetTree& Tree, float Size)
	{
		USpacer* Gap = Tree.ConstructWidget<USpacer>();
		Gap->SetSize(FVector2D(Size, Size));
		return Gap;
	}

	/** 초상화가 없으면 요원 색을 어둡게 채운다. */
	void SetPortrait(UImage& Image, const UWDAgentDefinition* Agent)
	{
		if (!Agent || Agent->Portrait.IsNull())
		{
			Image.SetBrush(FSlateColorBrush(FLinearColor::White));
			Image.SetColorAndOpacity(Agent ? GetRoleColor(Agent->Role) * 0.45f : SurfaceStrong);
			return;
		}
		Image.SetBrushFromSoftTexture(Agent->Portrait);
		Image.SetColorAndOpacity(FLinearColor::White);
	}

	/** 얻는 법: 궁극기 점수, 가격, 라운드마다 무료 충전(재충전). */
	FText DescribeCost(const FWDAgentAbility& Ability, const AWDWeapon& Weapon)
	{
		if (Ability.UltimateCost > 0)
		{
			return FText::Format(LOCTEXT("CostUltimate", "Ultimate  ·  {0} points"), FText::AsNumber(Ability.UltimateCost));
		}
		if (Ability.Price > 0)
		{
			return FText::Format(LOCTEXT("CostPrice", "${0} each  ·  up to {1}"), FText::AsNumber(Ability.Price), FText::AsNumber(Weapon.MagazineSize));
		}
		if (Ability.RechargeTime > 0.f)
		{
			return FText::Format(LOCTEXT("CostRecharge", "Free {0} per round  ·  recharges in {1}s"), FText::AsNumber(Ability.ChargesPerRound),
				FText::AsNumber(FMath::RoundToInt(Ability.RechargeTime)));
		}
		return FText::Format(LOCTEXT("CostFree", "Free {0} per round"), FText::AsNumber(Ability.ChargesPerRound));
	}
}

// ---- 요원 카드

void UWDAgentCardWidget::NativeOnInitialized()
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
		Button->OnHovered.AddUniqueDynamic(this, &ThisClass::HandleHovered);
		Button->OnUnhovered.AddUniqueDynamic(this, &ThisClass::HandleUnhovered);
	}
}

void UWDAgentCardWidget::BuildDefaultLayout()
{
	using namespace WDAgentSelectStyle;

	// 테두리(고르면 금색) > 버튼(어두운 카드, 가리키면 밝아짐) > 초상화 · 색 띠 · 이름 · 상태
	Frame = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("Frame"));
	Frame->SetBrushColor(NoFrame);
	Frame->SetPadding(FMargin(3.f));
	WidgetTree->RootWidget = Frame;

	Button = WidgetTree->ConstructWidget<UButton>();
	FButtonStyle Style = Button->GetStyle();
	Style.SetNormal(FSlateColorBrush(CardNormal));
	Style.SetHovered(FSlateColorBrush(CardHovered));
	Style.SetPressed(FSlateColorBrush(CardPressed));
	Style.SetDisabled(FSlateColorBrush(CardNormal));
	Style.SetNormalPadding(FMargin(0.f));
	Style.SetPressedPadding(FMargin(0.f));
	ApplyButtonSounds(Style);
	Button->SetStyle(Style);
	Frame->SetContent(Button);

	UVerticalBox* Content = WidgetTree->ConstructWidget<UVerticalBox>();
	Button->SetContent(Content);

	Portrait = WidgetTree->ConstructWidget<UImage>();
	Content->AddChildToVerticalBox(MakeSized(*WidgetTree, Portrait, CardWidth, CardWidth));
	RoleBar = WidgetTree->ConstructWidget<UImage>();
	RoleBar->SetBrush(FSlateColorBrush(FLinearColor::White));
	Content->AddChildToVerticalBox(MakeSized(*WidgetTree, RoleBar, 0.f, 4.f));

	NameText = MakeBoldText(*WidgetTree, 17, Text);
	NameText->SetJustification(ETextJustify::Center);
	if (UVerticalBoxSlot* NameSlot = Content->AddChildToVerticalBox(NameText))
	{
		NameSlot->SetPadding(FMargin(0.f, 8.f, 0.f, 0.f));
	}
	RoleText = MakeText(*WidgetTree, 11, DimText);
	RoleText->SetJustification(ETextJustify::Center);
	Content->AddChildToVerticalBox(RoleText);
	StateText = MakeBoldText(*WidgetTree, 11, Chosen);
	StateText->SetJustification(ETextJustify::Center);
	if (UVerticalBoxSlot* StateSlot = Content->AddChildToVerticalBox(StateText))
	{
		StateSlot->SetPadding(FMargin(0.f, 2.f, 0.f, 8.f));
	}
}

void UWDAgentCardWidget::SetAgent(const UWDAgentDefinition& Agent)
{
	if (Portrait)
	{
		WDAgentSelectStyle::SetPortrait(*Portrait, &Agent);
	}
	if (RoleBar)
	{
		RoleBar->SetColorAndOpacity(WDAgentSelectStyle::GetRoleColor(Agent.Role));
	}
	if (NameText)
	{
		NameText->SetText(Agent.DisplayName);
	}
	if (RoleText)
	{
		RoleText->SetText(UWDAgentDefinition::GetRoleName(Agent.Role));
	}
}

void UWDAgentCardWidget::SetState(bool bChosen, bool bAvailable, bool bLocked)
{
	using namespace WDAgentSelectStyle;

	if (Button)
	{
		Button->SetIsEnabled(!bLocked && (bAvailable || bChosen));
	}
	if (Frame)
	{
		Frame->SetBrushColor(bChosen ? Chosen : NoFrame);
	}
	SetRenderOpacity(bAvailable || bChosen ? 1.f : 0.35f);
	if (StateText)
	{
		// 빈 줄도 높이를 차지하게 공백 하나
		StateText->SetText(bChosen ? (bLocked ? LOCTEXT("CardLocked", "LOCKED IN") : LOCTEXT("CardChosen", "SELECTED"))
			: !bAvailable ? LOCTEXT("CardTaken", "TAKEN") : FText::AsCultureInvariant(TEXT(" ")));
		StateText->SetColorAndOpacity(FSlateColor(bChosen ? Chosen : DimText));
	}
}

void UWDAgentCardWidget::HandleClicked()
{
	OnClicked.ExecuteIfBound();
}

void UWDAgentCardWidget::HandleHovered()
{
	OnHovered.ExecuteIfBound();
}

void UWDAgentCardWidget::HandleUnhovered()
{
	OnUnhovered.ExecuteIfBound();
}

// ---- 화면

UWDAgentSelectWidget::UWDAgentSelectWidget(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	CardClass = UWDAgentCardWidget::StaticClass();
	// 단계 내내 유지된다
	CloseKeys.Reset();
}

void UWDAgentSelectWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();

	// 블루프린트 서브클래스가 자체 레이아웃을 쓰면 이미 루트가 있다
	if (WidgetTree && !WidgetTree->RootWidget)
	{
		BuildDefaultLayout();
	}
}

void UWDAgentSelectWidget::BuildDefaultLayout()
{
	using namespace WDAgentSelectStyle;

	// 화면 전체를 덮는 바탕(뒤 클릭도 막음) 가운데에 ContentWidth 열
	UBorder* Root = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("Root"));
	Root->SetBrushColor(Screen);
	Root->SetHorizontalAlignment(HAlign_Center);
	Root->SetVerticalAlignment(VAlign_Center);
	WidgetTree->RootWidget = Root;
	UVerticalBox* Column = WidgetTree->ConstructWidget<UVerticalBox>();
	Root->SetContent(MakeSized(*WidgetTree, Column, ContentWidth, 0.f));

	// 위: 강조 막대 · 제목 · 안내 | 남은 시간
	UHorizontalBox* Header = WidgetTree->ConstructWidget<UHorizontalBox>();
	Column->AddChildToVerticalBox(Header);
	UImage* Accent = WidgetTree->ConstructWidget<UImage>();
	Accent->SetBrush(FSlateColorBrush(Chosen));
	if (UHorizontalBoxSlot* AccentSlot = Header->AddChildToHorizontalBox(MakeSized(*WidgetTree, Accent, 6.f, 64.f)))
	{
		AccentSlot->SetVerticalAlignment(VAlign_Center);
		AccentSlot->SetPadding(FMargin(0.f, 0.f, 18.f, 0.f));
	}
	UVerticalBox* TitleBox = WidgetTree->ConstructWidget<UVerticalBox>();
	UTextBlock* Title = MakeBoldText(*WidgetTree, 36, Text);
	Title->SetText(LOCTEXT("Title", "CHOOSE YOUR AGENT"));
	TitleBox->AddChildToVerticalBox(Title);
	UTextBlock* Hint = MakeText(*WidgetTree, 13, DimText);
	Hint->SetText(LOCTEXT("Hint", "Teammates cannot play the same agent while another is free. Whoever has not chosen when the time runs out gets one."));
	TitleBox->AddChildToVerticalBox(Hint);
	if (UHorizontalBoxSlot* TitleSlot = Header->AddChildToHorizontalBox(TitleBox))
	{
		TitleSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		TitleSlot->SetVerticalAlignment(VAlign_Center);
	}
	UBorder* TimeBox = MakePanel(*WidgetTree, SurfaceStrong, 12.f);
	UVerticalBox* TimeColumn = WidgetTree->ConstructWidget<UVerticalBox>();
	UTextBlock* TimeLabel = MakeText(*WidgetTree, 11, DimText);
	TimeLabel->SetText(LOCTEXT("TimeLabel", "TIME LEFT"));
	TimeLabel->SetJustification(ETextJustify::Center);
	TimeColumn->AddChildToVerticalBox(TimeLabel);
	TimeText = MakeBoldText(*WidgetTree, 34, Warning);
	TimeText->SetJustification(ETextJustify::Center);
	TimeColumn->AddChildToVerticalBox(TimeText);
	TimeBox->SetContent(MakeSized(*WidgetTree, TimeColumn, 110.f, 0.f));
	if (UHorizontalBoxSlot* TimeSlot = Header->AddChildToHorizontalBox(TimeBox))
	{
		TimeSlot->SetVerticalAlignment(VAlign_Center);
	}

	Column->AddChildToVerticalBox(MakeGap(*WidgetTree, 28.f));

	// 가운데: 요원 상세 | 우리 팀
	UHorizontalBox* Middle = WidgetTree->ConstructWidget<UHorizontalBox>();
	Column->AddChildToVerticalBox(Middle);

	UBorder* DetailBox = MakePanel(*WidgetTree, Surface, 28.f);
	if (UHorizontalBoxSlot* DetailSlot = Middle->AddChildToHorizontalBox(DetailBox))
	{
		DetailSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	}
	UHorizontalBox* Detail = WidgetTree->ConstructWidget<UHorizontalBox>();
	DetailBox->SetContent(Detail);

	DetailFrame = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("DetailFrame"));
	DetailFrame->SetPadding(FMargin(4.f));
	DetailPortrait = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(), TEXT("DetailPortrait"));
	DetailFrame->SetContent(MakeSized(*WidgetTree, DetailPortrait, FeaturePortraitSize, FeaturePortraitSize));
	if (UHorizontalBoxSlot* PortraitSlot = Detail->AddChildToHorizontalBox(DetailFrame))
	{
		PortraitSlot->SetVerticalAlignment(VAlign_Top);
	}

	UVerticalBox* Info = WidgetTree->ConstructWidget<UVerticalBox>();
	if (UHorizontalBoxSlot* InfoSlot = Detail->AddChildToHorizontalBox(Info))
	{
		InfoSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		InfoSlot->SetPadding(FMargin(30.f, 0.f, 0.f, 0.f));
	}
	RoleChip = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("RoleChip"));
	RoleChip->SetPadding(FMargin(10.f, 3.f));
	RoleText = MakeBoldText(*WidgetTree, 12, FLinearColor(0.04f, 0.04f, 0.05f));
	RoleChip->SetContent(RoleText);
	if (UVerticalBoxSlot* ChipSlot = Info->AddChildToVerticalBox(RoleChip))
	{
		ChipSlot->SetHorizontalAlignment(HAlign_Left);
	}
	AgentNameText = MakeBoldText(*WidgetTree, 52, Text);
	ClipWithEllipsis(*AgentNameText);
	Info->AddChildToVerticalBox(AgentNameText);
	DescriptionText = MakeText(*WidgetTree, 14, DimText);
	DescriptionText->SetAutoWrapText(true);
	ClipWithEllipsis(*DescriptionText, true);
	if (UVerticalBoxSlot* DescriptionSlot = Info->AddChildToVerticalBox(MakeSized(*WidgetTree, DescriptionText, DescriptionWidth, DescriptionHeight)))
	{
		DescriptionSlot->SetHorizontalAlignment(HAlign_Left);
		DescriptionSlot->SetPadding(FMargin(0.f, 4.f, 0.f, 20.f));
	}
	UTextBlock* AbilitiesTitle = MakeBoldText(*WidgetTree, 12, DimText);
	AbilitiesTitle->SetText(LOCTEXT("AbilitiesTitle", "ABILITIES"));
	if (UVerticalBoxSlot* AbilitiesTitleSlot = Info->AddChildToVerticalBox(AbilitiesTitle))
	{
		AbilitiesTitleSlot->SetPadding(FMargin(0.f, 0.f, 0.f, 8.f));
	}
	AbilityList = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("AbilityList"));
	Info->AddChildToVerticalBox(AbilityList);

	UBorder* TeamBox = MakePanel(*WidgetTree, Surface, 20.f);
	if (UHorizontalBoxSlot* TeamSlot = Middle->AddChildToHorizontalBox(MakeSized(*WidgetTree, TeamBox, TeamWidth, 0.f)))
	{
		TeamSlot->SetPadding(FMargin(20.f, 0.f, 0.f, 0.f));
	}
	UVerticalBox* Team = WidgetTree->ConstructWidget<UVerticalBox>();
	TeamBox->SetContent(Team);
	UTextBlock* TeamTitle = MakeBoldText(*WidgetTree, 12, DimText);
	TeamTitle->SetText(LOCTEXT("TeamTitle", "YOUR TEAM"));
	if (UVerticalBoxSlot* TeamTitleSlot = Team->AddChildToVerticalBox(TeamTitle))
	{
		TeamTitleSlot->SetPadding(FMargin(0.f, 0.f, 0.f, 10.f));
	}
	TeamList = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("TeamList"));
	Team->AddChildToVerticalBox(TeamList);

	Column->AddChildToVerticalBox(MakeGap(*WidgetTree, 28.f));

	// 아래: 요원 카드 줄
	CardList = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("CardList"));
	if (UVerticalBoxSlot* CardRowSlot = Column->AddChildToVerticalBox(CardList))
	{
		CardRowSlot->SetHorizontalAlignment(HAlign_Center);
	}
	ConfirmButton = MakeButton(*WidgetTree, LOCTEXT("Confirm", "CONFIRM"), 18);
	FButtonStyle ConfirmStyle = ConfirmButton->GetStyle();
	ApplyButtonSounds(ConfirmStyle, true);
	ConfirmButton->SetStyle(ConfirmStyle);
	if (UTextBlock* ConfirmLabel = Cast<UTextBlock>(ConfirmButton->GetContent()))
	{
		ConfirmLabel->SetFont([&] { FSlateFontInfo Font = ConfirmLabel->GetFont(); Font.TypefaceFontName = TEXT("Bold"); return Font; }());
	}
	if (UVerticalBoxSlot* ConfirmSlot = Column->AddChildToVerticalBox(MakeSized(*WidgetTree, ConfirmButton, ConfirmWidth, ConfirmHeight)))
	{
		ConfirmSlot->SetHorizontalAlignment(HAlign_Center);
		ConfirmSlot->SetPadding(FMargin(0.f, 22.f, 0.f, 0.f));
	}
	UTextBlock* PickHint = MakeText(*WidgetTree, 12, DimText);
	PickHint->SetText(LOCTEXT("PickHintConfirm", "Click a card to look, then CONFIRM. You cannot change after confirming."));
	if (UVerticalBoxSlot* PickHintSlot = Column->AddChildToVerticalBox(PickHint))
	{
		PickHintSlot->SetHorizontalAlignment(HAlign_Center);
		PickHintSlot->SetPadding(FMargin(0.f, 10.f, 0.f, 0.f));
	}
}

void UWDAgentSelectWidget::NativeOnActivated()
{
	// 활성화 전에 구성한다. 활성화가 NativeGetDesiredFocusTarget으로 포커스를 옮긴다
	if (!bBound)
	{
		bBound = true;
		const UWorld* World = GetWorld();
		GameState = World ? World->GetGameState<AWDGameState>() : nullptr;
		if (ConfirmButton)
		{
			ConfirmButton->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleConfirmClicked);
		}
		if (AWDGameState* WDGameState = GameState.Get())
		{
			WDGameState->OnAgentsChanged.AddUObject(this, &ThisClass::HandleAgentsChanged);
			WDGameState->OnPlayersChanged.AddUObject(this, &ThisClass::HandleAgentsChanged);
			WDGameState->OnPhaseChanged.AddUObject(this, &ThisClass::HandlePhaseChanged);
		}
		if (World)
		{
			World->GetTimerManager().SetTimer(TimeTimer, this, &ThisClass::UpdateTime, 0.25f, true);
		}
	}
	// 맵에 결과 무대가 있으면 거기 선 우리 팀이 비치게 바탕을 반투명으로(없으면 불투명 그대로)
	UBorder* Root = WidgetTree ? Cast<UBorder>(WidgetTree->RootWidget) : nullptr;
	if (Root && AWDMenuStage::FindStage(GetWorld(), EWDMenuStageLineup::Victory))
	{
		Root->SetBrushColor(WDAgentSelectStyle::ScreenOverStage);
	}
	RebuildCards();
	Refresh();
	UpdateTime();

	Super::NativeOnActivated();
}

void UWDAgentSelectWidget::NativeOnDeactivated()
{
	if (bBound)
	{
		bBound = false;
		if (AWDGameState* WDGameState = GameState.Get())
		{
			WDGameState->OnAgentsChanged.RemoveAll(this);
			WDGameState->OnPlayersChanged.RemoveAll(this);
			WDGameState->OnPhaseChanged.RemoveAll(this);
		}
		if (const UWorld* World = GetWorld())
		{
			World->GetTimerManager().ClearTimer(TimeTimer);
		}
	}
	Super::NativeOnDeactivated();
}

void UWDAgentSelectWidget::HandleAgentsChanged(AWDGameState* InGameState)
{
	RebuildCards();
	Refresh();
}

void UWDAgentSelectWidget::HandlePhaseChanged(AWDGameState* InGameState)
{
	// 첫 라운드가 시작된다: 비켜난다
	if (!InGameState || !InGameState->IsAgentSelectPhase())
	{
		DeactivateWidget();
		return;
	}
	UpdateTime();
}

void UWDAgentSelectWidget::RebuildCards()
{
	const AWDGameState* WDGameState = GameState.Get();
	const TConstArrayView<TObjectPtr<const UWDAgentDefinition>> Agents = WDGameState ? WDGameState->GetAgents() : TConstArrayView<TObjectPtr<const UWDAgentDefinition>>();
	bool bSame = Agents.Num() == Cards.Num();
	for (int32 Index = 0; bSame && Index < Agents.Num(); ++Index)
	{
		bSame = Cards[Index].Agent.Get() == Agents[Index];
	}
	if (bSame || !CardList)
	{
		return;
	}

	Cards.Reset();
	CardList->ClearChildren();
	for (const UWDAgentDefinition* Agent : Agents)
	{
		UWDAgentCardWidget* Card = Agent ? CreateWidget<UWDAgentCardWidget>(this, CardClass ? CardClass.Get() : UWDAgentCardWidget::StaticClass()) : nullptr;
		if (!Card)
		{
			continue;
		}
		Card->SetAgent(*Agent);
		const TWeakObjectPtr<const UWDAgentDefinition> WeakAgent = Agent;
		Card->OnClicked.BindWeakLambda(this, [this, WeakAgent]() { Pick(WeakAgent.Get()); });
		Card->OnHovered.BindWeakLambda(this, [this, WeakAgent]() { HoveredAgent = WeakAgent; ShowDetails(WeakAgent.Get()); });
		Card->OnUnhovered.BindWeakLambda(this, [this, WeakAgent]()
		{
			if (HoveredAgent == WeakAgent)
			{
				HoveredAgent.Reset();
				ShowDetails(nullptr);
			}
		});

		if (UHorizontalBoxSlot* CardSlot = Cast<UHorizontalBoxSlot>(CardList->AddChild(Card)))
		{
			CardSlot->SetPadding(FMargin(8.f, 0.f));
		}
		Cards.Add({ Card, Agent });
	}
}

void UWDAgentSelectWidget::Refresh()
{
	const AWDGameState* WDGameState = GameState.Get();
	const AWDPlayerState* LocalState = GetOwningPlayerState<AWDPlayerState>();
	const bool bLocked = IsLocked();
	// 확정 전에 팀원이 먼저 확정해 자리가 없어졌다
	if (!bLocked && PickedAgent.IsValid() && !(WDGameState && WDGameState->CanChooseAgent(LocalState, PickedAgent.Get())))
	{
		PickedAgent.Reset();
	}
	const UWDAgentDefinition* ChosenAgent = GetChosenAgent();
	const bool bChosenAvailable = WDGameState && WDGameState->CanChooseAgent(LocalState, ChosenAgent);
	for (const FAgentCard& Card : Cards)
	{
		if (UWDAgentCardWidget* Widget = Card.Widget.Get())
		{
			const UWDAgentDefinition* Agent = Card.Agent.Get();
			// 로비에서 넘어온 요원이 지금은 자리가 없으면 고른 것으로 보이지 않게
			const bool bChosen = Agent && Agent == ChosenAgent && (bLocked || bChosenAvailable);
			Widget->SetState(bChosen, WDGameState && WDGameState->CanChooseAgent(LocalState, Agent), bLocked);
		}
	}
	if (ConfirmButton)
	{
		ConfirmButton->SetIsEnabled(!bLocked && ChosenAgent && bChosenAvailable);
		if (UTextBlock* ConfirmLabel = Cast<UTextBlock>(ConfirmButton->GetContent()))
		{
			ConfirmLabel->SetText(bLocked ? LOCTEXT("ConfirmDone", "LOCKED IN") : LOCTEXT("Confirm", "CONFIRM"));
		}
	}
	ShowDetails(HoveredAgent.Get());

	if (!TeamList || !WDGameState || !LocalState)
	{
		return;
	}
	TeamList->ClearChildren();
	for (const APlayerState* Other : WDGameState->PlayerArray)
	{
		const AWDPlayerState* Teammate = Cast<AWDPlayerState>(Other);
		if (Teammate && Teammate->GetTeamIndex() == LocalState->GetTeamIndex())
		{
			if (UVerticalBoxSlot* LineSlot = Cast<UVerticalBoxSlot>(TeamList->AddChild(MakeTeammateRow(*Teammate, Teammate == LocalState))))
			{
				LineSlot->SetPadding(FMargin(0.f, 3.f));
			}
		}
	}
}

UWidget* UWDAgentSelectWidget::MakeTeammateRow(const AWDPlayerState& Teammate, bool bLocal)
{
	using namespace WDAgentSelectStyle;

	const UWDAgentDefinition* Agent = Teammate.GetAgent();
	UBorder* Line = MakePanel(*WidgetTree, bLocal ? SurfaceStrong : Surface, 6.f);
	UHorizontalBox* Content = WidgetTree->ConstructWidget<UHorizontalBox>();
	Line->SetContent(Content);

	UImage* Mini = WidgetTree->ConstructWidget<UImage>();
	SetPortrait(*Mini, Agent);
	Content->AddChildToHorizontalBox(MakeSized(*WidgetTree, Mini, TeamPortraitSize, TeamPortraitSize));

	UVerticalBox* Names = WidgetTree->ConstructWidget<UVerticalBox>();
	UTextBlock* PlayerName = MakeBoldText(*WidgetTree, 13, bLocal ? OwnMark : Text);
	PlayerName->SetText(FText::AsCultureInvariant(Teammate.GetPlayerName()));
	Names->AddChildToVerticalBox(PlayerName);
	// 사람은 확정해야 정해진 것. 로비에서 넘어온 요원은 흐리게
	const bool bDecided = Agent && (Teammate.IsABot() || Teammate.IsAgentLocked());
	UTextBlock* AgentName = MakeText(*WidgetTree, 12, bDecided ? GetRoleColor(Agent->Role) : Agent ? DimText : Warning);
	AgentName->SetText(Agent ? (bDecided ? Agent->DisplayName : FText::Format(LOCTEXT("Considering", "{0}?"), Agent->DisplayName)) : LOCTEXT("Choosing", "choosing..."));
	Names->AddChildToVerticalBox(AgentName);
	if (UHorizontalBoxSlot* NamesSlot = Content->AddChildToHorizontalBox(Names))
	{
		NamesSlot->SetVerticalAlignment(VAlign_Center);
		NamesSlot->SetPadding(FMargin(12.f, 0.f, 0.f, 0.f));
	}
	return Line;
}

void UWDAgentSelectWidget::UpdateTime()
{
	const AWDGameState* WDGameState = GameState.Get();
	if (TimeText && WDGameState)
	{
		TimeText->SetText(FText::AsNumber(FMath::CeilToInt(FMath::Max(WDGameState->GetPhaseTimeRemaining(), 0.f))));
	}
}

void UWDAgentSelectWidget::ShowDetails(const UWDAgentDefinition* Agent)
{
	using namespace WDAgentSelectStyle;

	if (!Agent)
	{
		Agent = GetChosenAgent();
	}
	if (!Agent && Cards.Num() > 0)
	{
		Agent = Cards[0].Agent.Get();
	}
	const FLinearColor RoleColor = Agent ? GetRoleColor(Agent->Role) : DimText;
	if (DetailPortrait)
	{
		SetPortrait(*DetailPortrait, Agent);
	}
	if (DetailFrame)
	{
		DetailFrame->SetBrushColor(RoleColor);
	}
	if (RoleChip)
	{
		RoleChip->SetBrushColor(RoleColor);
	}
	if (RoleText)
	{
		RoleText->SetText(Agent ? UWDAgentDefinition::GetRoleName(Agent->Role) : FText::GetEmpty());
	}
	if (AgentNameText)
	{
		AgentNameText->SetText(Agent ? Agent->DisplayName : LOCTEXT("PickPrompt", "Pick an agent"));
	}
	if (DescriptionText)
	{
		DescriptionText->SetText(Agent ? Agent->Description : FText::GetEmpty());
		// 잘린 글은 올려 보면 전부 보인다
		DescriptionText->SetToolTipText(Agent ? Agent->Description : FText::GetEmpty());
	}
	if (!AbilityList)
	{
		return;
	}
	AbilityList->ClearChildren();
	for (int32 Index = 0; Agent && Index < Agent->Abilities.Num(); ++Index)
	{
		if (UWidget* AbilityRow = MakeAbilityRow(Agent->Abilities[Index]))
		{
			if (UVerticalBoxSlot* AbilitySlot = Cast<UVerticalBoxSlot>(AbilityList->AddChild(AbilityRow)))
			{
				AbilitySlot->SetPadding(FMargin(0.f, 4.f));
			}
		}
	}
}

UWidget* UWDAgentSelectWidget::MakeAbilityRow(const FWDAgentAbility& Ability)
{
	using namespace WDAgentSelectStyle;

	const AWDWeapon* Weapon = Ability.WeaponClass ? GetDefault<AWDWeapon>(Ability.WeaponClass) : nullptr;
	if (!Weapon)
	{
		return nullptr;
	}
	UHorizontalBox* Line = WidgetTree->ConstructWidget<UHorizontalBox>();

	// 아이콘은 스킬 바와 같은 그림
	UImage* Icon = WidgetTree->ConstructWidget<UImage>();
	if (Weapon->Icon.IsNull())
	{
		Icon->SetBrush(FSlateColorBrush(SurfaceStrong));
	}
	else
	{
		Icon->SetBrushFromSoftTexture(Weapon->Icon);
	}
	Line->AddChildToHorizontalBox(MakeSized(*WidgetTree, Icon, AbilityIconSize, AbilityIconSize));

	UBorder* KeyBadge = MakePanel(*WidgetTree, SurfaceStrong, 0.f);
	KeyBadge->SetHorizontalAlignment(HAlign_Center);
	KeyBadge->SetVerticalAlignment(VAlign_Center);
	UTextBlock* KeyText = MakeBoldText(*WidgetTree, 15, Text);
	KeyText->SetText(WDHUD::GetSlotKeyName(GetOwningPlayer<AWDPlayerController>(), Weapon->Slot));
	KeyBadge->SetContent(KeyText);
	if (UHorizontalBoxSlot* KeySlot = Line->AddChildToHorizontalBox(MakeSized(*WidgetTree, KeyBadge, 34.f, 34.f)))
	{
		KeySlot->SetVerticalAlignment(VAlign_Center);
		KeySlot->SetPadding(FMargin(14.f, 0.f, 14.f, 0.f));
	}

	UVerticalBox* Names = WidgetTree->ConstructWidget<UVerticalBox>();
	UTextBlock* AbilityName = MakeBoldText(*WidgetTree, 17, Text);
	AbilityName->SetText(Weapon->DisplayName);
	ClipWithEllipsis(*AbilityName);
	Names->AddChildToVerticalBox(AbilityName);
	UTextBlock* Cost = MakeText(*WidgetTree, 12, Ability.UltimateCost > 0 ? Chosen : DimText);
	Cost->SetText(DescribeCost(Ability, *Weapon));
	ClipWithEllipsis(*Cost);
	Names->AddChildToVerticalBox(Cost);
	// 남은 너비만 쓴다: 이름이 길어도 상세 칸이 넓어지지 않고 말줄임
	if (UHorizontalBoxSlot* NamesSlot = Line->AddChildToHorizontalBox(Names))
	{
		NamesSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		NamesSlot->SetVerticalAlignment(VAlign_Center);
	}
	return Line;
}

void UWDAgentSelectWidget::Pick(const UWDAgentDefinition* Agent)
{
	const AWDGameState* WDGameState = GameState.Get();
	if (!IsLocked() && WDGameState && WDGameState->CanChooseAgent(GetOwningPlayerState<AWDPlayerState>(), Agent))
	{
		// 이미 고른 요원을 다시 누르면 말하지 않는다
		if (Agent && Agent != GetChosenAgent() && !Agent->SelectLines.IsEmpty())
		{
			if (SelectVoice)
			{
				SelectVoice->Stop();
			}
			const FWDVoiceLine& Line = Agent->SelectLines[FMath::RandRange(0, Agent->SelectLines.Num() - 1)];
			SelectVoice = Line.Sound ? UGameplayStatics::SpawnSound2D(this, Line.Sound) : nullptr;
		}
		PickedAgent = Agent;
		Refresh();
	}
}

void UWDAgentSelectWidget::HandleConfirmClicked()
{
	AWDPlayerController* Controller = GetOwningPlayer<AWDPlayerController>();
	const UWDAgentDefinition* Agent = GetChosenAgent();
	if (Controller && Agent && !IsLocked())
	{
		Controller->ServerChooseAgent(Agent);
		// 서버 확정이 돌아올 때까지 두 번 누르지 않게
		ConfirmButton->SetIsEnabled(false);
	}
}

const UWDAgentDefinition* UWDAgentSelectWidget::GetChosenAgent() const
{
	const AWDPlayerState* LocalState = GetOwningPlayerState<AWDPlayerState>();
	if (LocalState && LocalState->IsAgentLocked())
	{
		return LocalState->GetAgent();
	}
	return PickedAgent.IsValid() ? PickedAgent.Get() : LocalState ? LocalState->GetAgent() : nullptr;
}

bool UWDAgentSelectWidget::IsLocked() const
{
	const AWDPlayerState* LocalState = GetOwningPlayerState<AWDPlayerState>();
	return LocalState && LocalState->IsAgentLocked();
}

#undef LOCTEXT_NAMESPACE
