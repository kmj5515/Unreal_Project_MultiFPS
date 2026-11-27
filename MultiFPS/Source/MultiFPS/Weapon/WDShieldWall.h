// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "WDShieldWall.generated.h"

class UMaterialInterface;
class UParticleSystem;
class USoundBase;
class UStaticMesh;
class UStaticMeshComponent;

/**
 * 요원이 세우는 벽(AWDShieldDevice). 수명이 다할 때까지 모든 이동과 총알(WDPenetration::ImpenetrableTag)을 막는다.
 * 폭을 Segments칸으로 나눌 수 있고, SegmentHealth가 있으면 칸마다 총에 맞아 따로 부서진다(누구 총이든).
 * 서버가 스폰해 복제하며, 다음 라운드에 정리된다. 설치 미리보기는 소유 클라이언트가 로컬로 스폰한다(SetPreview).
 * RiseTime 동안 바닥에서 솟고 수명 마지막 SinkTime 동안 가라앉는다(충돌도 함께). 서버 시간 기준이라 머신마다 같다.
 * 칸이 맞은 정도(0~1)는 칸 메시 · 조각의 커스텀 프리미티브 데이터 0번으로 재질에 넘긴다(금 가는 표시).
 */
UCLASS()
class MULTIFPS_API AWDShieldWall : public AActor
{
	GENERATED_BODY()

public:
	AWDShieldWall();

	/** 액터 앞 방향 두께, 폭, 높이. 액터 위치(바닥)에 선다. */
	UPROPERTY(EditDefaultsOnly, Category = "Shield", meta = (Units = "cm"))
	FVector Size = FVector(20.f, 300.f, 200.f);

	/** 폭을 나눈 칸 수. 최대 32. */
	UPROPERTY(EditDefaultsOnly, Category = "Shield", meta = (ClampMin = "1", ClampMax = "32"))
	int32 Segments = 1;

	/** 칸마다 체력. 0이면 부서지지 않는다. */
	UPROPERTY(EditDefaultsOnly, Category = "Shield", meta = (ClampMin = "0"))
	float SegmentHealth = 0.f;

	UPROPERTY(EditDefaultsOnly, Category = "Shield", meta = (ClampMin = "0", Units = "s"))
	float RiseTime = 0.5f;

	UPROPERTY(EditDefaultsOnly, Category = "Shield", meta = (ClampMin = "0", Units = "s"))
	float SinkTime = 1.f;

	/**
	 * 칸 위 가장자리와 밑동에 박는 장식 조각(충돌 없음, 칸 재질). 원점이 밑동이고 +Z로 100cm 솟은 메시.
	 * 배치는 칸 번호와 벽 위치로 정해 머신마다 같다. 없으면 장식 없음.
	 */
	UPROPERTY(EditDefaultsOnly, Category = "Shield|Look")
	TObjectPtr<UStaticMesh> ShardMesh;

	/** 칸마다 위 가장자리 조각 수. */
	UPROPERTY(EditDefaultsOnly, Category = "Shield|Look", meta = (ClampMin = "0", ClampMax = "8"))
	int32 TopShards = 3;

	/** 칸마다 밑동 조각 수. 앞뒤 면에 번갈아 바깥으로 기운다. */
	UPROPERTY(EditDefaultsOnly, Category = "Shield|Look", meta = (ClampMin = "0", ClampMax = "8"))
	int32 BaseShards = 2;

	UPROPERTY(EditDefaultsOnly, Category = "Shield|Look", meta = (Units = "cm"))
	FVector2D TopShardHeight = FVector2D(40.f, 110.f);

	UPROPERTY(EditDefaultsOnly, Category = "Shield|Look", meta = (Units = "cm"))
	FVector2D BaseShardHeight = FVector2D(30.f, 70.f);

	/** 조각 굵기 배율(메시 기준). */
	UPROPERTY(EditDefaultsOnly, Category = "Shield|Look")
	FVector2D ShardThickness = FVector2D(0.6f, 1.2f);

	/**
	 * 있으면 칸마다 이 메시를 칸 상자에 맞춰 늘려 보이고 충돌 상자는 숨긴다(충돌 · 판정 · 솟기는 상자 그대로).
	 * 재질은 칸 재질(Mesh의 재질)을 쓰고 맞은 정도를 같이 받는다.
	 */
	UPROPERTY(EditDefaultsOnly, Category = "Shield|Look")
	TObjectPtr<UStaticMesh> SegmentLookMesh;

	/**
	 * 있으면 칸마다 앞뒤 밑동에 이 메시를 제 재질 그대로 눕힌다(예: 모래주머니 줄). 가장 긴 수평 축이 벽 폭을 따르고
	 * 길이가 칸 폭이 되게 비율을 지켜 줄인다. 충돌 없음, 솟지 않고 처음부터 놓인다. 칸이 부서지면 같이 사라진다.
	 */
	UPROPERTY(EditDefaultsOnly, Category = "Shield|Look")
	TObjectPtr<UStaticMesh> BaseDressingMesh;

	/** 칸이 부서질 때 칸 가운데에 낸다. 크기는 칸 크기(미터)에 비례. */
	UPROPERTY(EditDefaultsOnly, Category = "Shield|Look")
	TObjectPtr<UParticleSystem> BreakEffect;

	UPROPERTY(EditDefaultsOnly, Category = "Shield|Look")
	TObjectPtr<USoundBase> BreakSound;

	/** 솟아오를 때 벽 가운데에서. 이미 서 있는 벽을 늦게 받은 머신은 내지 않는다. */
	UPROPERTY(EditDefaultsOnly, Category = "Shield|Look")
	TObjectPtr<USoundBase> RiseSound;

	/** 서버: 지금부터 Lifetime 뒤 사라진다. 마지막 SinkTime 동안 가라앉는다. */
	void SetLifetime(float Lifetime);

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual float TakeDamage(float DamageAmount, const FDamageEvent& DamageEvent, AController* EventInstigator, AActor* DamageCauser) override;

	/** 로컬 미리보기로 만든다: 충돌 없이 Material로만 보인다. */
	void SetPreview(UMaterialInterface* Material);

	/** 칸 메시들. 부서진 칸은 충돌이 꺼져 있다. 폭발이 칸마다 점 피해(TakeDamage)를 줄 때 쓴다. */
	const TArray<TObjectPtr<UStaticMeshComponent>>& GetSegmentMeshes() const { return SegmentMeshes; }

protected:
	/** 첫 칸. 나머지 칸은 같은 메시 · 재질로 OnConstruction에서 만든다. */
	UPROPERTY(VisibleAnywhere, Category = "Shield")
	TObjectPtr<UStaticMeshComponent> Mesh;

private:
	UFUNCTION()
	void OnRep_BrokenSegments();

	UFUNCTION()
	void OnRep_EndTime();

	UFUNCTION()
	void OnRep_SegmentDamage();

	/** 칸마다 장식 조각을 만든다(OnConstruction). */
	void BuildShards();
	/** 칸마다 보이는 메시와 밑동 장식을 만든다(OnConstruction). */
	void BuildSegmentLooks();
	/** 칸 Index가 보이는 부품들(상자 또는 보이는 메시, 장식 조각, 밑동 장식). */
	void ForEachSegmentPart(int32 Index, TFunctionRef<void(UStaticMeshComponent&)> Visit) const;
	/** Segment 칸과 그 조각들의 재질 데이터 0번(맞은 정도). */
	void SetSegmentDamageParameter(int32 Segment, float Damage);

	/** 지금 높이 비율(0~1): 솟는 중 · 서 있음 · 가라앉는 중. */
	float GetHeightAlpha() const;
	void ApplyHeight(float Alpha);
	/** 움직이는 동안만 틱한다. 다 섰으면 끄고 가라앉기 시작에 다시 켠다. */
	void UpdateMotion();
	double GetServerTime() const;

	/** 서버 월드 시간(초). 솟기 시작. */
	UPROPERTY(Replicated)
	double StartTime = 0.0;

	/** 서버 월드 시간(초). 사라지는 때, 0이면 없음. */
	UPROPERTY(ReplicatedUsing = OnRep_EndTime)
	double EndTime = 0.0;

	FTimerHandle SinkTimer;
	bool bPreview = false;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> SegmentMeshes;

	/** 서버: 칸마다 남은 체력. */
	TArray<float> SegmentHealthLeft;

	/** 부서진 칸 비트. */
	UPROPERTY(ReplicatedUsing = OnRep_BrokenSegments)
	int32 BrokenSegments = 0;

	/** 효과를 이미 낸 부서진 칸 비트. 늦게 들어온 클라이언트는 이미 부서진 칸에 효과를 내지 않는다. */
	int32 ShownBrokenSegments = 0;
	bool bShowBreakEffects = false;

	/** 칸마다 맞은 정도, 0~255 = 0~1. */
	UPROPERTY(ReplicatedUsing = OnRep_SegmentDamage)
	TArray<uint8> SegmentDamage;

	struct FShard
	{
		int32 Segment = 0;
		bool bTop = false;
		/** 다 섰을 때 루트 공간 위치. */
		FVector Location = FVector::ZeroVector;
		FVector Scale = FVector::OneVector;
	};
	TArray<FShard> Shards;

	/** Shards와 같은 순서. */
	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> ShardMeshes;

	/** 칸마다 하나(SegmentLookMesh가 있을 때). */
	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> LookMeshes;

	/** 칸마다 앞 · 뒤 둘(BaseDressingMesh가 있을 때). */
	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> BaseDressings;
};
