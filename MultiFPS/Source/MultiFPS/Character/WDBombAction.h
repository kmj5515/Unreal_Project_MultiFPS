// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

/** 캐릭터가 지금 폭탄에 하고 있는 일. 폭탄의 복제 상태(AWDBomb::ActionCharacter)에서 모든 머신이 같은 값을 얻는다. */
enum class EWDBombAction : uint8
{
	None,
	Plant,
	Defuse,
};
