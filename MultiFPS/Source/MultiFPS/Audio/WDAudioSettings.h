// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "WDAudioSettings.generated.h"

class USoundAttenuation;
class USoundBase;
class USoundClass;
class USoundMix;

/** 플레이어가 따로 음량을 정하는 소리 종류 (효과음, 인터페이스 등). */
USTRUCT()
struct FWDVolumeCategory
{
	GENERATED_BODY()

	/** GameUserSettings.ini에 플레이어 음량을 저장하는 키. 한번 저장된 뒤에는 바꾸지 않는다. */
	UPROPERTY(EditAnywhere, Category = "Volume")
	FName Name;

	/** 설정 화면 소리 페이지에 표시. */
	UPROPERTY(EditAnywhere, Category = "Volume")
	FText DisplayName;

	/** 이 사운드 클래스와 자식 클래스의 소리가 음량을 따른다. */
	UPROPERTY(EditAnywhere, Category = "Volume")
	TSoftObjectPtr<USoundClass> SoundClass;
};

/**
 * 설정 화면이 제공하는 음량 분류. 프로젝트 세팅 > Game > MultiFPS Audio에 있고 DefaultGame.ini에 저장된다.
 * 각 항목은 사운드 클래스이며, UWDGameUserSettings가 플레이어 음량을 VolumeMix의 클래스 오버라이드로 설정해
 * 모든 오디오 디바이스에 계속 반영한다. 자기 클래스가 없는 소리는 엔진 기본 사운드 클래스
 * (Audio > Default Sound Class)로 재생되므로 이 중 하나여야 한다.
 */
UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "MultiFPS Audio"))
class MULTIFPS_API UWDAudioSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	virtual FName GetCategoryName() const override { return TEXT("Game"); }

	/** 분류별 음량을 싣는다. 자체 조정값은 비워 둔다. */
	UPROPERTY(Config, EditAnywhere, Category = "Volume")
	TSoftObjectPtr<USoundMix> VolumeMix;

	/** 소리 페이지에서 마스터 음량 아래에 나열하는 순서. */
	UPROPERTY(Config, EditAnywhere, Category = "Volume")
	TArray<FWDVolumeCategory> VolumeCategories;

	/** 적의 일반 능력 대사는 이 감쇠로 그 자리에서 들린다(나 · 팀원 · 궁극기는 무전처럼 거리 무관). */
	UPROPERTY(Config, EditAnywhere, Category = "Voice")
	TSoftObjectPtr<USoundAttenuation> EnemyVoiceAttenuation;

	/** 팀원 대사는 내 대사보다 조금 작게(무전). */
	UPROPERTY(Config, EditAnywhere, Category = "Voice", meta = (ClampMin = "0", ClampMax = "2"))
	float TeamVoiceVolume = 0.8f;

	/** 한 사람이 이보다 자주 말하지 않는다. 궁극기 대사는 예외. */
	UPROPERTY(Config, EditAnywhere, Category = "Voice", meta = (ClampMin = "0", Units = "s"))
	float MinVoiceInterval = 4.f;

	/** 메인 메뉴 · 로비 배경 음악(반복). 메뉴 HUD가 틀고 UWDMusicSubsystem이 맵을 넘어 이어 간다. */
	UPROPERTY(Config, EditAnywhere, Category = "Music")
	TSoftObjectPtr<USoundBase> MenuMusic;

	/** 음악이 이어지는 맵. 여기 없는 맵을 불러오기 시작하면 음악이 줄어들며 꺼진다. */
	UPROPERTY(Config, EditAnywhere, Category = "Music")
	TArray<TSoftObjectPtr<UWorld>> MusicMaps;

	UPROPERTY(Config, EditAnywhere, Category = "Music", meta = (ClampMin = "0", Units = "s"))
	float MusicFadeTime = 2.f;

	/** 모든 메뉴 버튼(WDUIStyle::ApplyButtonSounds)을 누를 때. 2D, Interface 클래스여야 한다. */
	UPROPERTY(Config, EditAnywhere, Category = "Interface")
	TSoftObjectPtr<USoundBase> ButtonPressSound;

	UPROPERTY(Config, EditAnywhere, Category = "Interface")
	TSoftObjectPtr<USoundBase> ButtonHoverSound;

	/** 되돌릴 수 없는 결정(요원 확정 등) 버튼은 일반 클릭 대신 이것. */
	UPROPERTY(Config, EditAnywhere, Category = "Interface")
	TSoftObjectPtr<USoundBase> ConfirmSound;

	/** 구매 · 판매가 됐다(AWDPlayerController::ClientBuySucceeded). */
	UPROPERTY(Config, EditAnywhere, Category = "Interface")
	TSoftObjectPtr<USoundBase> BuySound;

	/** 구매 · 판매가 안 됐다(돈 부족 등, ClientBuyFailed). */
	UPROPERTY(Config, EditAnywhere, Category = "Interface")
	TSoftObjectPtr<USoundBase> BuyFailSound;

	/** 다른 사람의 채팅이 왔다. */
	UPROPERTY(Config, EditAnywhere, Category = "Interface")
	TSoftObjectPtr<USoundBase> ChatSound;

	/** 로컬 플레이어가 경기에 들어올 때 미리 읽을 Interface 소리들(경기 중 동기 로딩을 피함). */
	void GetInterfaceSoundPaths(TArray<FSoftObjectPath>& OutPaths) const;

	/** Interface 소리를 2D로 낸다. 비었으면 아무것도 안 한다. 미리 읽혀 있지 않으면 여기서 읽는다. */
	static void PlayInterfaceSound(const UObject* WorldContext, const TSoftObjectPtr<USoundBase>& Sound);
};
