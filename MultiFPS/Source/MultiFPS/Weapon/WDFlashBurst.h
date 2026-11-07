// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "WDFlashBurst.generated.h"

class UMaterialInstanceDynamic;
class UMaterialInterface;
class UPointLightComponent;
class UStaticMeshComponent;

/**
 * 섬광탄이 터질 때 각 머신이 따로 띄우는 번쩍임(복제 안 함): 아주 센 점광원이 주변 벽 · 바닥을 순간 하얗게 비추고,
 * 카메라를 보는 빛 판(M_FlashFlare: 둥근 빛 + 가로 · 세로 빛줄기)이 함께 커졌다 사라진다. Lifetime 뒤 스스로 없어진다.
 * 폭탄 폭발(AWDBombBlast)이 색 · 크기 · 빛 봉투를 바꿔 물려받는다.
 */
UCLASS(NotBlueprintable)
class MULTIFPS_API AWDFlashBurst : public AActor
{
	GENERATED_BODY()

public:
	AWDFlashBurst();

	/** 생성 직후. Material이 없으면 빛 판 없이 빛만. */
	void Init(UMaterialInterface* FlareMaterial);

	virtual void Tick(float DeltaSeconds) override;

protected:
	UPROPERTY(VisibleAnywhere, Category = "Flash")
	TObjectPtr<UPointLightComponent> Light;

	UPROPERTY(VisibleAnywhere, Category = "Flash")
	TObjectPtr<UStaticMeshComponent> Flare;

	UPROPERTY(EditDefaultsOnly, Category = "Flash", meta = (ClampMin = "0", Units = "cd"))
	float PeakIntensity = 200000.f;

	UPROPERTY(EditDefaultsOnly, Category = "Flash", meta = (ClampMin = "0", Units = "cm"))
	float LightRadius = 2500.f;

	/** 빛이 1/e로 줄어드는 시간. */
	UPROPERTY(EditDefaultsOnly, Category = "Flash", meta = (ClampMin = "0.01", Units = "s"))
	float DecayTime = 0.1f;

	UPROPERTY(EditDefaultsOnly, Category = "Flash", meta = (ClampMin = "0", Units = "s"))
	float Lifetime = 0.5f;

	/** 빛 판 지름(다 커졌을 때). */
	UPROPERTY(EditDefaultsOnly, Category = "Flash", meta = (ClampMin = "0", Units = "cm"))
	float FlareSize = 320.f;

	/** 빛 판을 카메라 쪽으로 당기는 거리. 바닥에 떨어진 탄에서 판 아래쪽이 땅에 묻히는 것을 줄인다. */
	UPROPERTY(EditDefaultsOnly, Category = "Flash", meta = (ClampMin = "0", Units = "cm"))
	float FlareForward = 60.f;

	/** 빛 판 재질의 Tint · Intensity. */
	UPROPERTY(EditDefaultsOnly, Category = "Flash")
	FLinearColor FlareTint = FLinearColor(1.f, 0.96f, 0.88f);

	UPROPERTY(EditDefaultsOnly, Category = "Flash", meta = (ClampMin = "0"))
	float FlareIntensity = 8.f;

	/** 0~1. 아주 빠르게 올라 DecayTime으로 줄어든다. 빛 판은 이것을 쓴다. */
	float GetEnvelope() const;
	/** 점광원 세기 0~1. 기본은 GetEnvelope. */
	virtual float GetLightEnvelope() const { return GetEnvelope(); }

	/** 생긴 뒤 지난 초. */
	float Age = 0.f;

private:

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> FlareInstance;
};
