// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "WDHitFeedbackComponent.generated.h"

class USoundBase;

/**
 * 내 공격이 맞았을 때 나만 듣는 소리(2D). 플레이어 컨트롤러에 붙고 OnHitConfirmed(ClientConfirmedHit)를 듣는다.
 * 몸통 · 머리 · 처치 · 머리 처치를 다른 소리로 내 연사 중에도 무엇을 맞혔는지 귀로 안다.
 * 소리는 DefaultGame.ini [/Script/MultiFPS.WDHitFeedbackComponent], 합성은 SourceArt/Sounds/make_sounds.py.
 */
UCLASS(Config = Game, ClassGroup = (MultiFPS))
class MULTIFPS_API UWDHitFeedbackComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UWDHitFeedbackComponent();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	UPROPERTY(Config, EditDefaultsOnly, Category = "Hit Feedback")
	TSoftObjectPtr<USoundBase> BodyHitSound;

	UPROPERTY(Config, EditDefaultsOnly, Category = "Hit Feedback")
	TSoftObjectPtr<USoundBase> HeadHitSound;

	UPROPERTY(Config, EditDefaultsOnly, Category = "Hit Feedback")
	TSoftObjectPtr<USoundBase> KillSound;

	UPROPERTY(Config, EditDefaultsOnly, Category = "Hit Feedback")
	TSoftObjectPtr<USoundBase> HeadKillSound;

	/** 몸통 소리 사이 최소 간격. 산탄 여러 알 · 빠른 연사가 한 덩어리로 들리게. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Hit Feedback", meta = (ClampMin = "0", Units = "s"))
	float MinBodyInterval = 0.05f;

private:
	void HandleHitConfirmed(bool bKilled, bool bHeadshot);

	/** 로컬 플레이어만 미리 읽어 붙잡는다(UWDRoundAnnouncer와 같은 이유: 맞힐 때마다 동기 읽기로 멈추지 않게). */
	TSharedPtr<struct FStreamableHandle> SoundsHandle;
	FDelegateHandle HitHandle;
	double LastBodyTime = -1.0;
};
