// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Weapon/WDProjectile.h"
#include "WDSmokeProjectile.generated.h"

class APlayerState;
class UNiagaraComponent;

/**
 * 연막탄. 퓨즈가 다하면 그 자리에 놓여 CloudDuration 동안 연기를 뿜는다. 구름은 CloudRadius까지 커졌다가
 * CloudFadeTime에 걸쳐 옅어진다. 봇은 이를 통과해 볼 수 없다(UWDSmokeSubsystem).
 * 시작 시각이 복제되므로 나중에 범위에 들어온 플레이어도 현재 상태의 구름을 본다.
 */
UCLASS()
class MULTIFPS_API AWDSmokeProjectile : public AWDProjectile
{
	GENERATED_BODY()

public:
	AWDSmokeProjectile();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	/** 지금 구름의 반경(모든 머신): 커짐, 최대, 옅어짐 순이며 전후는 0. */
	float GetCloudRadius() const;

	FVector GetCloudCentre() const;

	/** 던지거나 깐 플레이어(Instigator의 PlayerState). 모든 머신. */
	APlayerState* GetSourcePlayer() const { return SourcePlayer; }

	/** 서버: 날아가지 않고 지금 자리에 바로 구름을 편다. 지도에서 고른 곳에 까는 연막(AWDFogOrbDevice). */
	void PlaceCloud();

	/** 연기를 뿜는 시간. 옅어지는 시간 포함. */
	UPROPERTY(EditDefaultsOnly, Category = "Projectile|Smoke", meta = (ClampMin = "1", Units = "s"))
	float CloudDuration = 25.f;

	/** 구름이 가득 찼을 때 봇의 시야를 막는 반경. SmokeEmitter의 모양에 맞출 것. */
	UPROPERTY(EditDefaultsOnly, Category = "Projectile|Smoke", meta = (ClampMin = "0", Units = "cm"))
	float CloudRadius = 500.f;

	/** 연기는 바닥에 깔리므로 구름 중심은 수류탄보다 이만큼 위에 있다. */
	UPROPERTY(EditDefaultsOnly, Category = "Projectile|Smoke", meta = (Units = "cm"))
	float CloudHeight = 150.f;

	/** 0에서 CloudRadius까지 커지는 시간. */
	UPROPERTY(EditDefaultsOnly, Category = "Projectile|Smoke", meta = (ClampMin = "0", Units = "s"))
	float CloudGrowTime = 3.f;

	/** CloudDuration의 마지막 구간. 이 동안 이미터가 멈추고 구름이 줄어든다. */
	UPROPERTY(EditDefaultsOnly, Category = "Projectile|Smoke", meta = (ClampMin = "0", Units = "s"))
	float CloudFadeTime = 5.f;

	/** 지도에서 깐 연막(PlaceCloud)만: 하늘에서 떨어지는 소리. 터지는 소리(DetonationSound)는 PlacedSoundLead 뒤에 낸다. */
	UPROPERTY(EditDefaultsOnly, Category = "Projectile|Smoke")
	TObjectPtr<USoundBase> PlacedSound;

	/** PlacedSound가 시작해서 땅에 닿는 순간까지. 이때 터지는 소리를 낸다. */
	UPROPERTY(EditDefaultsOnly, Category = "Projectile|Smoke", meta = (ClampMin = "0", Units = "s"))
	float PlacedSoundLead = 0.6f;

	/** 연막이 걷히기 시작할 때(뿜기를 멈출 때) 그 자리에서. */
	UPROPERTY(EditDefaultsOnly, Category = "Projectile|Smoke")
	TObjectPtr<USoundBase> DissipateSound;

protected:
	virtual void BeginPlay() override;
	virtual void Detonate() override;

	/** 연기. 터지기 전에는 꺼 둔다. 수류탄과 함께 회전하지 않아 연기가 곧게 오른다. 시스템은 블루프린트에서 정한다. */
	UPROPERTY(VisibleAnywhere, Category = "Projectile")
	TObjectPtr<UNiagaraComponent> SmokeEmitter;

private:
	/** 모든 머신: SmokeStartTime부터 구름을 시작한다. */
	void StartSmoke();

	/** 모든 머신, 끝나기 CloudFadeTime 전: 새 연기 생성을 멈춘다. */
	void StopEmitting();

	UFUNCTION()
	void OnRep_SmokeStartTime();

	/** 구름이 지속된 초(서버 시계 기준). 시작 전에는 음수. */
	double GetCloudAge() const;

	/** 연기가 시작된 서버 시계. 시작 전에는 음수. */
	UPROPERTY(ReplicatedUsing = OnRep_SmokeStartTime)
	double SmokeStartTime = -1.0;

	UPROPERTY(Replicated)
	TObjectPtr<APlayerState> SourcePlayer;

	/** PlaceCloud로 깔았다(던진 것이 아님). 처음 복제에만 실려 SmokeStartTime과 같이 도착한다. */
	UPROPERTY(Replicated)
	bool bPlaced = false;

	FTimerHandle PopSoundTimer;

	FTimerHandle StopEmittingTimer;
};
