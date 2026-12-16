// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/WDLoadingScreen.h"

#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/GameViewportClient.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "GameMapsSettings.h"
#include "Game/WDMapSettings.h"
#include "HAL/IConsoleManager.h"
#include "Misc/PackageName.h"
#include "MoviePlayer.h"
#include "Styling/CoreStyle.h"
#include "TimerManager.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Images/SThrobber.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScaleBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

DEFINE_LOG_CATEGORY_STATIC(LogWDLoadingScreen, Log, All);

#define LOCTEXT_NAMESPACE "WDLoadingScreen"

namespace
{
	/** 게임 HUD · 메뉴 위에 덮이도록. UMG AddToViewport 기본 Z는 0. */
	constexpr int32 OverlayZOrder = 1000;

	const FLinearColor ScreenColor(0.006f, 0.007f, 0.01f);
	const FLinearColor AccentColor(1.f, 0.55f, 0.1f);

	/** URL 옵션(?Listen 등)을 떼고 패키지 경로만. */
	FString StripOptions(const FString& MapName)
	{
		FString Package = MapName;
		int32 OptionAt;
		if (Package.FindChar(TEXT('?'), OptionAt))
		{
			Package.LeftInline(OptionAt);
		}
		return Package;
	}

	/** 패키지 경로든 짧은 이름이든, PIE 접두사를 뗀 짧은 맵 이름. */
	FString ShortMapName(const FString& MapName)
	{
		return UWorld::RemovePIEPrefix(FPackageName::GetShortName(StripOptions(MapName)));
	}

	bool IsSameMap(const FString& MapName, const TSoftObjectPtr<UWorld>& Map)
	{
		return !Map.IsNull() && ShortMapName(MapName) == ShortMapName(UWDMapSettings::GetMapName(Map));
	}

	bool IsTransitionMap(const FString& MapName)
	{
		const FString& Transition = GetDefault<UGameMapsSettings>()->TransitionMap.GetLongPackageName();
		return !Transition.IsEmpty() && ShortMapName(MapName) == ShortMapName(Transition);
	}

	FAutoConsoleCommandWithWorldAndArgs LoadingScreenCommand(
		TEXT("WD.LoadingScreen"),
		TEXT("로딩 화면을 미리 본다. WD.LoadingScreen <맵 패키지 또는 짧은 이름> (인자 없으면 내림)"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			UGameInstance* GameInstance = World ? World->GetGameInstance() : nullptr;
			UWDLoadingScreenSubsystem* Subsystem = GameInstance ? GameInstance->GetSubsystem<UWDLoadingScreenSubsystem>() : nullptr;
			if (!Subsystem)
			{
				return;
			}
			if (Args.IsEmpty())
			{
				Subsystem->HideOverlay();
			}
			else
			{
				Subsystem->ShowOverlay(Args[0]);
			}
		}));
}

UWDLoadingScreenSettings::UWDLoadingScreenSettings()
{
	Tips = {
		LOCTEXT("TipBuy", "Buy time is short. Decide what you need before the round starts."),
		LOCTEXT("TipEconomy", "Losing rounds still pays. Saving a round can mean a full buy next time."),
		LOCTEXT("TipPlant", "Once the bomb is planted, defenders must defuse it or eliminate the attackers before it detonates."),
		LOCTEXT("TipDefuse", "Defusing takes time. Clear the area or have a teammate cover you."),
		LOCTEXT("TipFootsteps", "Running is loud. Walk to move without giving away your position."),
		LOCTEXT("TipAim", "Stop moving before you shoot. Moving shots spread wide."),
		LOCTEXT("TipAbilities", "Abilities are part of the plan. Use them to take space before you peek."),
		LOCTEXT("TipAbilityHelp", "Hold F1 in a match to see what your agent's abilities do."),
		LOCTEXT("TipPenetration", "Thin walls and crates don't stop every bullet. Heavy rounds go through cover."),
	};
}

bool UWDLoadingScreenSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	return !IsRunningDedicatedServer() && Super::ShouldCreateSubsystem(Outer);
}

void UWDLoadingScreenSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);

	PreLoadMapHandle = FCoreUObjectDelegates::PreLoadMapWithContext.AddUObject(this, &ThisClass::HandlePreLoadMap);
	PostLoadMapHandle = FCoreUObjectDelegates::PostLoadMapWithWorld.AddUObject(this, &ThisClass::HandlePostLoadMap);
	SeamlessTravelHandle = FWorldDelegates::OnSeamlessTravelStart.AddUObject(this, &ThisClass::HandleSeamlessTravelStart);
}

void UWDLoadingScreenSubsystem::Deinitialize()
{
	FCoreUObjectDelegates::PreLoadMapWithContext.Remove(PreLoadMapHandle);
	FCoreUObjectDelegates::PostLoadMapWithWorld.Remove(PostLoadMapHandle);
	FWorldDelegates::OnSeamlessTravelStart.Remove(SeamlessTravelHandle);
	RemoveOverlay();

	Super::Deinitialize();
}

TSharedRef<SWidget> UWDLoadingScreenSubsystem::MakeScreen(const FString& MapName)
{
	const UWDMapSettings* MapSettings = GetDefault<UWDMapSettings>();

	FText Title = FText::AsCultureInvariant(ShortMapName(MapName));
	FText Subtitle;
	UTexture2D* Image = nullptr;
	if (IsSameMap(MapName, MapSettings->LobbyMap))
	{
		Title = LOCTEXT("Lobby", "Lobby");
		Subtitle = LOCTEXT("LobbySubtitle", "Waiting for the match");
	}
	else if (IsSameMap(MapName, MapSettings->MainMenuMap))
	{
		Title = LOCTEXT("MainMenu", "Main Menu");
	}
	else
	{
		for (const FWDMatchMap& Match : MapSettings->MatchMaps)
		{
			if (IsSameMap(MapName, Match.Map))
			{
				Title = Match.DisplayName;
				Subtitle = LOCTEXT("MatchSubtitle", "5v5 · Plant / Defuse");
				// 로딩 직전에 부르므로 동기 로드. 작은 그림 한 장이다.
				Image = Match.LoadingImage.LoadSynchronous();
				break;
			}
		}
	}

	MapBrush = FSlateBrush();
	if (Image)
	{
		MapBrush.SetResourceObject(Image);
		MapBrush.ImageSize = FVector2D(Image->GetSizeX(), Image->GetSizeY());
	}

	const UWDLoadingScreenSettings* Settings = GetDefault<UWDLoadingScreenSettings>();
	const FText Tip = Settings->Tips.IsEmpty() ? FText::GetEmpty() : Settings->Tips[FMath::RandRange(0, Settings->Tips.Num() - 1)];

	TSharedRef<SOverlay> Screen = SNew(SOverlay)
		+ SOverlay::Slot()
		[
			SNew(SBorder)
			.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
			.BorderBackgroundColor(ScreenColor)
		];

	if (Image)
	{
		// 맵 그림은 위에서 본 배치도라 꽉 채우면 늘어져 보인다. 작전 브리핑처럼 오른쪽 위에 액자로.
		Screen->AddSlot()
		.HAlign(HAlign_Right)
		.VAlign(VAlign_Top)
		.Padding(FMargin(0.f, 72.f, 80.f, 0.f))
		[
			SNew(SBox)
			.WidthOverride(560.f)
			.HeightOverride(560.f)
			[
				SNew(SBorder)
				.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
				.BorderBackgroundColor(FLinearColor(1.f, 1.f, 1.f, 0.12f))
				.Padding(3.f)
				[
					SNew(SScaleBox)
					.Stretch(EStretch::ScaleToFit)
					[
						SNew(SImage)
						.Image(&MapBrush)
						.ColorAndOpacity(FLinearColor(0.85f, 0.85f, 0.85f, 1.f))
					]
				]
			]
		];
	}

	Screen->AddSlot()
	.VAlign(VAlign_Bottom)
	[
		SNew(SBorder)
		.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
		.BorderBackgroundColor(FLinearColor(0.f, 0.f, 0.f, 0.7f))
		.Padding(FMargin(80.f, 36.f, 80.f, 48.f))
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot()
			.FillWidth(1.f)
			.VAlign(VAlign_Bottom)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot()
				.AutoHeight()
				[
					SNew(STextBlock)
					.Text(Subtitle)
					.Visibility(Subtitle.IsEmpty() ? EVisibility::Collapsed : EVisibility::Visible)
					.Font(FCoreStyle::GetDefaultFontStyle("Bold", 16))
					.ColorAndOpacity(AccentColor)
				]
				+ SVerticalBox::Slot()
				.AutoHeight()
				.Padding(0.f, 4.f, 0.f, 0.f)
				[
					SNew(STextBlock)
					.Text(Title)
					.Font(FCoreStyle::GetDefaultFontStyle("Bold", 56))
					.ColorAndOpacity(FLinearColor::White)
				]
				+ SVerticalBox::Slot()
				.AutoHeight()
				.Padding(0.f, 18.f, 0.f, 0.f)
				[
					SNew(SBox)
					.MaxDesiredWidth(900.f)
					.Visibility(Tip.IsEmpty() ? EVisibility::Collapsed : EVisibility::Visible)
					[
						SNew(STextBlock)
						.Text(FText::Format(LOCTEXT("TipFormat", "TIP  {0}"), Tip))
						.AutoWrapText(true)
						.Font(FCoreStyle::GetDefaultFontStyle("Regular", 15))
						.ColorAndOpacity(FLinearColor(0.75f, 0.75f, 0.75f))
					]
				]
			]
			+ SHorizontalBox::Slot()
			.AutoWidth()
			.VAlign(VAlign_Bottom)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot()
				.AutoWidth()
				.VAlign(VAlign_Center)
				[
					SNew(SThrobber)
				]
				+ SHorizontalBox::Slot()
				.AutoWidth()
				.VAlign(VAlign_Center)
				.Padding(12.f, 0.f, 0.f, 0.f)
				[
					SNew(STextBlock)
					.Text(LOCTEXT("Loading", "Loading"))
					.Font(FCoreStyle::GetDefaultFontStyle("Bold", 14))
					.ColorAndOpacity(FLinearColor(0.75f, 0.75f, 0.75f))
				]
			]
		]
	];

	return Screen;
}

void UWDLoadingScreenSubsystem::ShowOverlay(const FString& MapName)
{
	UGameViewportClient* Viewport = GetGameInstance()->GetGameViewportClient();
	if (!Viewport)
	{
		return;
	}

	RemoveOverlay();
	Overlay = MakeScreen(MapName);
	Viewport->AddViewportWidgetContent(Overlay.ToSharedRef(), OverlayZOrder);
	ShownTime = FPlatformTime::Seconds();
	UE_LOG(LogWDLoadingScreen, Log, TEXT("Show: %s"), *MapName);
}

void UWDLoadingScreenSubsystem::HideOverlay()
{
	if (!Overlay.IsValid())
	{
		return;
	}

	const double Remaining = GetDefault<UWDLoadingScreenSettings>()->MinimumDisplayTime - (FPlatformTime::Seconds() - ShownTime);
	if (Remaining <= 0.0)
	{
		RemoveOverlay();
		return;
	}
	// 게임 인스턴스 타이머는 맵을 옮겨도 이어진다
	GetGameInstance()->GetTimerManager().SetTimer(HideTimer, FTimerDelegate::CreateUObject(this, &ThisClass::RemoveOverlay), static_cast<float>(Remaining), false);
}

void UWDLoadingScreenSubsystem::RemoveOverlay()
{
	if (UGameInstance* GameInstance = GetGameInstance())
	{
		GameInstance->GetTimerManager().ClearTimer(HideTimer);
		if (Overlay.IsValid())
		{
			if (UGameViewportClient* Viewport = GameInstance->GetGameViewportClient())
			{
				Viewport->RemoveViewportWidgetContent(Overlay.ToSharedRef());
			}
		}
	}
	if (Overlay.IsValid())
	{
		UE_LOG(LogWDLoadingScreen, Log, TEXT("Hide after %.2fs"), FPlatformTime::Seconds() - ShownTime);
	}
	Overlay.Reset();
}

void UWDLoadingScreenSubsystem::HandlePreLoadMap(const FWorldContext& WorldContext, const FString& MapName)
{
	if (WorldContext.OwningGameInstance != GetGameInstance())
	{
		return;
	}

	// 심리스 중 남은 오버레이는 통째 로딩이 지운다(뷰포트가 다시 만들어질 수 있음)
	RemoveOverlay();

	// PIE는 MoviePlayer가 없다(에디터 창을 막으면 안 되므로). 통째 로딩 화면은 패키징 · Standalone에서만.
	if (GIsEditor || !IsMoviePlayerEnabled() || IsTransitionMap(MapName))
	{
		return;
	}

	FLoadingScreenAttributes Attributes;
	Attributes.WidgetLoadingScreen = MakeScreen(MapName);
	Attributes.bAutoCompleteWhenLoadingCompletes = true;
	Attributes.MinimumLoadingScreenDisplayTime = GetDefault<UWDLoadingScreenSettings>()->MinimumDisplayTime;
	GetMoviePlayer()->SetupLoadingScreen(Attributes);
	UE_LOG(LogWDLoadingScreen, Log, TEXT("Movie: %s"), *MapName);
}

void UWDLoadingScreenSubsystem::HandlePostLoadMap(UWorld* LoadedWorld)
{
	// 심리스는 전환 맵에서도 한 번 불리므로 최종 맵에서만 내린다
	if (!LoadedWorld || LoadedWorld->GetGameInstance() != GetGameInstance() || IsTransitionMap(LoadedWorld->GetOutermost()->GetName()))
	{
		return;
	}
	HideOverlay();
}

void UWDLoadingScreenSubsystem::HandleSeamlessTravelStart(UWorld* World, const FString& MapName)
{
	if (!World || World->GetGameInstance() != GetGameInstance())
	{
		return;
	}
	ShowOverlay(MapName);
}

#undef LOCTEXT_NAMESPACE
