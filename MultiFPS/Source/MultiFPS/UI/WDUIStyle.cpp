// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/WDUIStyle.h"
#include "Audio/WDAudioSettings.h"
#include "Blueprint/WidgetTree.h"
#include "Brushes/SlateColorBrush.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/EditableTextBox.h"
#include "Settings/WDGameUserSettings.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/ProgressBar.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "Game/WDGameState.h"
#include "Player/WDPlayerState.h"
#include "Rendering/DrawElements.h"
#include "Sound/SoundBase.h"
#include "Styling/CoreStyle.h"

namespace WDUIStyle
{
	static UButton* MakeColoredButton(UWidgetTree& Tree, const FText& Label, int32 FontSize, const FLinearColor& Normal, const FLinearColor& Hovered, const FLinearColor& Pressed);

	UTextBlock* MakeText(UWidgetTree& Tree, int32 FontSize, const FLinearColor& Color)
	{
		UTextBlock* TextBlock = Tree.ConstructWidget<UTextBlock>();
		FSlateFontInfo Font = TextBlock->GetFont();
		Font.Size = FontSize;
		TextBlock->SetFont(Font);
		TextBlock->SetColorAndOpacity(FSlateColor(Color));
		return TextBlock;
	}

	void ClipWithEllipsis(UTextBlock& TextBlock, bool bMultiline)
	{
		TextBlock.SetClipping(EWidgetClipping::ClipToBounds);
		TextBlock.SetTextOverflowPolicy(bMultiline ? ETextOverflowPolicy::MultilineEllipsis : ETextOverflowPolicy::Ellipsis);
	}

	UButton* MakeButton(UWidgetTree& Tree, const FText& Label, int32 FontSize)
	{
		return MakeColoredButton(Tree, Label, FontSize, Button, ButtonHovered, ButtonPressed);
	}

	void ApplyButtonSounds(FButtonStyle& Style, bool bConfirm)
	{
		const UWDAudioSettings* Settings = GetDefault<UWDAudioSettings>();
		// 버튼을 만들 때 한 번 읽는다(짧은 소리라 동기 로드가 가볍다). 비어 있으면 소리 없음
		auto ToSlateSound = [](const TSoftObjectPtr<USoundBase>& Sound)
		{
			FSlateSound SlateSound;
			if (USoundBase* Loaded = Sound.LoadSynchronous())
			{
				SlateSound.SetResourceObject(Loaded);
			}
			return SlateSound;
		};
		Style.SetPressedSound(ToSlateSound(bConfirm && !Settings->ConfirmSound.IsNull() ? Settings->ConfirmSound : Settings->ButtonPressSound));
		Style.SetHoveredSound(ToSlateSound(Settings->ButtonHoverSound));
	}

	UButton* MakeQuietButton(UWidgetTree& Tree, const FText& Label, int32 FontSize)
	{
		return MakeColoredButton(Tree, Label, FontSize, QuietButton, QuietButtonHovered, QuietButtonPressed);
	}

	static UButton* MakeColoredButton(UWidgetTree& Tree, const FText& Label, int32 FontSize, const FLinearColor& Normal, const FLinearColor& Hovered, const FLinearColor& Pressed)
	{
		UButton* NewButton = Tree.ConstructWidget<UButton>();
		FButtonStyle Style = NewButton->GetStyle();
		Style.SetNormal(FSlateColorBrush(Normal));
		Style.SetHovered(FSlateColorBrush(Hovered));
		Style.SetPressed(FSlateColorBrush(Pressed));
		Style.SetDisabled(FSlateColorBrush(ButtonDisabled));
		ApplyButtonSounds(Style);
		NewButton->SetStyle(Style);

		UTextBlock* LabelText = MakeText(Tree, FontSize, Text);
		LabelText->SetText(Label);
		LabelText->SetJustification(ETextJustify::Center);
		NewButton->SetContent(LabelText);
		return NewButton;
	}

	UEditableTextBox* MakeTextBox(UWidgetTree& Tree, int32 FontSize)
	{
		UEditableTextBox* Box = Tree.ConstructWidget<UEditableTextBox>();
		FEditableTextBoxStyle Style = Box->GetWidgetStyle();
		Style.SetBackgroundImageNormal(FSlateColorBrush(InputField));
		Style.SetBackgroundImageHovered(FSlateColorBrush(InputFieldFocused));
		Style.SetBackgroundImageFocused(FSlateColorBrush(InputFieldFocused));
		Style.SetBackgroundImageReadOnly(FSlateColorBrush(Row));
		Style.SetBackgroundColor(FSlateColor(FLinearColor::White));
		Style.SetForegroundColor(FSlateColor(Text));
		Style.SetFocusedForegroundColor(FSlateColor(Text));
		Style.SetReadOnlyForegroundColor(FSlateColor(DimText));
		Style.TextStyle.Font.Size = FontSize;
		Style.TextStyle.SetColorAndOpacity(FSlateColor(Text));
		Box->SetWidgetStyle(Style);
		return Box;
	}

	UProgressBar* MakeBar(UWidgetTree& Tree, const FLinearColor& Color)
	{
		UProgressBar* Bar = Tree.ConstructWidget<UProgressBar>();
		FProgressBarStyle Style = Bar->GetWidgetStyle();
		Style.BackgroundImage = FSlateColorBrush(BarBackground);
		Style.FillImage = FSlateColorBrush(FLinearColor::White);
		Bar->SetWidgetStyle(Style);
		Bar->SetFillColorAndOpacity(Color);
		Bar->SetPercent(0.f);
		return Bar;
	}

	UBorder* MakePanel(UWidgetTree& Tree, const FLinearColor& Color, float Padding)
	{
		UBorder* NewPanel = Tree.ConstructWidget<UBorder>();
		NewPanel->SetBrushColor(Color);
		NewPanel->SetPadding(FMargin(Padding));
		return NewPanel;
	}

	UVerticalBox* MakeMenuPanel(UWidgetTree& Tree, float Width, const TOptional<FLinearColor>& BackdropColor)
	{
		UBorder* Background = MakePanel(Tree, Panel, PanelPadding);
		if (BackdropColor.IsSet())
		{
			UBorder* Root = Tree.ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("Root"));
			Root->SetBrushColor(BackdropColor.GetValue());
			Root->SetHorizontalAlignment(HAlign_Center);
			Root->SetVerticalAlignment(VAlign_Center);
			Root->SetContent(Background);
			Tree.RootWidget = Root;
		}
		else
		{
			Background->Rename(TEXT("Root"));
			Tree.RootWidget = Background;
		}

		USizeBox* WidthBox = Tree.ConstructWidget<USizeBox>();
		WidthBox->SetWidthOverride(Width);
		Background->SetContent(WidthBox);

		UVerticalBox* Rows = Tree.ConstructWidget<UVerticalBox>();
		WidthBox->SetContent(Rows);
		return Rows;
	}

	void AddButtonRow(UWidgetTree& Tree, UVerticalBox& Rows, UWidget* Content, float Height)
	{
		USizeBox* HeightBox = Tree.ConstructWidget<USizeBox>();
		HeightBox->SetHeightOverride(Height);
		HeightBox->SetContent(Content);
		if (UVerticalBoxSlot* RowSlot = Rows.AddChildToVerticalBox(HeightBox))
		{
			RowSlot->SetPadding(FMargin(0.f, RowSpacing * 0.5f));
		}
	}

	FLinearColor GetEnemyColor()
	{
		const UWDGameUserSettings* Settings = UWDGameUserSettings::Get();
		return Settings ? Settings->GetEnemyColor() : FLinearColor(1.f, 0.4f, 0.3f);
	}

	FLinearColor GetTeamColor(int32 Team, int32 LocalTeam)
	{
		return Team != INDEX_NONE && Team == LocalTeam ? Friendly : GetEnemyColor();
	}

	FLinearColor GetPingColor(const FWDPing& Ping, const AWDPlayerState* LocalPlayer)
	{
		if (Ping.Kind == EWDPingKind::Enemy)
		{
			return GetEnemyColor();
		}
		if (Ping.Kind == EWDPingKind::Objective)
		{
			return BombMark;
		}
		const APlayerState* Pinger = Ping.Pinger.Get();
		return Pinger && Pinger == LocalPlayer ? OwnMark : Friendly;
	}

	FText DescribePing(EWDPingKind Kind)
	{
		switch (Kind)
		{
		case EWDPingKind::Enemy:
			return NSLOCTEXT("WDPing", "Enemy", "ENEMY");
		case EWDPingKind::Objective:
			return NSLOCTEXT("WDPing", "Bomb", "BOMB");
		default:
			return FText::GetEmpty();
		}
	}

	UWidget* MakeChatLine(UWidgetTree& Tree, const FWDChatMessage& Message, int32 LocalTeam)
	{
		FLinearColor Color = Text;
		const FText Described = DescribeChatMessage(Message, LocalTeam, Color);
		UTextBlock* Line = MakeText(Tree, 13, Color);
		Line->SetText(Described);
		Line->SetAutoWrapText(true);
		UBorder* Backing = MakePanel(Tree, FLinearColor(0.f, 0.f, 0.f, 0.4f), 0.f);
		Backing->SetPadding(FMargin(6.f, 3.f));
		Backing->SetContent(Line);
		USizeBox* Width = Tree.ConstructWidget<USizeBox>();
		Width->SetMaxDesiredWidth(ChatWidth);
		Width->SetContent(Backing);
		return Width;
	}

	FText GetChatChannelName(EWDChatChannel Channel)
	{
		switch (Channel)
		{
		case EWDChatChannel::Team:
			return NSLOCTEXT("WDChat", "ChannelTeam", "TEAM");
		default:
			return NSLOCTEXT("WDChat", "ChannelAll", "ALL");
		}
	}

	FText DescribeChatMessage(const FWDChatMessage& Message, int32 LocalTeam, FLinearColor& OutColor)
	{
		switch (Message.Channel)
		{
		case EWDChatChannel::Team:
			OutColor = Friendly;
			break;
		default:
			OutColor = Message.SenderTeam == LocalTeam ? Text : GetEnemyColor();
			break;
		}
		return FText::Format(NSLOCTEXT("WDChat", "Line", "[{0}] {1}: {2}"), GetChatChannelName(Message.Channel),
			FText::AsCultureInvariant(Message.SenderName), FText::AsCultureInvariant(Message.Text));
	}

	void DrawLine(FSlateWindowElementList& Out, int32 Layer, const FGeometry& Geometry, const FVector2f& From, const FVector2f& To, const FLinearColor& Color, float Thickness)
	{
		FSlateDrawElement::MakeLines(Out, Layer, Geometry.ToPaintGeometry(), TArray<FVector2f>{ From, To }, ESlateDrawEffect::None, Color, true, Thickness);
	}

	void DrawBox(FSlateWindowElementList& Out, int32 Layer, const FGeometry& Geometry, const FVector2f& TopLeft, const FVector2f& Size, const FLinearColor& Color)
	{
		FSlateDrawElement::MakeBox(Out, Layer, Geometry.ToPaintGeometry(Size, FSlateLayoutTransform(TopLeft)),
			FCoreStyle::Get().GetBrush(TEXT("WhiteBrush")), ESlateDrawEffect::None, Color);
	}

	void DrawCircle(FSlateWindowElementList& Out, int32 Layer, const FGeometry& Geometry, const FVector2f& Center, float Radius, const FLinearColor& Color, float Thickness, int32 Segments)
	{
		TArray<FVector2f> Points;
		Points.Reserve(Segments + 1);
		for (int32 Segment = 0; Segment <= Segments; ++Segment)
		{
			const float Angle = 2.f * UE_PI * Segment / Segments;
			Points.Add(Center + FVector2f(FMath::Cos(Angle), FMath::Sin(Angle)) * Radius);
		}
		FSlateDrawElement::MakeLines(Out, Layer, Geometry.ToPaintGeometry(), MoveTemp(Points), ESlateDrawEffect::None, Color, true, Thickness);
	}

	void DrawDiamond(FSlateWindowElementList& Out, int32 Layer, const FGeometry& Geometry, const FVector2f& Center, float Radius, const FLinearColor& Color)
	{
		const FVector2f Top = Center - FVector2f(0.f, Radius);
		const FVector2f Right = Center + FVector2f(Radius, 0.f);
		const FVector2f Bottom = Center + FVector2f(0.f, Radius);
		const FVector2f Left = Center - FVector2f(Radius, 0.f);
		// 채움은 중심을 기준으로 직각의 4분의 1(45도) 돌린 정사각형
		const float Side = Radius * UE_SQRT_2;
		FSlateDrawElement::MakeBox(Out, Layer, Geometry.ToPaintGeometry(FVector2f(Side), FSlateLayoutTransform(Center - FVector2f(Side * 0.5f)),
			FSlateRenderTransform(FQuat2f(UE_PI * 0.25f)), FVector2f(0.5f)), FCoreStyle::Get().GetBrush(TEXT("WhiteBrush")), ESlateDrawEffect::None,
			FLinearColor(0.f, 0.f, 0.f, 0.45f * Color.A));
		FSlateDrawElement::MakeLines(Out, Layer + 1, Geometry.ToPaintGeometry(), TArray<FVector2f>{ Top, Right, Bottom, Left, Top },
			ESlateDrawEffect::None, Color, true, 2.f);
	}

	FVector2f DrawCenteredText(FSlateWindowElementList& Out, int32 Layer, const FGeometry& Geometry, const FText& InText, int32 FontSize, const FVector2f& TopCenter, const FLinearColor& Color)
	{
		const FSlateFontInfo Font = FCoreStyle::GetDefaultFontStyle(TEXT("Regular"), FontSize);
		const FVector2f Size(FSlateApplication::Get().GetRenderer()->GetFontMeasureService()->Measure(InText, Font));
		FSlateDrawElement::MakeText(Out, Layer, Geometry.ToPaintGeometry(Size, FSlateLayoutTransform(TopCenter - FVector2f(Size.X * 0.5f, 0.f))),
			InText, Font, ESlateDrawEffect::None, Color);
		return Size;
	}

	FText FormatDistance(int32 Meters)
	{
		return FText::Format(NSLOCTEXT("WDUnits", "Distance", "{0}m"), FText::AsNumber(Meters));
	}

	FText FormatPercent(int32 Percent)
	{
		return FText::Format(NSLOCTEXT("WDUnits", "Percent", "{0}%"), FText::AsNumber(Percent));
	}

	FText GetCompassDirection(int32 Octant)
	{
		// 모든 언어에 지도 문자를 쓴다. 군사 지도처럼
		static const FText Directions[] =
		{
			FText::AsCultureInvariant(TEXT("N")), FText::AsCultureInvariant(TEXT("NE")), FText::AsCultureInvariant(TEXT("E")), FText::AsCultureInvariant(TEXT("SE")),
			FText::AsCultureInvariant(TEXT("S")), FText::AsCultureInvariant(TEXT("SW")), FText::AsCultureInvariant(TEXT("W")), FText::AsCultureInvariant(TEXT("NW")),
		};
		return Directions[(Octant % 8 + 8) % 8];
	}

	void AddColumn(UWidgetTree& Tree, UHorizontalBox* Box, UWidget* Content, float Width)
	{
		USizeBox* Column = Tree.ConstructWidget<USizeBox>();
		Column->SetWidthOverride(Width);
		Column->SetContent(Content);
		if (UHorizontalBoxSlot* ColumnSlot = Box->AddChildToHorizontalBox(Column))
		{
			ColumnSlot->SetVerticalAlignment(VAlign_Center);
		}
	}
}
