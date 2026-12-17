// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/WDMenuHUD.h"
#include "Audio/WDAudioSettings.h"
#include "Audio/WDMusicSubsystem.h"
#include "Sound/SoundBase.h"
#include "Game/WDMenuStage.h"
#include "UI/WDLobbyWidget.h"
#include "UI/WDMainMenuWidget.h"

void AWDMenuHUD::BeginPlay()
{
	Super::BeginPlay();

	// 폰이 없어 그대로면 맵 원점을 본다
	AWDMenuStage::ViewFromStage(PlayerOwner);
	PushMenu(RootMenuClass);

	// 메인 메뉴에서 로비로 와도 같은 곡이면 이어진다. 메뉴 화면이라 기다려도 되니 바로 불러온다
	if (UWDMusicSubsystem* Music = UWDMusicSubsystem::Get(this))
	{
		Music->PlayMusic(GetDefault<UWDAudioSettings>()->MenuMusic.LoadSynchronous());
	}
}

AWDMainMenuHUD::AWDMainMenuHUD()
{
	RootMenuClass = UWDMainMenuWidget::StaticClass();
}

AWDLobbyHUD::AWDLobbyHUD()
{
	RootMenuClass = UWDLobbyWidget::StaticClass();
}
