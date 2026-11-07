// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Weapon/WDFlashBurst.h"
#include "WDBombBlast.generated.h"

class UParticleSystem;
class USoundBase;

/**
 * 폭탄이 터질 때 각 머신이 따로 띄우는 연출(복제 안 함). 라운드 끝의 볼거리라 크게, 군용 폭약답게 불덩이 · 흙먼지 위주.
 *  - 빛: 주황 점광원이 순간 주변을 비추고(섬광탄 번쩍임과 같은 구조) 불덩이가 타는 동안 은은하게 일렁이며 남는다
 *  - 충격파: 투명한 공이 반경 너머까지 빠르게 퍼지며 뒤 풍경을 일그러뜨린다
 *  - 파티클: 불덩이 · 흙먼지와 파편 · 남는 연기(Effects 모두 같은 자리 같은 배율)
 *  - 소리: 폭발 녹음 위에 합성한 낮은 울림 · 파편 소리를 겹친다. 가까운 로컬 플레이어는 잠깐 귀가 먹먹하다
 * 화면 흔들림 · 물리 밀기는 폭탄(WDExplosion)이 한다.
 */
UCLASS(NotBlueprintable)
class MULTIFPS_API AWDBombBlast : public AWDFlashBurst
{
	GENERATED_BODY()

public:
	AWDBombBlast();

	/** 생성 직후. Radius는 폭탄 피해 반경(충격파 · 먹먹함 거리의 기준). */
	void Detonate(float Radius);

	virtual void Tick(float DeltaSeconds) override;

protected:
	virtual float GetLightEnvelope() const override;

	UPROPERTY(VisibleAnywhere, Category = "Blast")
	TObjectPtr<UStaticMeshComponent> Shockwave;

	UPROPERTY(EditDefaultsOnly, Category = "Blast")
	TArray<TObjectPtr<UParticleSystem>> Effects;

	UPROPERTY(EditDefaultsOnly, Category = "Blast", meta = (ClampMin = "0"))
	float EffectScale = 7.f;

	UPROPERTY(EditDefaultsOnly, Category = "Blast")
	TArray<TObjectPtr<USoundBase>> Sounds;

	/** 카메라를 보는 빛 판(예: M_FlashFlare). 비우면 없음. */
	UPROPERTY(EditDefaultsOnly, Category = "Blast")
	TObjectPtr<UMaterialInterface> FlareMaterial;

	/** Fade(0~1)를 매 프레임, 아래 세기들을 시작할 때 넣는다(재질은 생성자가 찾아 루트가 되므로 스크립트로 다시 못 만든다 — 세기는 여기서). */
	UPROPERTY(EditDefaultsOnly, Category = "Blast")
	TObjectPtr<UMaterialInterface> ShockwaveMaterial;

	/** 테두리 불투명도 · 흙빛 밝기 · 뒤 풍경을 미는 정도(화면 비율). */
	UPROPERTY(EditDefaultsOnly, Category = "Blast", meta = (ClampMin = "0", ClampMax = "1"))
	float ShockwaveOpacity = 0.5f;

	UPROPERTY(EditDefaultsOnly, Category = "Blast", meta = (ClampMin = "0"))
	float ShockwaveGlow = 2.f;

	UPROPERTY(EditDefaultsOnly, Category = "Blast", meta = (ClampMin = "0"))
	float ShockwaveDistortion = 0.1f;

	/** 피해 반경 대비 충격파가 퍼지는 반지름. */
	UPROPERTY(EditDefaultsOnly, Category = "Blast", meta = (ClampMin = "0"))
	float ShockwaveRadiusScale = 1.25f;

	UPROPERTY(EditDefaultsOnly, Category = "Blast", meta = (ClampMin = "0.05", Units = "s"))
	float ShockwaveTime = 0.45f;

	/** 번쩍임 뒤 불덩이가 타는 동안 남는 빛(최대 대비) · 그 빛이 1/e로 줄어드는 시간. */
	UPROPERTY(EditDefaultsOnly, Category = "Blast", meta = (ClampMin = "0", ClampMax = "1"))
	float GlowFraction = 0.2f;

	UPROPERTY(EditDefaultsOnly, Category = "Blast", meta = (ClampMin = "0.01", Units = "s"))
	float GlowTime = 0.7f;

	/** 피해 반경 대비 귀가 먹먹해지는 거리. 가까울수록 세고 길다. */
	UPROPERTY(EditDefaultsOnly, Category = "Blast", meta = (ClampMin = "0"))
	float DeafenRadiusScale = 2.5f;

	/** 바로 옆에서 먹먹한 시간. */
	UPROPERTY(EditDefaultsOnly, Category = "Blast", meta = (ClampMin = "0", Units = "s"))
	float DeafenTime = 3.f;

private:
	void DeafenLocalPlayers(float Radius) const;

	float ShockwaveRadius = 0.f;
	/** 불빛 일렁임(프레임마다 조금씩 바뀜). */
	float Flicker = 1.f;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> ShockwaveInstance;
};
