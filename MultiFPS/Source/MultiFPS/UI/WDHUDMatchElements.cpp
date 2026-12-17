// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/WDHUDMatchElements.h"
#include "AbilitySystem/WDAttributeSet.h"
#include "AbilitySystemComponent.h"
#include "Blueprint/WidgetLayoutLibrary.h"
#include "Blueprint/WidgetTree.h"
#include "Camera/PlayerCameraManager.h"
#include "Character/WDAgentDefinition.h"
#include "Character/WDCharacter.h"
#include "Character/WDFirstPersonAnimComponent.h"
#include "Comms/WDChatComponent.h"
#include "WDPingComponent.h"
#include "Components/Border.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/CapsuleComponent.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Image.h"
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
#include "Game/WDHighlightReplay.h"
#include "Game/WDMenuStage.h"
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
#include "UI/WDHUDCommon.h"

#define LOCTEXT_NAMESPACE "WDHUD"

namespace WDHUD
{
	constexpr float ClockInterval = 1.f;
	/** 위 점수판의 요원 초상화 한 변. */
	constexpr float PortraitSize = 44.f;

	FText FormatTime(float Seconds)
	{
		const int32 Total = FMath::CeilToInt(FMath::Max(Seconds, 0.f));
		return FText::AsCultureInvariant(FString::Printf(TEXT("%d:%02d"), Total / 60, Total % 60));
	}

	FText GetTeamName(int32 Team)
	{
		return AWDGameState::GetTeamName(Team);
	}

	/** 로컬 팀이 먼저, 나머지는 순서대로. */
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
}

// ---- 경기 상태

void UWDMatchStatusWidget::BuildDefaultLayout(UCanvasPanel& Root)
{
	using namespace WDUIStyle;

	// 위 가운데 한 줄: [로컬 팀 초상화 · 점수] [시간 · 라운드] [상대 점수 · 초상화]
	UHorizontalBox* TopRow = WidgetTree->ConstructWidget<UHorizontalBox>();
	AddToCanvas(Root, TopRow, FVector2D(0.5f, 0.f), FVector2D(0.5f, 0.f), FVector2D(0.f, HUDMargin * 0.5f));

	LeftTeamBox = WidgetTree->ConstructWidget<UHorizontalBox>();
	if (UHorizontalBoxSlot* LeftSlot = TopRow->AddChildToHorizontalBox(LeftTeamBox))
	{
		LeftSlot->SetVerticalAlignment(VAlign_Top);
	}

	UVerticalBox* Column = WidgetTree->ConstructWidget<UVerticalBox>();
	if (UHorizontalBoxSlot* CentreSlot = TopRow->AddChildToHorizontalBox(Column))
	{
		CentreSlot->SetPadding(FMargin(8.f, 0.f));
		CentreSlot->SetVerticalAlignment(VAlign_Top);
	}

	RightTeamBox = WidgetTree->ConstructWidget<UHorizontalBox>();
	if (UHorizontalBoxSlot* RightSlot = TopRow->AddChildToHorizontalBox(RightTeamBox))
	{
		RightSlot->SetVerticalAlignment(VAlign_Top);
	}

	UBorder* Time = MakePanel(*WidgetTree, HUDPanel, 0.f);
	Time->SetPadding(FMargin(14.f, 6.f));
	TimeText = MakeText(24, Text);
	Time->SetContent(TimeText);
	TimePanel = Time;
	if (UVerticalBoxSlot* TimeSlot = Column->AddChildToVerticalBox(Time))
	{
		TimeSlot->SetHorizontalAlignment(HAlign_Center);
		TimeSlot->SetPadding(FMargin(0.f, 0.f, 0.f, 4.f));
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
		OldGameState->OnAgentsChanged.RemoveAll(this);
	}
	if (NewGameState)
	{
		NewGameState->OnScoresChanged.AddUObject(this, &ThisClass::HandleScoresChanged);
		NewGameState->OnPhaseChanged.AddUObject(this, &ThisClass::HandlePhaseChanged);
		NewGameState->OnPlayersChanged.AddUObject(this, &ThisClass::HandlePlayersChanged);
		NewGameState->OnAgentsChanged.AddUObject(this, &ThisClass::HandleAgentsChanged);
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

void UWDMatchStatusWidget::HandleAgentsChanged(AWDGameState* ChangedGameState)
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
	if (!LeftTeamBox || !RightTeamBox)
	{
		return;
	}
	LeftTeamBox->ClearChildren();
	RightTeamBox->ClearChildren();

	const AWDGameState* WDGameState = GetWDGameState();
	if (!WDGameState)
	{
		return;
	}

	using namespace WDUIStyle;
	const int32 LocalTeam = GetLocalTeam();
	for (const int32 Team : WDHUD::GetTeamDisplayOrder(*WDGameState, LocalTeam))
	{
		// 첫 팀(로컬 팀)은 시간 왼쪽, 나머지는 오른쪽
		const bool bLeft = TeamCells.IsEmpty();
		UHorizontalBox* Side = bLeft ? LeftTeamBox.Get() : RightTeamBox.Get();
		const FLinearColor Color = GetTeamColor(Team, LocalTeam);

		UHorizontalBox* AliveBox = WidgetTree->ConstructWidget<UHorizontalBox>();
		UBorder* Frame = MakePanel(*WidgetTree, FLinearColor(Color.R, Color.G, Color.B, 0.35f), 0.f);
		Frame->SetPadding(FMargin(14.f, 4.f));
		UTextBlock* Score = MakeText(28, Text);
		Score->SetJustification(ETextJustify::Center);
		Frame->SetContent(WDHUD::MakeSizeBox(*WidgetTree, Score, 36.f, 0.f));

		// 점수가 시간 쪽, 초상화가 바깥쪽
		UWidget* Inner = Frame;
		UWidget* Outer = AliveBox;
		if (UHorizontalBoxSlot* FirstSlot = Side->AddChildToHorizontalBox(bLeft ? Outer : Inner))
		{
			FirstSlot->SetVerticalAlignment(VAlign_Center);
			FirstSlot->SetPadding(FMargin(0.f, 0.f, 6.f, 0.f));
		}
		if (UHorizontalBoxSlot* SecondSlot = Side->AddChildToHorizontalBox(bLeft ? Inner : Outer))
		{
			SecondSlot->SetVerticalAlignment(VAlign_Center);
		}

		FTeamCells& Cells = TeamCells.AddDefaulted_GetRef();
		Cells.Team = Team;
		Cells.bLeft = bLeft;
		Cells.Panel = Frame;
		Cells.Score = Score;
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
		// 산 사람이 먼저, 같은 상태끼리는 이름순(플레이어 배열 순서는 머신마다 다를 수 있다)
		TArray<const AWDPlayerState*> Members;
		for (const APlayerState* Player : WDGameState->PlayerArray)
		{
			const AWDPlayerState* WDPlayer = Cast<AWDPlayerState>(Player);
			if (WDPlayer && !WDPlayer->IsOnlyASpectator() && WDPlayer->GetTeamIndex() == Cells.Team)
			{
				Members.Add(WDPlayer);
			}
		}
		Members.Sort([](const AWDPlayerState& A, const AWDPlayerState& B)
		{
			return A.IsAlive() != B.IsAlive() ? A.IsAlive() : A.GetPlayerName() < B.GetPlayerName();
		});
		TArray<FShownMember> Shown;
		for (const AWDPlayerState* Member : Members)
		{
			Shown.Add({ Member->GetAgent(), Member->IsAlive() });
		}
		UHorizontalBox* AliveBox = Cells.AliveBox.Get();
		if (!AliveBox || (Cells.bShownOnce && Shown == Cells.Shown))
		{
			continue;
		}
		Cells.Shown = Shown;
		Cells.bShownOnce = true;

		// 왼쪽 팀은 거꾸로 놓아 산 사람이 점수(가운데) 쪽에 오게 한다
		AliveBox->ClearChildren();
		const FLinearColor Color = GetTeamColor(Cells.Team, LocalTeam);
		for (int32 Index = 0; Index < Shown.Num(); ++Index)
		{
			const FShownMember& Member = Shown[Cells.bLeft ? Shown.Num() - 1 - Index : Index];
			UBorder* Frame = MakePanel(*WidgetTree, Member.bAlive ? Color : FLinearColor(0.3f, 0.3f, 0.3f, 0.6f), 0.f);
			Frame->SetPadding(FMargin(2.f));
			UTexture2D* Portrait = Member.Agent ? Member.Agent->Portrait.LoadSynchronous() : nullptr;
			if (Portrait)
			{
				UImage* Image = WidgetTree->ConstructWidget<UImage>();
				Image->SetBrushFromTexture(Portrait);
				Image->SetColorAndOpacity(Member.bAlive ? FLinearColor::White : FLinearColor(0.2f, 0.2f, 0.2f, 0.7f));
				Frame->SetContent(Image);
			}
			else
			{
				Frame->SetBrushColor(Member.bAlive ? Color : FLinearColor(1.f, 1.f, 1.f, 0.12f));
			}
			if (UHorizontalBoxSlot* MarkSlot = AliveBox->AddChildToHorizontalBox(WDHUD::MakeSizeBox(*WidgetTree, Frame, WDHUD::PortraitSize, WDHUD::PortraitSize)))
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
	// 게임 모드가 매치를 리셋할 때 팀 수를 정한다
	if (LeftTeamBox && TeamCells.Num() != WDGameState->GetNumTeams())
	{
		RebuildTeams();
		return;
	}

	for (const FTeamCells& Cells : TeamCells)
	{
		const int32 Score = WDGameState->GetTeamScore(Cells.Team);
		SetTextIfChanged(Cells.Score.Get(), FText::AsNumber(Score));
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
			// 구매 단계와 폭탄 신관은 각자의 색으로 카운트다운한다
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

// ---- 경기 배너

void UWDMatchBannerWidget::BuildDefaultLayout(UCanvasPanel& Root)
{
	using namespace WDUIStyle;

	UBorder* Frame = MakePanel(*WidgetTree, FLinearColor(0.f, 0.f, 0.f, 0.55f), 0.f);
	Frame->SetPadding(FMargin(28.f, 14.f));
	UCanvasPanelSlot* PanelSlot = AddToCanvas(Root, Frame, FVector2D(0.5f, 0.2f), FVector2D(0.5f, 0.f), FVector2D::ZeroVector);
	BannerSlot = PanelSlot;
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
	bool bOnVictoryStage = false;
	bool bInHighlight = false;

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
			// 결과 무대가 있으면 MVP는 카드(UWDMvpCardWidget)가 보여 준다
			const AWDMenuStage* Stage = AWDMenuStage::FindStage(GetWorld(), EWDMenuStageLineup::Victory);
			bOnVictoryStage = Stage != nullptr;
			// 하이라이트 동안엔 화면을 비운다. 카운트다운 갱신은 계속해 끝나면 다시 뜬다
			bInHighlight = Stage && Stage->GetHighlightReplay();
			const AWDPlayerState* MVP = bOnVictoryStage ? nullptr : WDGameState->GetMatchMvp(LocalTeam);
			if (MVP)
			{
				SubtitleParts.Add(FText::Format(LOCTEXT("MatchMVP", "MVP {0}  {1} / {2} / {3}"), FText::AsCultureInvariant(MVP->GetPlayerName()),
					FText::AsNumber(MVP->GetKills()), FText::AsNumber(MVP->GetDeaths()), FText::AsNumber(MVP->GetAssists())));
			}
			if (TimeLeft >= 0.f)
			{
				SubtitleParts.Add(FText::Format(LOCTEXT("NextMatchIn", "Next match in {0}"), FText::AsNumber(FMath::CeilToInt(TimeLeft))));
			}
			// 결과의 경험치는 플레이어 상태와 함께 도착하며 카운트다운의 갱신이 가져간다
			const AWDPlayerState* LocalState = GetWDPlayerState();
			if (LocalState && LocalState->GetMatchProgress().Result != EWDMatchResult::None)
			{
				Experience = FText::Format(LOCTEXT("MatchExperience", "+{0} XP this match   LEVEL {1}"),
					FText::AsNumber(LocalState->GetMatchProgress().Experience), FText::AsNumber(LocalState->GetPlayerLevel()));
			}
		}
	}

	const bool bShow = !Title.IsEmpty();
	SetVisible(BannerPanel, bShow && !bInHighlight);
	if (UCanvasPanelSlot* PanelSlot = BannerSlot.Get())
	{
		const FVector2D Anchor(0.5f, bOnVictoryStage ? 0.05f : 0.2f);
		PanelSlot->SetAnchors(FAnchors(Anchor.X, Anchor.Y));
	}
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

// ---- 점수판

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
	// 이 시점에 컨텍스트는 이미 비워졌다. UpdateBindings가 잡고 있던 것을 여기서 놓는다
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

	// 매치 후에는 결과 배너 아래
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
		const TArray<AWDPlayerState*> Roster = WDGameState->GetTeamRanking(Team);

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
			// 상대 팀이 쓸 수 있는 금액은 숨긴다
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

	// 매치 후: 로컬 플레이어의 성과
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


void UWDSpectateWidget::BuildDefaultLayout(UCanvasPanel& Root)
{
	using namespace WDUIStyle;

	// 하늘 · 밝은 벽 위에서도 이름이 읽히게 어두운 판 위에 둔다
	UBorder* TopFrame = MakePanel(*WidgetTree, HUDPanel, 0.f);
	TopFrame->SetPadding(FMargin(18.f, 6.f));
	WatchedPanel = TopFrame;
	AddToCanvas(Root, TopFrame, FVector2D(0.5f, 0.1f), FVector2D(0.5f, 0.f), FVector2D::ZeroVector);
	UVerticalBox* Top = WidgetTree->ConstructWidget<UVerticalBox>();
	TopFrame->SetContent(Top);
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

	UBorder* BottomFrame = MakePanel(*WidgetTree, HUDPanel, 0.f);
	BottomFrame->SetPadding(FMargin(18.f, 6.f));
	AddToCanvas(Root, BottomFrame, FVector2D(0.5f, 0.86f), FVector2D(0.5f, 0.f), FVector2D::ZeroVector);
	UVerticalBox* Bottom = WidgetTree->ConstructWidget<UVerticalBox>();
	BottomFrame->SetContent(Bottom);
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
	// 힌트에 키 이름을 표시한다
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
	SetVisible(WatchedPanel, Watched != nullptr);
	SetVisible(TitleText, Watched != nullptr);
	SetVisible(NameText, Watched != nullptr);
	if (Watched)
	{
		SetTextIfChanged(NameText, FText::FromString(Watched->GetPlayerName()));
	}

	// 다음 라운드까지 탈락. 카운트다운은 이 라운드가 결정된 뒤에 시작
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

// ---- 폭탄

namespace WDHUD
{
	// 설치/해체 바는 몇 초에 걸쳐 차오르며, 타이머로 부드럽게 유지한다
	constexpr float BombProgressInterval = 0.05f;
	// 설치 지역에 들어섰는지 · 폭탄에 다가갔는지 보는 간격
	constexpr float BombHintInterval = 0.25f;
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
	StopTimer(HintTimer);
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

	if (bActing)
	{
		StopTimer(HintTimer);
		SetVisible(HintText, false);
	}
	else
	{
		RefreshHint();
	}
}

void UWDBombWidget::RefreshHint()
{
	const AWDGameState* WDGameState = GetWDGameState();
	const AWDBomb* Bomb = WDGameState ? WDGameState->GetBomb() : nullptr;
	const AWDBomb* NowPlanted = Bomb && Bomb->GetState() == EWDBombState::Planted ? Bomb : nullptr;
	if (NowPlanted != PlantedBomb.Get())
	{
		PlantedBomb = NowPlanted;
		PlantedHintEndTime = GetWorld()->GetTimeSeconds() + PlantedHintDuration;
	}

	bool bWatchPosition = false;
	const FText Hint = MakeHint(bWatchPosition);
	SetTextIfChanged(HintText, Hint);
	SetVisible(HintText, !Hint.IsEmpty());
	if (bWatchPosition)
	{
		StartTimer(HintTimer, this, &ThisClass::RefreshHint, WDHUD::BombHintInterval);
	}
	else
	{
		StopTimer(HintTimer);
	}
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

FText UWDBombWidget::MakeHint(bool& bOutWatchPosition) const
{
	bOutWatchPosition = false;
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
		// 들고 다니는 내내 화면 가운데를 가리지 않게, 설치할 수 있는 곳에서만
		if (Bomb->GetCarrier() != Character)
		{
			return FText::GetEmpty();
		}
		bOutWatchPosition = true;
		if (!AWDBombSite::FindAt(GetWorld(), Character->GetActorLocation()))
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
	{
		// 설치 직후 잠깐 양 팀에, 그 뒤엔 해체할 수비가 폭탄 가까이 왔을 때만
		const bool bJustPlanted = GetWorld()->GetTimeSeconds() < PlantedHintEndTime;
		const bool bNear = !bAttacker && FVector::DistSquared(Character->GetActorLocation(), Bomb->GetActorLocation()) <= FMath::Square(DefuseHintRange);
		bOutWatchPosition = bJustPlanted || !bAttacker;
		if (!bJustPlanted && !bNear)
		{
			return FText::GetEmpty();
		}
		return bAttacker ? FText::Format(LOCTEXT("BombPlantedAttackHint", "Bomb planted at {0}: hold the site until it goes off"), SiteName)
			: FText::Format(LOCTEXT("BombPlantedDefendHint", "Bomb planted at {0}: hold [{1}] next to it to defuse"), SiteName, UseKey);
	}
	default:
		return FText::GetEmpty();
	}
}

void UWDMvpCardWidget::BuildDefaultLayout(UCanvasPanel& Root)
{
	using namespace WDUIStyle;

	UBorder* Frame = MakePanel(*WidgetTree, FLinearColor(0.f, 0.f, 0.f, 0.62f), 0.f);
	Frame->SetPadding(FMargin(26.f, 22.f));
	USizeBox* Width = WidgetTree->ConstructWidget<USizeBox>();
	Width->SetWidthOverride(400.f);
	Width->SetContent(Frame);
	// 화면 오른쪽 가운데. 무대 카메라가 MVP를 왼쪽에 두고 비워 둔 자리
	AddToCanvas(Root, Width, FVector2D(0.94f, 0.52f), FVector2D(1.f, 0.5f), FVector2D::ZeroVector);
	CardPanel = Width;

	UVerticalBox* Column = WidgetTree->ConstructWidget<UVerticalBox>();
	Frame->SetContent(Column);
	UTextBlock* CardTitle = MakeText(22, Warning);
	CardTitle->SetText(LOCTEXT("MvpTitle", "MATCH MVP"));
	Column->AddChildToVerticalBox(CardTitle)->SetPadding(FMargin(0.f, 0.f, 0.f, 10.f));

	UHorizontalBox* Header = WidgetTree->ConstructWidget<UHorizontalBox>();
	Column->AddChildToVerticalBox(Header);
	USizeBox* PortraitSize = WidgetTree->ConstructWidget<USizeBox>();
	PortraitSize->SetWidthOverride(88.f);
	PortraitSize->SetHeightOverride(88.f);
	PortraitImage = WidgetTree->ConstructWidget<UImage>();
	PortraitSize->SetContent(PortraitImage);
	Header->AddChildToHorizontalBox(PortraitSize)->SetVerticalAlignment(VAlign_Center);
	UVerticalBox* Who = WidgetTree->ConstructWidget<UVerticalBox>();
	if (UHorizontalBoxSlot* WhoSlot = Header->AddChildToHorizontalBox(Who))
	{
		WhoSlot->SetPadding(FMargin(16.f, 0.f, 0.f, 0.f));
		WhoSlot->SetVerticalAlignment(VAlign_Center);
	}
	NameText = MakeText(32, Text);
	Who->AddChildToVerticalBox(NameText);
	AgentText = MakeText(16, DimText);
	Who->AddChildToVerticalBox(AgentText);

	UHorizontalBox* ScoreLine = WidgetTree->ConstructWidget<UHorizontalBox>();
	Column->AddChildToVerticalBox(ScoreLine)->SetPadding(FMargin(0.f, 18.f, 0.f, 10.f));
	UTextBlock* ScoreLabel = MakeText(16, DimText);
	ScoreLabel->SetText(LOCTEXT("MvpCombatScore", "COMBAT SCORE"));
	if (UHorizontalBoxSlot* LabelSlot = ScoreLine->AddChildToHorizontalBox(ScoreLabel))
	{
		LabelSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		LabelSlot->SetVerticalAlignment(VAlign_Center);
	}
	ScoreText = MakeText(40, Warning);
	ScoreLine->AddChildToHorizontalBox(ScoreText)->SetVerticalAlignment(VAlign_Center);

	StatsBox = WidgetTree->ConstructWidget<UVerticalBox>();
	Column->AddChildToVerticalBox(StatsBox);
	CardPanel->SetVisibility(ESlateVisibility::Collapsed);

	// 하이라이트: 왼쪽 아래, 화면 가운데(조준점 쪽)를 가리지 않게
	UBorder* HighlightFrame = MakePanel(*WidgetTree, FLinearColor(0.f, 0.f, 0.f, 0.5f), 0.f);
	HighlightFrame->SetPadding(FMargin(22.f, 16.f));
	AddToCanvas(Root, HighlightFrame, FVector2D(0.04f, 0.9f), FVector2D(0.f, 1.f), FVector2D::ZeroVector);
	HighlightPanel = HighlightFrame;
	UVerticalBox* HighlightColumn = WidgetTree->ConstructWidget<UVerticalBox>();
	HighlightFrame->SetContent(HighlightColumn);
	UTextBlock* HighlightTitle = MakeText(18, Warning);
	HighlightTitle->SetText(LOCTEXT("HighlightTitle", "MVP HIGHLIGHT"));
	HighlightColumn->AddChildToVerticalBox(HighlightTitle);
	HighlightNameText = MakeText(30, Text);
	HighlightColumn->AddChildToVerticalBox(HighlightNameText)->SetPadding(FMargin(0.f, 2.f, 0.f, 0.f));
	HighlightRoundText = MakeText(15, DimText);
	HighlightColumn->AddChildToVerticalBox(HighlightRoundText);
	HighlightKillText = MakeText(36, Warning);
	HighlightColumn->AddChildToVerticalBox(HighlightKillText)->SetPadding(FMargin(0.f, 10.f, 0.f, 0.f));
	HighlightPanel->SetVisibility(ESlateVisibility::Collapsed);
}

void UWDMvpCardWidget::NativeDestruct()
{
	SetStage(nullptr);
	SetMvp(nullptr);
	Super::NativeDestruct();
}

void UWDMvpCardWidget::OnGameStateChanged(AWDGameState* OldGameState, AWDGameState* NewGameState)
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

void UWDMvpCardWidget::HandlePhaseChanged(AWDGameState* ChangedGameState)
{
	Refresh();
}

void UWDMvpCardWidget::HandleMvpShown()
{
	Refresh();
}

void UWDMvpCardWidget::HandleMvpInfoChanged(AWDPlayerState* ChangedPlayer)
{
	Refresh();
}

void UWDMvpCardWidget::HandleHighlightChanged()
{
	AWDHighlightReplay* Replay = BoundStage.IsValid() ? BoundStage->GetHighlightReplay() : nullptr;
	if (BoundReplay.Get() != Replay)
	{
		if (AWDHighlightReplay* Old = BoundReplay.Get())
		{
			Old->OnSubjectKill.RemoveAll(this);
		}
		BoundReplay = Replay;
		if (Replay)
		{
			Replay->OnSubjectKill.AddUObject(this, &ThisClass::HandleHighlightKill);
		}
	}
	if (Replay)
	{
		const FWDHighlightClip& Clip = Replay->GetClip();
		SetTextIfChanged(HighlightNameText, FText::AsCultureInvariant(Clip.Player ? Clip.Player->GetPlayerName() : FString()));
		SetTextIfChanged(HighlightRoundText, FText::Format(LOCTEXT("HighlightRound", "ROUND {0}"), FText::AsNumber(Clip.Round)));
		SetVisible(HighlightKillText, false);
	}
	Refresh();
}

void UWDMvpCardWidget::HandleHighlightKill(int32 Kills, bool bHeadshot)
{
	FText Label;
	switch (Kills)
	{
	case 1: Label = bHeadshot ? LOCTEXT("HighlightHeadshot", "HEADSHOT") : LOCTEXT("HighlightKill", "ELIMINATION"); break;
	case 2: Label = LOCTEXT("HighlightDoubleKill", "DOUBLE KILL"); break;
	case 3: Label = LOCTEXT("HighlightTripleKill", "TRIPLE KILL"); break;
	case 4: Label = LOCTEXT("HighlightQuadraKill", "QUADRA KILL"); break;
	default: Label = FText::Format(LOCTEXT("HighlightManyKills", "{0} KILLS"), FText::AsNumber(Kills)); break;
	}
	SetTextIfChanged(HighlightKillText, Label);
	SetVisible(HighlightKillText, true);
}

void UWDMvpCardWidget::SetStage(AWDMenuStage* Stage)
{
	if (BoundStage.Get() == Stage)
	{
		return;
	}
	if (AWDMenuStage* Old = BoundStage.Get())
	{
		Old->OnMvpShown.RemoveAll(this);
		Old->OnHighlightChanged.RemoveAll(this);
	}
	if (AWDHighlightReplay* OldReplay = BoundReplay.Get())
	{
		OldReplay->OnSubjectKill.RemoveAll(this);
	}
	BoundReplay.Reset();
	BoundStage = Stage;
	if (Stage)
	{
		Stage->OnMvpShown.AddUObject(this, &ThisClass::HandleMvpShown);
		Stage->OnHighlightChanged.AddUObject(this, &ThisClass::HandleHighlightChanged);
	}
}

void UWDMvpCardWidget::SetMvp(AWDPlayerState* Mvp)
{
	if (BoundMvp.Get() == Mvp)
	{
		return;
	}
	if (AWDPlayerState* Old = BoundMvp.Get())
	{
		Old->OnInfoChanged.RemoveAll(this);
	}
	BoundMvp = Mvp;
	// 마지막 라운드 통계가 매치 종료보다 늦게 복제될 수 있다
	if (Mvp)
	{
		Mvp->OnInfoChanged.AddUObject(this, &ThisClass::HandleMvpInfoChanged);
	}
}

void UWDMvpCardWidget::AddStatLine(const FText& Label, const FText& Value)
{
	UHorizontalBox* Line = WidgetTree->ConstructWidget<UHorizontalBox>();
	StatsBox->AddChildToVerticalBox(Line)->SetPadding(FMargin(0.f, 3.f));
	UTextBlock* LabelBlock = MakeText(16, WDUIStyle::DimText);
	LabelBlock->SetText(Label);
	if (UHorizontalBoxSlot* LabelSlot = Line->AddChildToHorizontalBox(LabelBlock))
	{
		LabelSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		LabelSlot->SetVerticalAlignment(VAlign_Center);
	}
	UTextBlock* ValueBlock = MakeText(20, WDUIStyle::Text);
	ValueBlock->SetText(Value);
	Line->AddChildToHorizontalBox(ValueBlock)->SetVerticalAlignment(VAlign_Center);
}

void UWDMvpCardWidget::Refresh()
{
	const AWDGameState* WDGameState = GetWDGameState();
	const bool bMatchOver = WDGameState && WDGameState->GetMatchState() == MatchState::WaitingPostMatch;
	AWDMenuStage* Stage = bMatchOver ? AWDMenuStage::FindStage(GetWorld(), EWDMenuStageLineup::Victory) : nullptr;
	SetStage(Stage);
	AWDPlayerState* Mvp = Stage && Stage->IsMvpShown() ? WDGameState->GetMatchMvp(GetLocalTeam()) : nullptr;
	SetMvp(Mvp);
	const bool bHighlight = Stage && Stage->GetHighlightReplay();
	SetVisible(HighlightPanel, bHighlight);
	SetVisible(CardPanel, Mvp != nullptr && !bHighlight);
	if (!Mvp)
	{
		return;
	}

	SetTextIfChanged(NameText, FText::AsCultureInvariant(Mvp->GetPlayerName()));
	const UWDAgentDefinition* Agent = Mvp->GetAgent();
	if (AgentText)
	{
		AgentText->SetText(Agent ? FText::Format(LOCTEXT("MvpAgent", "{0} · {1}"), Agent->DisplayName, UWDAgentDefinition::GetRoleName(Agent->Role)) : FText::GetEmpty());
		AgentText->SetColorAndOpacity(FSlateColor(Agent ? UWDAgentDefinition::GetRoleColor(Agent->Role) : WDUIStyle::DimText));
	}
	if (PortraitImage)
	{
		UTexture2D* Portrait = Agent ? Agent->Portrait.LoadSynchronous() : nullptr;
		PortraitImage->SetBrushFromTexture(Portrait);
		PortraitImage->SetVisibility(Portrait ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Hidden);
	}
	SetTextIfChanged(ScoreText, FText::AsNumber(Mvp->GetCombatScore()));

	if (StatsBox)
	{
		const FWDMatchStats& Stats = Mvp->GetMatchStats();
		StatsBox->ClearChildren();
		AddStatLine(LOCTEXT("MvpKDA", "K / D / A"), FText::Format(LOCTEXT("MvpKDAValue", "{0} / {1} / {2}"),
			FText::AsNumber(Mvp->GetKills()), FText::AsNumber(Mvp->GetDeaths()), FText::AsNumber(Mvp->GetAssists())));
		AddStatLine(LOCTEXT("MvpDamage", "DAMAGE"), FText::AsNumber(Stats.Damage));
		AddStatLine(LOCTEXT("MvpHeadshots", "HEADSHOT KILLS"), FText::AsNumber(Mvp->GetHeadshotKills()));
		AddStatLine(LOCTEXT("MvpFirstKills", "FIRST KILLS"), FText::AsNumber(Stats.FirstKills));
		AddStatLine(LOCTEXT("MvpObjectives", "PLANTS / DEFUSES"), FText::Format(LOCTEXT("MvpObjectivesValue", "{0} / {1}"),
			FText::AsNumber(Stats.Plants), FText::AsNumber(Stats.Defuses)));
		AddStatLine(LOCTEXT("MvpClutches", "CLUTCHES"), FText::AsNumber(Stats.Clutches));
	}
}

#undef LOCTEXT_NAMESPACE
