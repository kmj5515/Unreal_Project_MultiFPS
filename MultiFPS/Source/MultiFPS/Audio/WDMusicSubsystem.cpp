// Copyright Epic Games, Inc. All Rights Reserved.

#include "Audio/WDMusicSubsystem.h"
#include "Audio/WDAudioSettings.h"
#include "Components/AudioComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/PackageName.h"
#include "MultiFPS.h"
#include "Sound/SoundBase.h"
#include "UObject/UObjectGlobals.h"

UWDMusicSubsystem* UWDMusicSubsystem::Get(const UObject* WorldContextObject)
{
	const UWorld* World = GEngine ? GEngine->GetWorldFromContextObject(WorldContextObject, EGetWorldErrorMode::ReturnNull) : nullptr;
	const UGameInstance* GameInstance = World ? World->GetGameInstance() : nullptr;
	return GameInstance ? GameInstance->GetSubsystem<UWDMusicSubsystem>() : nullptr;
}

void UWDMusicSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	PreLoadMapHandle = FCoreUObjectDelegates::PreLoadMapWithContext.AddUObject(this, &ThisClass::HandlePreLoadMap);
}

void UWDMusicSubsystem::Deinitialize()
{
	FCoreUObjectDelegates::PreLoadMapWithContext.Remove(PreLoadMapHandle);
	if (MusicComponent)
	{
		MusicComponent->Stop();
		MusicComponent = nullptr;
	}
	Super::Deinitialize();
}

void UWDMusicSubsystem::PlayMusic(USoundBase* Music)
{
	const UWorld* World = GetGameInstance() ? GetGameInstance()->GetWorld() : nullptr;
	if (!Music || !World || World->GetNetMode() == NM_DedicatedServer)
	{
		return;
	}
	if (MusicComponent && MusicComponent->Sound == Music && MusicComponent->IsPlaying())
	{
		return;
	}
	if (MusicComponent)
	{
		MusicComponent->Stop();
	}
	// 레벨에 속하지 않게 만들어 맵을 옮겨도 이어진다. 꺼도 다시 쓰도록 자동 삭제는 끈다
	MusicComponent = UGameplayStatics::CreateSound2D(World, Music, 1.f, 1.f, 0.f, nullptr, /*bPersistAcrossLevelTransition*/ true, /*bAutoDestroy*/ false);
	if (MusicComponent)
	{
		MusicComponent->bIsUISound = true;
		MusicComponent->FadeIn(GetDefault<UWDAudioSettings>()->MusicFadeTime);
		UE_LOGF(LogMultiFPS, Log, "Music: playing %ls", *Music->GetName());
	}
}

void UWDMusicSubsystem::StopMusic(float FadeTime)
{
	if (MusicComponent && MusicComponent->IsPlaying())
	{
		MusicComponent->FadeOut(FadeTime, 0.f);
		UE_LOGF(LogMultiFPS, Log, "Music: fading out over %.1fs", FadeTime);
	}
}

void UWDMusicSubsystem::HandlePreLoadMap(const FWorldContext& Context, const FString& MapName)
{
	// 엔진 전역 알림이라 다른 게임 인스턴스(PIE 여러 창)의 맵 이동은 무시한다
	if (Context.OwningGameInstance != GetGameInstance() || !MusicComponent)
	{
		return;
	}
	const UWDAudioSettings* Settings = GetDefault<UWDAudioSettings>();
	const FString ShortName = FPackageName::GetShortName(MapName);
	const bool bKeep = Settings->MusicMaps.ContainsByPredicate([&ShortName](const TSoftObjectPtr<UWorld>& Map)
	{
		return FPackageName::GetShortName(Map.ToSoftObjectPath().GetLongPackageName()) == ShortName;
	});
	UE_LOGF(LogMultiFPS, Log, "Music: loading %ls, %ls", *ShortName, bKeep ? TEXT("keeps playing") : TEXT("stops"));
	if (!bKeep)
	{
		StopMusic(Settings->MusicFadeTime);
	}
}
