// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

class AWDPlayerController;
class USizeBox;
class UWidget;
class UWidgetTree;
enum class EWDWeaponSlot : uint8;

namespace WDHUD
{
	// 페이드와 정리를 위한 갱신. 페이드에서 눈에 띄지 않을 만큼 촘촘하다.
	constexpr float FadeInterval = 0.1f;

	/** Slot에 플레이어가 지정한 키. 없으면 기본 레이아웃의 키. */
	FText GetSlotKeyName(const AWDPlayerController* Controller, EWDWeaponSlot Slot);

	/** Content 크기의 박스. Width > 0이면 그 너비, Height > 0이면 그 높이. */
	USizeBox* MakeSizeBox(UWidgetTree& Tree, UWidget* Content, float Width, float Height);
}
