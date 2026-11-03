// Copyright Epic Games, Inc. All Rights Reserved.

#include "Game/WDMatchMode.h"

#define LOCTEXT_NAMESPACE "WDMatchMode"

FText WDMatchMode::GetDisplayName(EWDMatchMode Mode)
{
	return Mode == EWDMatchMode::Normal ? LOCTEXT("Normal", "NORMAL MATCH") : LOCTEXT("Bots", "BOT MATCH");
}

FText WDMatchMode::GetDescription(EWDMatchMode Mode)
{
	return Mode == EWDMatchMode::Normal ? LOCTEXT("NormalDescription", "5v5 against other players. The leader can add bots to empty places.")
		: LOCTEXT("BotsDescription", "Your team against a team of bots. Bots also fill your empty places.");
}

#undef LOCTEXT_NAMESPACE
