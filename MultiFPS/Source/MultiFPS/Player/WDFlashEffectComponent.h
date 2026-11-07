// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Camera/CameraModifier.h"
#include "Components/ActorComponent.h"
#include "WDFlashEffectComponent.generated.h"

class APawn;
class UAudioComponent;
class USceneCaptureComponent2D;
class USoundBase;
class USoundClass;
class USoundMix;
class UTextureRenderTarget2D;

DECLARE_MULTICAST_DELEGATE(FWDFlashedSignature);

/**
 * 로컬 플레이어가 섬광에 맞았을 때 본인에게만 보이고 들리는 연출. 플레이어 컨트롤러에 붙고 ClientFlashed가 Flash를 부른다.
 *  - 화면: 터진 순간을 찍은 잔상 · 흰 막 · 섬광 자리의 눈부신 자국(UWDFlashScreenWidget이 그림),
 *          과노출 · 블룸 · 흐림 · 색 빠짐(UWDFlashCameraModifier의 포스트 프로세스)
 *  - 소리: 효과음이 먹먹해지고(작게 · 저역 통과) 이명이 울리다가 시야와 함께 돌아온다
 * 세기(0~1)는 섬광을 얼마나 정면으로 봤는지다. 1이면 잠시 완전히 하얘지고, 낮으면 흰 막이 옅고 짧아 번지기만 한다.
 * 시간은 모두 이 머신의 월드 시각 기준이며 HUD · 카메라가 매 프레임 Get…으로 읽는다.
 * 큰 폭발 근처의 먹먹함(Deafen)도 같은 소리 분류를 써서 여기 있다(섬광과 따로 걸리고 폰이 바뀌어도 남는다).
 */
UCLASS(ClassGroup = (MultiFPS))
class MULTIFPS_API UWDFlashEffectComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UWDFlashEffectComponent();

	/** 이미 더 길고 센 섬광이 걸려 있으면 무시한다. Origin은 잔상 위 눈부신 자국 자리. */
	void Flash(float Duration, float Strength, const FVector& Origin);
	/** 연출을 바로 끝낸다(조종하는 폰이 바뀜). */
	void Clear();

	/** 효과음이 Duration초 동안 먹먹해졌다 돌아온다(이명 없음). 이미 먹먹하면 새로 건다. Strength 0~1. */
	void Deafen(float Duration, float Strength);

	bool IsFlashing(double Now) const;
	/** 흰 막 불투명도 0~1. */
	float GetWhiteness(double Now) const;
	/** 잔상(멈춘 장면) 불투명도 0~1. 흰 막보다 천천히 걷혀 돌아온 시야 위에 유령처럼 남는다. */
	float GetAfterimageOpacity(double Now) const;
	/** 눈부신 자국 세기 0~1. OutScreenFraction은 화면 크기 대비 위치(0~1). 섬광이 화면 밖이었으면 0. */
	float GetBurnOpacity(double Now, FVector2D& OutScreenFraction) const;
	/** 포스트 프로세스(과노출 · 블룸 · 흐림) 무게 0~1. */
	float GetBloomWeight(double Now) const;
	/** 잔상이 없으면(약한 섬광) null. */
	UTextureRenderTarget2D* GetAfterimage() const { return bHasAfterimage ? AfterimageTarget : nullptr; }

	FWDFlashedSignature OnFlashed;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	/** 세기 1에서 흰 막이 가득한 채 버티는 비율(나머지 동안 걷힌다). 세기에 비례해 짧아진다. */
	UPROPERTY(EditDefaultsOnly, Category = "Flash", meta = (ClampMin = "0", ClampMax = "1"))
	float HoldFraction = 0.45f;

	/** 가장 약한 섬광의 흰 막 최대 불투명도. 세기 1이면 1. */
	UPROPERTY(EditDefaultsOnly, Category = "Flash", meta = (ClampMin = "0", ClampMax = "1"))
	float WeakestWhiteness = 0.45f;

	/** 이 세기 이상이면 터진 순간의 장면을 찍어 잔상으로 남긴다. */
	UPROPERTY(EditDefaultsOnly, Category = "Flash", meta = (ClampMin = "0", ClampMax = "1"))
	float AfterimageMinStrength = 0.5f;

	UPROPERTY(EditDefaultsOnly, Category = "Flash", meta = (ClampMin = "0", ClampMax = "1"))
	float AfterimageOpacity = 0.5f;

	/** 잔상을 찍는 높이(픽셀). 너비는 화면 비율대로. 흐릿하게 보여서 낮아도 된다. */
	UPROPERTY(EditDefaultsOnly, Category = "Flash", meta = (ClampMin = "64"))
	int32 AfterimageHeight = 540;

	UPROPERTY(EditDefaultsOnly, Category = "Flash", meta = (ClampMin = "0", ClampMax = "1"))
	float BurnOpacity = 0.75f;

	/** 실명 시간 대비 눈부신 자국 · 포스트 프로세스가 남는 비율(흰 막보다 조금 더 간다). */
	UPROPERTY(EditDefaultsOnly, Category = "Flash", meta = (ClampMin = "1"))
	float LingerFraction = 1.15f;

	/** 먹먹하게 할 소리 분류(UWDAudioSettings::VolumeCategories의 이름). 이명은 Interface라 안 먹먹해진다. */
	UPROPERTY(EditDefaultsOnly, Category = "Flash|Sound")
	FName MuffledCategory = TEXT("Effects");

	/** 세기 1에서 효과음 볼륨 배율 · 저역 통과 주파수. 약하면 1 · MildLowPass 쪽으로. */
	UPROPERTY(EditDefaultsOnly, Category = "Flash|Sound", meta = (ClampMin = "0", ClampMax = "1"))
	float MuffledVolume = 0.2f;

	UPROPERTY(EditDefaultsOnly, Category = "Flash|Sound", meta = (ClampMin = "20", Units = "Hz"))
	float MuffledLowPass = 500.f;

	UPROPERTY(EditDefaultsOnly, Category = "Flash|Sound", meta = (ClampMin = "20", Units = "Hz"))
	float MildLowPass = 5000.f;

	/** Deafen이 다 걸리기까지의 시간. 폭발음의 첫 쾅은 그대로 들리고 울림 · 파편 소리부터 먹먹해진다. */
	UPROPERTY(EditDefaultsOnly, Category = "Flash|Sound", meta = (ClampMin = "0", Units = "s"))
	float DeafenAttack = 0.25f;

	/** Deafen 시간 중 먹먹한 채 버티는 비율(나머지 동안 돌아온다). */
	UPROPERTY(EditDefaultsOnly, Category = "Flash|Sound", meta = (ClampMin = "0", ClampMax = "1"))
	float DeafenHoldFraction = 0.35f;

	/** 2D 이명. 실명 동안 울리고 시야가 돌아오는 동안 사라진다. */
	UPROPERTY(EditDefaultsOnly, Category = "Flash|Sound")
	TObjectPtr<USoundBase> TinnitusSound;

private:
	/** 흰 막이 걷히기 시작하는 시각까지의 초. */
	float GetHoldTime() const;
	/** 흰 막이 걷히는 진행 0~1(버티는 동안 0). */
	float GetRecoverProgress(double Now) const;

	void CaptureAfterimage();
	void StartSound();
	/** 흰 막이 걷히기 시작할 때: 먹먹함 · 이명이 남은 시간 동안 사라진다. */
	void FadeSound();
	void StopSound();
	USoundClass* FindMuffledClass() const;
	/** 먹먹함을 Fade초에 걸쳐 걷는다. */
	void EndDeafen(float Fade);
	void FadeDeafen();

	UFUNCTION()
	void HandlePossessedPawnChanged(APawn* OldPawn, APawn* NewPawn);

	double StartTime = -1.0;
	float Duration = 0.f;
	float Strength = 0.f;
	FVector2D BurnFraction = FVector2D::ZeroVector;
	bool bHasBurn = false;
	bool bHasAfterimage = false;
	FTimerHandle RecoverTimer;
	FTimerHandle DeafenTimer;
	float DeafenFadeOut = 0.f;

	UPROPERTY(Transient)
	TObjectPtr<USceneCaptureComponent2D> Capture;

	UPROPERTY(Transient)
	TObjectPtr<UTextureRenderTarget2D> AfterimageTarget;

	UPROPERTY(Transient)
	TObjectPtr<USoundMix> MuffleMix;

	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> Tinnitus;

	UPROPERTY(Transient)
	TObjectPtr<USoundMix> DeafenMix;
};

/** 섬광의 과노출 · 블룸 · 흐림 · 색 빠짐. 무게는 카메라 소유 컨트롤러의 UWDFlashEffectComponent에서 매 프레임 읽는다. */
UCLASS()
class MULTIFPS_API UWDFlashCameraModifier : public UCameraModifier
{
	GENERATED_BODY()

protected:
	virtual void ModifyPostProcess(float DeltaTime, float& PostProcessBlendWeight, FPostProcessSettings& PostProcessSettings) override;

	/** 노출 보정(EV). 무게 1에서 더해진다. */
	UPROPERTY(EditDefaultsOnly, Category = "Flash")
	float ExposureBoost = 2.5f;

	UPROPERTY(EditDefaultsOnly, Category = "Flash", meta = (ClampMin = "0"))
	float BloomIntensity = 6.f;

	UPROPERTY(EditDefaultsOnly, Category = "Flash", meta = (ClampMin = "0", ClampMax = "1"))
	float Saturation = 0.3f;

	UPROPERTY(EditDefaultsOnly, Category = "Flash", meta = (ClampMin = "0"))
	float FringeIntensity = 3.f;

	/** 이 거리(cm)만 또렷하고 나머지가 번진다. 아주 가깝게 두어 화면 전체가 흐려지게 한다. */
	UPROPERTY(EditDefaultsOnly, Category = "Flash", meta = (ClampMin = "0", Units = "cm"))
	float BlurFocalDistance = 10.f;

	UPROPERTY(EditDefaultsOnly, Category = "Flash", meta = (ClampMin = "0"))
	float BlurFstop = 0.7f;
};
