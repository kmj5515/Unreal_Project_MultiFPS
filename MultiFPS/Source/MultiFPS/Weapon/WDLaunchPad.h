// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "WDLaunchPad.generated.h"

class AWDCharacter;
class AWDLightningBolt;
class UBoxComponent;
class UMaterialInstanceDynamic;
class UStaticMeshComponent;

/**
 * 바닥 발판. 올라선 사람(아군 · 적 모두)을 위로 LaunchSpeed만큼 튕긴다. 서버와 그 캐릭터의 소유 클라이언트가
 * 각자 겹침을 보고 튕겨 돌진(AWDDashDevice)처럼 예측이 맞는다. Lifetime 뒤 · 다음 라운드에 사라진다.
 */
UCLASS()
class MULTIFPS_API AWDLaunchPad : public AActor
{
	GENERATED_BODY()

public:
	AWDLaunchPad();

	/** 서버. 0 이하면 기본 수명. */
	void SetLifetime(float Seconds);

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Launch Pad", meta = (ClampMin = "0", Units = "cm/s"))
	float LaunchSpeed = 1000.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Launch Pad", meta = (ClampMin = "1", Units = "cm"))
	float Radius = 70.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Launch Pad", meta = (ClampMin = "0", Units = "s"))
	float Lifetime = 15.f;

	/** 같은 사람을 다시 튕기기까지. 떨어져 다시 밟으면 또 튕긴다. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Launch Pad", meta = (ClampMin = "0", Units = "s"))
	float ReuseDelay = 0.5f;

	/** 발판 위 잔 번개 간격. */
	UPROPERTY(EditDefaultsOnly, Category = "Launch Pad|Effects", meta = (ClampMin = "0.05", Units = "s"))
	float SparkInterval = 0.35f;

	UPROPERTY(EditDefaultsOnly, Category = "Launch Pad|Effects")
	TSubclassOf<AWDLightningBolt> SparkClass;

	/** 튕길 때 위로 솟는 번개. */
	UPROPERTY(EditDefaultsOnly, Category = "Launch Pad|Effects")
	TSubclassOf<AWDLightningBolt> LaunchBoltClass;

protected:
	virtual void PostInitializeComponents() override;
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	UPROPERTY(VisibleAnywhere, Category = "Launch Pad")
	TObjectPtr<UBoxComponent> Trigger;

	UPROPERTY(VisibleAnywhere, Category = "Launch Pad")
	TObjectPtr<UStaticMeshComponent> Plate;

private:
	UFUNCTION()
	void OnTriggerOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor, UPrimitiveComponent* OtherComp, int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult);

	void Spark();

	TMap<TWeakObjectPtr<AWDCharacter>, double> LastLaunchTimes;
	FTimerHandle SparkTimer;
};
