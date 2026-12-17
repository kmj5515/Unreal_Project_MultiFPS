// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "WDMusicSubsystem.generated.h"

class UAudioComponent;
class USoundBase;
struct FWorldContext;

/**
 * 배경 음악 한 곡. 맵이 바뀌어도 끊기지 않고 이어지다가(메인 메뉴 → 로비), UWDAudioSettings::MusicMaps에 없는 맵을
 * 불러오기 시작하면 줄어들며 꺼진다(경기 · 연습장). 누가 틀지는 맵 쪽이 정한다(AWDMenuHUD).
 * 소리는 사운드 클래스(SC_Music)를 따라 설정의 음악 음량을 받는다.
 */
UCLASS()
class MULTIFPS_API UWDMusicSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	static UWDMusicSubsystem* Get(const UObject* WorldContextObject);

	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	/** Music을 줄어든 데서 커지며 튼다. 같은 곡이 이미 나오면 그대로 둔다. 데디케이티드 서버에서는 아무것도 안 한다. */
	void PlayMusic(USoundBase* Music);

	/** FadeTime에 걸쳐 줄이고 끈다. */
	void StopMusic(float FadeTime);

private:
	void HandlePreLoadMap(const FWorldContext& Context, const FString& MapName);

	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> MusicComponent;

	FDelegateHandle PreLoadMapHandle;
};
