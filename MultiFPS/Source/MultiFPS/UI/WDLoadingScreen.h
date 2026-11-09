// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "Styling/SlateBrush.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "WDLoadingScreen.generated.h"

class SWidget;
class UWorld;
struct FWorldContext;

/** 로딩 화면 설정. 프로젝트 세팅 > Game > MultiFPS Loading Screen, DefaultGame.ini. */
UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "MultiFPS Loading Screen"))
class MULTIFPS_API UWDLoadingScreenSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	UWDLoadingScreenSettings();

	virtual FName GetCategoryName() const override { return TEXT("Game"); }

	/** 로딩마다 하나를 무작위로 보여 준다. */
	UPROPERTY(Config, EditAnywhere, Category = "Loading Screen")
	TArray<FText> Tips;

	/** 로딩이 빨리 끝나도 이만큼은 보여 준다(깜빡임 방지). */
	UPROPERTY(Config, EditAnywhere, Category = "Loading Screen", meta = (Units = "s", ClampMin = "0"))
	float MinimumDisplayTime = 1.5f;
};

/**
 * 맵을 옮길 때 로딩 화면을 띄운다. 맵 이름 · 모드 · 지도(UWDMapSettings의 MatchMaps) · 팁을 보여 준다.
 * - 통째 로딩(OpenLevel · 접속): 게임 스레드가 멈추므로 MoviePlayer가 따로 그린다. 에디터(PIE)에는 MoviePlayer가 없어 안 뜬다.
 * - 심리스 이동(로비 ↔ 매치): 월드가 계속 돌아가므로 뷰포트 맨 위에 올리고, 도착한 맵이 시작하면(전환 맵 말고) 내린다.
 * 콘솔 `WD.LoadingScreen [맵 패키지]`로 미리 볼 수 있다(인자 없으면 내림).
 */
UCLASS()
class MULTIFPS_API UWDLoadingScreenSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	/** MapName(패키지 경로, URL 옵션이 붙어도 됨)으로 가는 로딩 화면을 뷰포트에 띄운다. */
	void ShowOverlay(const FString& MapName);
	/** 최소 표시 시간을 채운 뒤 내린다. */
	void HideOverlay();

private:
	TSharedRef<SWidget> MakeScreen(const FString& MapName);

	void HandlePreLoadMap(const FWorldContext& WorldContext, const FString& MapName);
	void HandlePostLoadMap(UWorld* LoadedWorld);
	void HandleSeamlessTravelStart(UWorld* World, const FString& MapName);
	void RemoveOverlay();

	/** SImage는 브러시 포인터만 들고 있으므로 여기 둔다. UPROPERTY라 맵을 옮기는 GC 동안에도 그림이 살아 있다. */
	UPROPERTY(Transient)
	FSlateBrush MapBrush;

	TSharedPtr<SWidget> Overlay;
	/** 화면을 띄운 시각(FPlatformTime). */
	double ShownTime = 0.0;
	FTimerHandle HideTimer;
	FDelegateHandle PreLoadMapHandle;
	FDelegateHandle PostLoadMapHandle;
	FDelegateHandle SeamlessTravelHandle;
};
