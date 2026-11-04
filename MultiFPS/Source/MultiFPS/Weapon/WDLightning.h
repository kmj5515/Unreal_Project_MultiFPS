// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "WDLightning.generated.h"

class UInstancedStaticMeshComponent;
class UMaterialInstanceDynamic;
class UPointLightComponent;

/**
 * 빛나는 선 연출. 선(Paths)을 원기둥 조각으로 그리고 FlickerInterval마다 다시 꺾어 지직거리게 하며(Jitter 0이면 곧은 선),
 * Lifetime 동안 밝기가 줄다가 사라진다. 머신마다 따로 만드는 표시 전용 액터(복제 안 함)라 모양은 머신마다 다르다.
 */
UCLASS()
class MULTIFPS_API AWDLightningBolt : public AActor
{
	GENERATED_BODY()

public:
	AWDLightningBolt();

	/** 표시 전용으로 Location에 만든다. 데디케이티드 서버에서는 null. 만든 뒤 AddPath로 선을 넣는다. */
	static AWDLightningBolt* SpawnLocal(UWorld* World, TSubclassOf<AWDLightningBolt> Class, const FVector& Location, float InLifetime);

	/** 세계 좌표 점들을 잇는 선 하나. 점 사이는 SegmentLength마다 꺾인다. */
	void AddPath(TConstArrayView<FVector> Points);
	void AddLine(const FVector& Start, const FVector& End) { AddPath({ Start, End }); }
	void ClearPaths() { Paths.Reset(); }

	virtual void Tick(float DeltaSeconds) override;

	/** SpawnLocal에 0보다 큰 수명을 주면 그 값으로 바뀐다. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Lightning", meta = (ClampMin = "0", Units = "s"))
	float Lifetime = 0.25f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Lightning", meta = (ClampMin = "0.01", Units = "s"))
	float FlickerInterval = 0.05f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Lightning", meta = (ClampMin = "1", Units = "cm"))
	float SegmentLength = 40.f;

	/** 꺾인 점이 직선에서 벗어나는 최대 거리. 조각 길이에 비례해 줄어든다. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Lightning", meta = (ClampMin = "0", Units = "cm"))
	float Jitter = 18.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Lightning", meta = (ClampMin = "0.1", Units = "cm"))
	float Thickness = 2.5f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Lightning")
	FLinearColor Color = FLinearColor(0.35f, 0.7f, 1.f);

	/** 재질의 Intensity 파라미터 처음 값. 끝으로 갈수록 0에 가까워진다. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Lightning", meta = (ClampMin = "0"))
	float GlowIntensity = 40.f;

	/** 0이면 빛 없음. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Lightning", meta = (ClampMin = "0", Units = "cd"))
	float LightIntensity = 0.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Lightning", meta = (ClampMin = "0", Units = "cm"))
	float LightRadius = 800.f;

protected:
	virtual void BeginPlay() override;

	UPROPERTY(VisibleAnywhere, Category = "Lightning")
	TObjectPtr<UInstancedStaticMeshComponent> Bolts;

	UPROPERTY(VisibleAnywhere, Category = "Lightning")
	TObjectPtr<UPointLightComponent> Light;

private:
	void Rebuild();

	TArray<TArray<FVector>> Paths;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> Material;

	float Age = 0.f;
	float SinceFlicker = 0.f;
};
