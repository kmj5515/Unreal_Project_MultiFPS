// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "WDMapSettings.generated.h"

class UWorld;

/** 로비가 제시하는, 매치를 할 수 있는 맵. */
USTRUCT(BlueprintType)
struct FWDMatchMap
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Maps")
	TSoftObjectPtr<UWorld> Map;

	/** 로비에 표시. */
	UPROPERTY(EditAnywhere, Category = "Maps")
	FText DisplayName;

	/** 로딩 화면에 크게 깔리는 맵 그림. 비면 어두운 배경만. */
	UPROPERTY(EditAnywhere, Category = "Maps")
	TSoftObjectPtr<UTexture2D> LoadingImage;
};

/**
 * 게임이 오가는 맵 설정. 프로젝트 세팅 > Game > MultiFPS Maps에 있고 DefaultGame.ini에 저장된다:
 * 메인 메뉴, 매치 전에 모이는 로비, 매치를 할 수 있는 맵.
 * 심리스 트래블이 거치는 전환 맵은 엔진 설정이다 (Maps & Modes > Transition Map).
 */
UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "MultiFPS Maps"))
class MULTIFPS_API UWDMapSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	virtual FName GetCategoryName() const override { return TEXT("Game"); }

	/** 게임이 시작하는 곳이자 로비나 매치에서 나갈 때 가는 곳. */
	UPROPERTY(Config, EditAnywhere, Category = "Maps", meta = (AllowedTypes = "World"))
	TSoftObjectPtr<UWorld> MainMenuMap;

	/** 메인 메뉴에서 호스팅할 때 쓴다. 매치는 여기서 시작하고 끝나면 여기로 돌아온다. */
	UPROPERTY(Config, EditAnywhere, Category = "Maps", meta = (AllowedTypes = "World"))
	TSoftObjectPtr<UWorld> LobbyMap;

	/** 메인 메뉴의 연습장 버튼이 혼자 여는 맵(WDPractice::Option). 폭탄 지점이 있어야 설치 · 해체를 연습할 수 있다. */
	UPROPERTY(Config, EditAnywhere, Category = "Maps", meta = (AllowedTypes = "World"))
	TSoftObjectPtr<UWorld> PracticeMap;

	/** 방장이 로비에서 고를 수 있는 맵. 처음엔 첫 번째가 선택돼 있다. */
	UPROPERTY(Config, EditAnywhere, Category = "Maps")
	TArray<FWDMatchMap> MatchMaps;

	/** 호스팅한 게임의 정원 (호스트 포함). AWDGameMode::MaxTeamSize인 두 팀. */
	UPROPERTY(Config, EditAnywhere, Category = "Lobby", meta = (ClampMin = "1"))
	int32 MaxPlayers = 10;

	/** 호스팅한 게임이 듣는 포트이자 주소를 주지 않았을 때 접속하는 포트. */
	UPROPERTY(Config, EditAnywhere, Category = "Lobby", meta = (ClampMin = "1", ClampMax = "65535"))
	int32 Port = 7777;

	/** 맵의 패키지 이름 (예: "/Game/Maps/L_Lobby"). 이동 URL용이며 설정이 없으면 빈 값. */
	static FString GetMapName(const TSoftObjectPtr<UWorld>& Map) { return Map.IsNull() ? FString() : Map.ToSoftObjectPath().GetLongPackageName(); }
};
