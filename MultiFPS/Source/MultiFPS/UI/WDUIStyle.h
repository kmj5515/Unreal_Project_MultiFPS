// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Layout/Geometry.h"
#include "Comms/WDChatTypes.h"
#include "WDPingTypes.h"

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
struct FButtonStyle;

/** 레이아웃들이 공유하는 색, 크기, 위젯 빌더, Paint 헬퍼. */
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
	// 보조 버튼: 주 행동(초록)과 구분되는 반투명 흰 바탕
	inline const FLinearColor QuietButton(1.f, 1.f, 1.f, 0.1f);
	inline const FLinearColor QuietButtonHovered(1.f, 1.f, 1.f, 0.22f);
	inline const FLinearColor QuietButtonPressed(1.f, 1.f, 1.f, 0.05f);

	// HUD 색
	inline const FLinearColor Health(0.85f, 0.85f, 0.85f);
	inline const FLinearColor LowHealth(0.9f, 0.2f, 0.15f);
	inline const FLinearColor Shield(0.45f, 0.75f, 0.95f);
	inline const FLinearColor LowAmmo(1.f, 0.35f, 0.25f);
	inline const FLinearColor Friendly(0.4f, 0.75f, 1.f);
	inline const FLinearColor OwnMark(0.5f, 1.f, 0.6f);
	inline const FLinearColor Damage(0.85f, 0.1f, 0.05f);
	/** 폭탄, 운반자, 놓인 위치. */
	inline const FLinearColor BombMark(1.f, 0.55f, 0.1f);
	inline const FLinearColor HUDPanel(0.f, 0.f, 0.f, 0.45f);
	inline const FLinearColor HUDPanelSelected(1.f, 1.f, 1.f, 0.25f);
	inline const FLinearColor BarBackground(1.f, 1.f, 1.f, 0.15f);
	inline const FLinearColor InputField(1.f, 1.f, 1.f, 0.1f);
	inline const FLinearColor InputFieldFocused(1.f, 1.f, 1.f, 0.18f);

	/** HUD 패널과 화면 가장자리의 간격. 1080p 기준 크기. */
	constexpr float HUDMargin = 40.f;
	/** 가운데 아래 스킬 바(카드 5장, 칸 간격 112)의 절반 너비 + 여백. 체력은 이만큼 왼쪽, 탄약은 오른쪽에 붙는다. */
	constexpr float BottomBarHalfWidth = 300.f;
	/** 아래 가운데 줄(체력 · 스킬 · 탄약)과 화면 아래 간격. 다른 패널보다 바닥에 붙인다. */
	constexpr float HUDBottomMargin = 20.f;

	/** 채팅 로그와 채팅 입력창은 왼쪽 가장자리에서 아래쪽이 화면 아래로 이만큼 떨어지고 이만큼 넓다. */
	constexpr float ChatBottom = 0.72f;
	constexpr float ChatWidth = 440.f;

	constexpr float PanelPadding = 20.f;
	constexpr float RowPadding = 8.f;
	constexpr float RowSpacing = 6.f;

	UTextBlock* MakeText(UWidgetTree& Tree, int32 FontSize, const FLinearColor& Color);

	/** 받은 칸을 넘는 글을 말줄임(…)으로 자른다. Slate는 잘림 영역으로 넘침을 판단하므로 자기 경계로 잘림도 켠다. bMultiline이면 보이는 마지막 줄 끝에서. */
	void ClipWithEllipsis(UTextBlock& TextBlock, bool bMultiline = false);

	/** Label이 가운데 있는 플랫 버튼. */
	UButton* MakeButton(UWidgetTree& Tree, const FText& Label, int32 FontSize = 12);

	/** 누름 · 가리킴 소리(UWDAudioSettings Interface)를 Style에 넣는다. MakeButton류는 이미 넣는다. bConfirm이면 누름 소리가 ConfirmSound. */
	void ApplyButtonSounds(FButtonStyle& Style, bool bConfirm = false);

	/** MakeButton과 같은 모양의 보조 버튼(설정 · 종료처럼 주 행동이 아닌 것). */
	UButton* MakeQuietButton(UWidgetTree& Tree, const FText& Label, int32 FontSize = 12);

	/** 밝은 글자의 어두운 입력 필드. */
	UEditableTextBox* MakeTextBox(UWidgetTree& Tree, int32 FontSize = 12);

	/** 옅은 배경 위에 Color로 채우는 플랫 바. */
	UProgressBar* MakeBar(UWidgetTree& Tree, const FLinearColor& Color);

	/** 내용 둘레에 Padding이 있는 어두운 박스. */
	UBorder* MakePanel(UWidgetTree& Tree, const FLinearColor& Color = HUDPanel, float Padding = 10.f);

	/**
	 * 메뉴 레이아웃의 루트: PanelPadding 안쪽에 Width 너비의 Panel 박스가 행들을 위에서 아래로 담는다. 행들을
	 * 반환한다. BackdropColor가 있으면 루트가 그 색으로 화면을 덮고 패널을 가운데 두며 패널 바깥 클릭을 받는다.
	 * 없으면 패널이 루트다.
	 */
	UVerticalBox* MakeMenuPanel(UWidgetTree& Tree, float Width, const TOptional<FLinearColor>& BackdropColor = Backdrop);

	/** Content를 Rows에 Height 높이로 추가한다. 주변 행과 RowSpacing 간격. */
	void AddButtonRow(UWidgetTree& Tree, UVerticalBox& Rows, UWidget* Content, float Height);

	/** 적 색. 플레이어가 설정에서 고른 것(UWDGameUserSettings::GetEnemyColor). */
	FLinearColor GetEnemyColor();

	/** 로컬 팀이면 Friendly, 아니면 GetEnemyColor. */
	FLinearColor GetTeamColor(int32 Team, int32 LocalTeam);

	/** 적 핑이면 GetEnemyColor, 로컬 플레이어 본인 것은 OwnMark, 팀원 것은 Friendly. */
	FLinearColor GetPingColor(const FWDPing& Ping, const AWDPlayerState* LocalPlayer);

	/** 핑이 가리키는 것. 예: "ENEMY". 지점이면 빈 값. */
	FText DescribePing(EWDPingKind Kind);

	/**
	 * 채팅 한 줄, "[TEAM] Name: text"과 그 색: 팀 채널은 Friendly, 전체 채널은 로컬 팀의 것이면 일반
	 * 글자색, 다른 팀의 것이면 Enemy.
	 */
	FText DescribeChatMessage(const FWDChatMessage& Message, int32 LocalTeam, FLinearColor& OutColor);

	/** 옅은 배경 위의 채팅 한 줄. ChatWidth에서 줄바꿈한다. */
	UWidget* MakeChatLine(UWidgetTree& Tree, const FWDChatMessage& Message, int32 LocalTeam);

	/** "ALL" 또는 "TEAM". */
	FText GetChatChannelName(EWDChatChannel Channel);

	// Paint 헬퍼. 위젯 로컬 단위

	void DrawLine(FSlateWindowElementList& Out, int32 Layer, const FGeometry& Geometry, const FVector2f& From, const FVector2f& To, const FLinearColor& Color, float Thickness);
	void DrawBox(FSlateWindowElementList& Out, int32 Layer, const FGeometry& Geometry, const FVector2f& TopLeft, const FVector2f& Size, const FLinearColor& Color);
	/** Segments개의 직선으로 그린 원 윤곽. */
	void DrawCircle(FSlateWindowElementList& Out, int32 Layer, const FGeometry& Geometry, const FVector2f& Center, float Radius, const FLinearColor& Color, float Thickness, int32 Segments = 24);
	/** 꼭짓점으로 선 정사각형. 핑 표시. 옅게 채우고 Color로 윤곽을 그린다. */
	void DrawDiamond(FSlateWindowElementList& Out, int32 Layer, const FGeometry& Geometry, const FVector2f& Center, float Radius, const FLinearColor& Color);
	/** Text를 윗변 중앙이 TopCenter에 오게 그리고 크기를 반환한다. */
	FVector2f DrawCenteredText(FSlateWindowElementList& Out, int32 Layer, const FGeometry& Geometry, const FText& Text, int32 FontSize, const FVector2f& TopCenter, const FLinearColor& Color);

	// 단위가 붙은 숫자, 현재 컬처의 표기
	/** 짧은 거리 표기. 예: "120m". */
	FText FormatDistance(int32 Meters);
	FText FormatPercent(int32 Percent);
	/** Octant 0(북)~7(시계 방향)에 해당하는 "N", "NE" ... */
	FText GetCompassDirection(int32 Octant);

	/** Content를 Width 너비의 열로 Box에 추가한다. */
	void AddColumn(UWidgetTree& Tree, UHorizontalBox* Box, UWidget* Content, float Width);
}
