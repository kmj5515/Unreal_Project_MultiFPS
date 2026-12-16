// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/WDHUDAgentElements.h"
#include "Blueprint/WidgetTree.h"
#include "Brushes/SlateColorBrush.h"
#include "Character/WDAgentDefinition.h"
#include "Components/Border.h"
#include "Components/CanvasPanel.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Image.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Player/WDPlayerController.h"
#include "Player/WDPlayerState.h"
#include "UI/WDHUDCommon.h"
#include "UI/WDUIStyle.h"
#include "Weapon/WDWeapon.h"

#define LOCTEXT_NAMESPACE "WDHUD"

namespace WDAgentHUD
{
	/** 자막이 마지막에 사라지는 시간. */
	constexpr float SubtitleFadeTime = 0.5f;
	/** 화면 바닥에서 자막 맨 아래까지. 능력 바와 그 위 시전 막대(150)를 피한다. */
	constexpr float SubtitleBottomOffset = 210.f;
	/** 말이 이 폭을 넘으면 줄을 바꾼다. */
	constexpr float SubtitleWrapWidth = 560.f;
	constexpr float KeyColumnWidth = 44.f;
}

// ---- 대사 자막

void UWDVoiceSubtitleWidget::BuildDefaultLayout(UCanvasPanel& Root)
{
	LineBox = WidgetTree->ConstructWidget<UVerticalBox>();
	AddToCanvas(Root, LineBox, FVector2D(0.5f, 1.f), FVector2D(0.5f, 1.f), FVector2D(0.f, -WDUIStyle::HUDBottomMargin - WDAgentHUD::SubtitleBottomOffset));
}

void UWDVoiceSubtitleWidget::BindController(AWDPlayerController& Controller)
{
	Controller.OnVoiceSubtitle.AddUObject(this, &ThisClass::HandleSubtitle);
}

void UWDVoiceSubtitleWidget::UnbindController(AWDPlayerController& Controller)
{
	Controller.OnVoiceSubtitle.RemoveAll(this);
}

void UWDVoiceSubtitleWidget::NativeDestruct()
{
	StopTimer(FadeTimer);
	Super::NativeDestruct();
}

void UWDVoiceSubtitleWidget::HandleSubtitle(const FWDVoiceSubtitle& Subtitle)
{
	if (!LineBox)
	{
		return;
	}

	UBorder* Frame = WDUIStyle::MakePanel(*WidgetTree, FLinearColor(0.f, 0.f, 0.f, 0.55f), 0.f);
	Frame->SetPadding(FMargin(10.f, 5.f));
	UHorizontalBox* LineRow = WidgetTree->ConstructWidget<UHorizontalBox>();
	Frame->SetContent(LineRow);

	UTextBlock* Speaker = MakeText(16, WDUIStyle::GetTeamColor(Subtitle.SpeakerTeam, GetLocalTeam()));
	Speaker->SetText(FText::Format(LOCTEXT("VoiceSpeaker", "{0} ({1}):"), FText::FromString(Subtitle.SpeakerName), Subtitle.AgentName));
	if (UHorizontalBoxSlot* SpeakerSlot = LineRow->AddChildToHorizontalBox(Speaker))
	{
		SpeakerSlot->SetVerticalAlignment(VAlign_Top);
	}
	UTextBlock* Said = MakeText(16, WDUIStyle::Text);
	Said->SetText(Subtitle.Text);
	// 자동 줄바꿈은 크기가 내용을 따라가는 캔버스 안에서 폭이 0으로 잡혀 글자마다 꺾이므로 고정 폭에서 바꾼다
	Said->SetWrapTextAt(WDAgentHUD::SubtitleWrapWidth);
	if (UHorizontalBoxSlot* SaidSlot = LineRow->AddChildToHorizontalBox(Said))
	{
		SaidSlot->SetPadding(FMargin(8.f, 0.f, 0.f, 0.f));
	}
	UWidget* Row = Frame;
	if (UVerticalBoxSlot* RowSlot = LineBox->AddChildToVerticalBox(Row))
	{
		RowSlot->SetHorizontalAlignment(HAlign_Center);
		RowSlot->SetPadding(FMargin(0.f, 3.f, 0.f, 0.f));
	}
	Lines.Add({ Row, GetWorldTime() + Subtitle.Duration + LingerTime });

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

void UWDVoiceSubtitleWidget::UpdateLines()
{
	const double Now = GetWorldTime();
	for (int32 Index = Lines.Num() - 1; Index >= 0; --Index)
	{
		const float Remaining = static_cast<float>(Lines[Index].EndTime - Now);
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
		Row->SetRenderOpacity(FMath::Clamp(Remaining / WDAgentHUD::SubtitleFadeTime, 0.f, 1.f));
	}
	if (Lines.IsEmpty())
	{
		StopTimer(FadeTimer);
	}
}

// ---- 능력 도움말

void UWDAbilityHelpWidget::BuildDefaultLayout(UCanvasPanel& Root)
{
	UBorder* Frame = WDUIStyle::MakePanel(*WidgetTree, WDUIStyle::Panel, 20.f);
	HelpBox = WidgetTree->ConstructWidget<UVerticalBox>();
	Frame->SetContent(HelpBox);
	HelpPanel = WDHUD::MakeSizeBox(*WidgetTree, Frame, PanelWidth, 0.f);
	AddToCanvas(Root, HelpPanel, FVector2D(0.5f, 0.45f), FVector2D(0.5f, 0.5f), FVector2D::ZeroVector);
	SetVisible(HelpPanel, false);
}

void UWDAbilityHelpWidget::BindController(AWDPlayerController& Controller)
{
	Controller.OnAbilityHelpRequested.AddUObject(this, &ThisClass::HandleHelpRequested);
}

void UWDAbilityHelpWidget::UnbindController(AWDPlayerController& Controller)
{
	Controller.OnAbilityHelpRequested.RemoveAll(this);
}

void UWDAbilityHelpWidget::OnPlayerStateChanged(AWDPlayerState* OldPlayerState, AWDPlayerState* NewPlayerState)
{
	if (bRequested)
	{
		Rebuild();
	}
}

void UWDAbilityHelpWidget::HandleHelpRequested(bool bVisible)
{
	bRequested = bVisible;
	if (bVisible)
	{
		Rebuild();
	}
	SetVisible(HelpPanel, bVisible && HelpBox && HelpBox->GetChildrenCount() > 0);
}

void UWDAbilityHelpWidget::Rebuild()
{
	if (!HelpBox)
	{
		return;
	}
	HelpBox->ClearChildren();
	const AWDPlayerState* WDPlayerState = GetWDPlayerState();
	const UWDAgentDefinition* Agent = WDPlayerState ? WDPlayerState->GetAgent() : nullptr;
	if (!Agent)
	{
		return;
	}

	const auto AddRow = [this](UWidget* Content, float TopGap)
	{
		if (UVerticalBoxSlot* RowSlot = HelpBox->AddChildToVerticalBox(Content))
		{
			RowSlot->SetPadding(FMargin(0.f, TopGap, 0.f, 0.f));
			RowSlot->SetHorizontalAlignment(HAlign_Fill);
		}
	};
	const auto MakeWrapped = [this](const FText& Content, int32 Size, const FLinearColor& Color)
	{
		UTextBlock* Block = MakeText(Size, Color);
		Block->SetText(Content);
		Block->SetAutoWrapText(true);
		return Block;
	};

	// 위: 초상화 | 이름 · 역할 · 요원 설명
	UHorizontalBox* Header = WidgetTree->ConstructWidget<UHorizontalBox>();
	if (PortraitSize > 0.f)
	{
		UImage* Portrait = WidgetTree->ConstructWidget<UImage>();
		const FLinearColor RoleColor = UWDAgentDefinition::GetRoleColor(Agent->Role);
		if (Agent->Portrait.IsNull())
		{
			Portrait->SetBrush(FSlateColorBrush(FLinearColor::White));
			Portrait->SetColorAndOpacity(RoleColor * 0.45f);
		}
		else
		{
			Portrait->SetBrushFromSoftTexture(Agent->Portrait);
		}
		// 역할 색 테두리로 초상화를 감싼다
		UBorder* PortraitFrame = WDUIStyle::MakePanel(*WidgetTree, RoleColor, 0.f);
		PortraitFrame->SetPadding(FMargin(2.f));
		PortraitFrame->SetContent(WDHUD::MakeSizeBox(*WidgetTree, Portrait, PortraitSize, PortraitSize));
		if (UHorizontalBoxSlot* PortraitSlot = Header->AddChildToHorizontalBox(PortraitFrame))
		{
			PortraitSlot->SetVerticalAlignment(VAlign_Top);
		}
	}
	UVerticalBox* Intro = WidgetTree->ConstructWidget<UVerticalBox>();
	UTextBlock* Title = MakeText(28, WDUIStyle::Text);
	Title->SetText(FText::Format(LOCTEXT("AbilityHelpTitle", "{0}  ·  {1}"), Agent->DisplayName, UWDAgentDefinition::GetRoleName(Agent->Role)));
	Intro->AddChildToVerticalBox(Title);
	if (!Agent->Description.IsEmpty())
	{
		if (UVerticalBoxSlot* DescSlot = Intro->AddChildToVerticalBox(MakeWrapped(Agent->Description, 15, WDUIStyle::DimText)))
		{
			DescSlot->SetPadding(FMargin(0.f, 8.f, 0.f, 0.f));
		}
	}
	if (UHorizontalBoxSlot* IntroSlot = Header->AddChildToHorizontalBox(Intro))
	{
		IntroSlot->SetPadding(FMargin(PortraitSize > 0.f ? 20.f : 0.f, 0.f, 0.f, 0.f));
		IntroSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	}
	AddRow(Header, 0.f);

	// 키 순서(C · Q · E · X)대로
	TArray<const FWDAgentAbility*> Ordered;
	for (const FWDAgentAbility& Ability : Agent->Abilities)
	{
		if (Ability.WeaponClass)
		{
			Ordered.Add(&Ability);
		}
	}
	Ordered.Sort([](const FWDAgentAbility& A, const FWDAgentAbility& B)
	{
		return GetDefault<AWDWeapon>(A.WeaponClass)->Slot < GetDefault<AWDWeapon>(B.WeaponClass)->Slot;
	});

	// 아래: 능력을 두 칸씩 나란히(가로로 넓게 써서 패널 높이를 줄인다)
	const AWDPlayerController* Controller = GetWDController();
	UHorizontalBox* Pair = nullptr;
	for (int32 Index = 0; Index < Ordered.Num(); ++Index)
	{
		const FWDAgentAbility* Ability = Ordered[Index];
		const AWDWeapon* AbilityWeapon = GetDefault<AWDWeapon>(Ability->WeaponClass);
		UHorizontalBox* Line = WidgetTree->ConstructWidget<UHorizontalBox>();

		UTextBlock* Key = MakeText(22, WDUIStyle::Warning);
		Key->SetText(WDHUD::GetSlotKeyName(Controller, AbilityWeapon->Slot));
		if (UHorizontalBoxSlot* KeySlot = Line->AddChildToHorizontalBox(WDHUD::MakeSizeBox(*WidgetTree, Key, WDAgentHUD::KeyColumnWidth, 0.f)))
		{
			KeySlot->SetVerticalAlignment(VAlign_Top);
		}

		UVerticalBox* Body = WidgetTree->ConstructWidget<UVerticalBox>();
		const FText Name = Ability->UltimateCost > 0
			? FText::Format(LOCTEXT("AbilityHelpUltimate", "{0}  (ultimate · {1} points)"), AbilityWeapon->DisplayName, FText::AsNumber(Ability->UltimateCost))
			: AbilityWeapon->DisplayName;
		UTextBlock* NameText = MakeText(18, WDUIStyle::Text);
		NameText->SetText(Name);
		Body->AddChildToVerticalBox(NameText);
		if (!AbilityWeapon->Description.IsEmpty())
		{
			if (UVerticalBoxSlot* DescSlot = Body->AddChildToVerticalBox(MakeWrapped(AbilityWeapon->Description, 14, WDUIStyle::DimText)))
			{
				DescSlot->SetPadding(FMargin(0.f, 3.f, 0.f, 0.f));
			}
		}
		if (UHorizontalBoxSlot* BodySlot = Line->AddChildToHorizontalBox(Body))
		{
			BodySlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		}

		const bool bLeft = Index % 2 == 0;
		if (bLeft)
		{
			Pair = WidgetTree->ConstructWidget<UHorizontalBox>();
			AddRow(Pair, 18.f);
		}
		if (UHorizontalBoxSlot* CellSlot = Pair->AddChildToHorizontalBox(Line))
		{
			CellSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
			CellSlot->SetVerticalAlignment(VAlign_Top);
			CellSlot->SetPadding(FMargin(bLeft ? 0.f : 14.f, 0.f, bLeft ? 14.f : 0.f, 0.f));
		}
	}
	// 홀수 개면 오른쪽 칸을 비워 왼쪽 칸 폭을 맞춘다
	if (Ordered.Num() % 2 == 1 && Pair)
	{
		if (UHorizontalBoxSlot* SpacerSlot = Pair->AddChildToHorizontalBox(WidgetTree->ConstructWidget<USizeBox>()))
		{
			SpacerSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		}
	}
}

#undef LOCTEXT_NAMESPACE
