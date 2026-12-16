// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/WDHUDFeedElements.h"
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

// ---- 킬피드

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
	// 로컬 플레이어가 관련된 행은 강조한다
	const bool bInvolvesLocal = !LocalName.IsEmpty()
		&& (Entry.KillerName == LocalName || Entry.VictimName == LocalName || Entry.AssistNames.Contains(LocalName));

	UBorder* Frame = WDUIStyle::MakePanel(*WidgetTree, FLinearColor(0.f, 0.f, 0.f, bInvolvesLocal ? 0.7f : 0.4f), 0.f);
	Frame->SetPadding(FMargin(8.f, 6.f));
	UHorizontalBox* Line = WidgetTree->ConstructWidget<UHorizontalBox>();
	Frame->SetContent(Line);

	const auto AddPart = [this, Line](const FText& PartText, const FLinearColor& Color, int32 Size = 16, float Gap = 10.f)
	{
		UTextBlock* Part = MakeText(Size, Color);
		Part->SetText(PartText);
		if (UHorizontalBoxSlot* PartSlot = Line->AddChildToHorizontalBox(Part))
		{
			PartSlot->SetPadding(FMargin(Line->GetChildrenCount() > 1 ? Gap : 0.f, 0.f, 0.f, 0.f));
			PartSlot->SetVerticalAlignment(VAlign_Center);
		}
	};
	if (!Entry.KillerName.IsEmpty())
	{
		AddPart(FText::FromString(Entry.KillerName), WDUIStyle::GetTeamColor(Entry.KillerTeam, LocalTeam));
		// 어시스트는 죽인 사람 뒤에 작게. 폭탄 · 자살처럼 죽인 사람이 없으면 원인만 보인다
		const FLinearColor AssistColor = WDUIStyle::GetTeamColor(Entry.AssistTeam, LocalTeam) * FLinearColor(1.f, 1.f, 1.f, 0.8f);
		for (const FString& AssistName : Entry.AssistNames)
		{
			AddPart(FText::Format(LOCTEXT("KillAssist", "+ {0}"), FText::FromString(AssistName)), AssistColor, 13, 6.f);
		}
	}
	AddPart(FText::Format(LOCTEXT("KillCause", "[{0}]"), Entry.GetCauseText()), WDUIStyle::DimText);
	if (Entry.bHeadshot)
	{
		AddPart(LOCTEXT("KillHeadshot", "HEADSHOT"), WDUIStyle::Warning);
	}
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
		// 마지막 1초 동안 페이드한다
		Row->SetRenderOpacity(FMath::Clamp(Remaining, 0.f, 1.f));
	}

	if (Entries.IsEmpty())
	{
		StopTimer(FadeTimer);
	}
}

// ---- 채팅 기록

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
		// 마지막 1초 동안 페이드한다
		Row->SetRenderOpacity(FMath::Clamp(Remaining, 0.f, 1.f));
	}

	if (Lines.IsEmpty())
	{
		StopTimer(FadeTimer);
	}
}

// ---- 디버그 통계

void UWDDebugStatsWidget::BuildDefaultLayout(UCanvasPanel& Root)
{
	using namespace WDUIStyle;

	UBorder* Backing = MakePanel(*WidgetTree, HUDPanel, 8.f);
	StatsPanel = Backing;
	// 미니맵 오른쪽, 가운데 매치 상태를 가리지 않게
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
		// 첫 측정이 평균의 시작이 된다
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
	// 마지막 측정 이후 실제 경과 시간으로 프레임을 센다. 짧은 끊김도 드러난다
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

// ---- 알림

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
	// 새 메시지는 시간을 다시 시작한다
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
