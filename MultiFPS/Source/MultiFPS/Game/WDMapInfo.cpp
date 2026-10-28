// Copyright Epic Games, Inc. All Rights Reserved.

#include "Game/WDMapInfo.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "EngineUtils.h"

AWDMapInfo::AWDMapInfo()
{
	PrimaryActorTick.bCanEverTick = false;
	bIsEditorOnlyActor = false;
#if WITH_EDITORONLY_DATA
	// The map screen reads it wherever the player is
	SetIsSpatiallyLoaded(false);
#endif
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
}

const AWDMapInfo* AWDMapInfo::Find(const UWorld* World)
{
	if (!World)
	{
		return nullptr;
	}
	for (TActorIterator<AWDMapInfo> It(const_cast<UWorld*>(World)); It; ++It)
	{
		return *It;
	}
	return nullptr;
}
