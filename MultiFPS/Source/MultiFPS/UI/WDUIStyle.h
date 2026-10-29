// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Layout/Geometry.h"
#include "Comms/WDChatTypes.h"
#include "Comms/WDPingTypes.h"

class AWDPlayerState;
class FSlateWindowElementList;
class UBorder;
class UButton;
class UEditableTextBox;
class UHorizontalBox;
class UProgressBar;
class UTextBlock;
class UVerticalBox;
class UWidget;
class UWidgetTree;

/** Colours, sizes, widget builders and paint helpers the code-built layouts share. */
namespace WDUIStyle
{
	inline const FLinearColor Text(0.95f, 0.95f, 0.95f);
	inline const FLinearColor DimText(0.65f, 0.65f, 0.65f);
	inline const FLinearColor Money(0.55f, 0.9f, 0.45f);
	inline const FLinearColor Good(0.55f, 0.9f, 0.45f);
	inline const FLinearColor Warning(1.f, 0.8f, 0.2f);
	inline const FLinearColor Bad(0.9f, 0.35f, 0.3f);
	inline const FLinearColor Backdrop(0.f, 0.f, 0.f, 0.35f);
	inline const FLinearColor Panel(0.f, 0.f, 0.f, 0.75f);
	inline const FLinearColor Row(1.f, 1.f, 1.f, 0.06f);
	inline const FLinearColor Button(0.2f, 0.45f, 0.25f, 0.9f);
	inline const FLinearColor ButtonHovered(0.3f, 0.6f, 0.35f, 1.f);
	inline const FLinearColor ButtonPressed(0.15f, 0.35f, 0.2f, 1.f);
	inline const FLinearColor ButtonDisabled(1.f, 1.f, 1.f, 0.08f);

	// HUD
	inline const FLinearColor Health(0.85f, 0.85f, 0.85f);
	inline const FLinearColor LowHealth(0.9f, 0.2f, 0.15f);
	/** Armor. */
	inline const FLinearColor Shield(0.45f, 0.75f, 0.95f);
	inline const FLinearColor LowAmmo(1.f, 0.35f, 0.25f);
	inline const FLinearColor Friendly(0.4f, 0.75f, 1.f);
	inline const FLinearColor OwnMark(0.5f, 1.f, 0.6f);
	inline const FLinearColor Damage(0.85f, 0.1f, 0.05f);
	/** The bomb, its carrier and where it lies. */
	inline const FLinearColor BombMark(1.f, 0.55f, 0.1f);
	inline const FLinearColor HUDPanel(0.f, 0.f, 0.f, 0.45f);
	inline const FLinearColor HUDPanelSelected(1.f, 1.f, 1.f, 0.25f);
	inline const FLinearColor BarBackground(1.f, 1.f, 1.f, 0.15f);
	inline const FLinearColor InputField(1.f, 1.f, 1.f, 0.1f);
	inline const FLinearColor InputFieldFocused(1.f, 1.f, 1.f, 0.18f);

	/** Gap between HUD panels and the screen edge, at the 1080p reference size. */
	constexpr float HUDMargin = 40.f;

	/** The chat log and the chat box sit at the left edge with their bottom this far down the screen, this wide. */
	constexpr float ChatBottom = 0.72f;
	constexpr float ChatWidth = 440.f;

	constexpr float PanelPadding = 20.f;
	constexpr float RowPadding = 8.f;
	constexpr float RowSpacing = 6.f;

	UTextBlock* MakeText(UWidgetTree& Tree, int32 FontSize, const FLinearColor& Color);

	/** A flat button holding a centred Label. */
	UButton* MakeButton(UWidgetTree& Tree, const FText& Label, int32 FontSize = 12);

	/** A dark field to type in, with light text. */
	UEditableTextBox* MakeTextBox(UWidgetTree& Tree, int32 FontSize = 12);

	/** A flat bar filled with Color over a faint background. */
	UProgressBar* MakeBar(UWidgetTree& Tree, const FLinearColor& Color);

	/** A dark box with Padding around its content. */
	UBorder* MakePanel(UWidgetTree& Tree, const FLinearColor& Color = HUDPanel, float Padding = 10.f);

	/**
	 * The root of a menu layout: a Panel box PanelPadding in and Width wide, holding rows top to bottom; returns the rows.
	 * With a BackdropColor the root covers the screen in it, centring the panel and catching clicks beside it; without one the panel is the root.
	 */
	UVerticalBox* MakeMenuPanel(UWidgetTree& Tree, float Width, const TOptional<FLinearColor>& BackdropColor = Backdrop);

	/** Adds Content to Rows at Height tall, RowSpacing from the rows around it. */
	void AddButtonRow(UWidgetTree& Tree, UVerticalBox& Rows, UWidget* Content, float Height);

	/** Enemies' colour, as the player picked it in the settings (UWDGameUserSettings::GetEnemyColor). */
	FLinearColor GetEnemyColor();

	/** Friendly for the local team, GetEnemyColor otherwise. */
	FLinearColor GetTeamColor(int32 Team, int32 LocalTeam);

	/** GetEnemyColor for an enemy ping; the local player's own in OwnMark, teammates' Friendly. */
	FLinearColor GetPingColor(const FWDPing& Ping, const AWDPlayerState* LocalPlayer);

	/** What a ping marks, e.g. "ENEMY"; empty for a spot. */
	FText DescribePing(EWDPingKind Kind);

	/**
	 * A chat line, "[TEAM] Name: text", and its colour: the team's channel in Friendly,
	 * everyone's in plain text from the local team and in Enemy from the others.
	 */
	FText DescribeChatMessage(const FWDChatMessage& Message, int32 LocalTeam, FLinearColor& OutColor);

	/** A chat line on a faint backing, wrapped at ChatWidth. */
	UWidget* MakeChatLine(UWidgetTree& Tree, const FWDChatMessage& Message, int32 LocalTeam);

	/** "ALL" or "TEAM". */
	FText GetChatChannelName(EWDChatChannel Channel);

	// Paint helpers, in the widget's local units

	void DrawLine(FSlateWindowElementList& Out, int32 Layer, const FGeometry& Geometry, const FVector2f& From, const FVector2f& To, const FLinearColor& Color, float Thickness);
	void DrawBox(FSlateWindowElementList& Out, int32 Layer, const FGeometry& Geometry, const FVector2f& TopLeft, const FVector2f& Size, const FLinearColor& Color);
	/** A circle outline of Segments straight pieces. */
	void DrawCircle(FSlateWindowElementList& Out, int32 Layer, const FGeometry& Geometry, const FVector2f& Center, float Radius, const FLinearColor& Color, float Thickness, int32 Segments = 24);
	/** A square standing on a corner, the ping mark: filled faintly, outlined in Color. */
	void DrawDiamond(FSlateWindowElementList& Out, int32 Layer, const FGeometry& Geometry, const FVector2f& Center, float Radius, const FLinearColor& Color);
	/** Draws Text with the middle of its top edge at TopCenter; returns its size. */
	FVector2f DrawCenteredText(FSlateWindowElementList& Out, int32 Layer, const FGeometry& Geometry, const FText& Text, int32 FontSize, const FVector2f& TopCenter, const FLinearColor& Color);

	// Numbers with their units, in the current culture's wording
	/** A short distance mark, e.g. "120m". */
	FText FormatDistance(int32 Meters);
	FText FormatPercent(int32 Percent);
	/** "N", "NE" ... for Octant 0 (north) to 7, clockwise. */
	FText GetCompassDirection(int32 Octant);

	/** Adds Content to Box in a column Width wide. */
	void AddColumn(UWidgetTree& Tree, UHorizontalBox* Box, UWidget* Content, float Width);
}
