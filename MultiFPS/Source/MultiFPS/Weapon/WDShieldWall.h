// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "WDShieldWall.generated.h"

class UMaterialInterface;
class UStaticMeshComponent;

/**
 * 요원이 세우는 벽(AWDShieldDevice). 수명이 다할 때까지 모든 이동과 총알(WDWeaponHits::ImpenetrableTag)을 막는다.
 * 폭을 Segments칸으로 나눌 수 있고, SegmentHealth가 있으면 칸마다 총에 맞아 따로 부서진다(누구 총이든).
 * 서버가 스폰해 복제하며, 다음 라운드에 정리된다. 설치 미리보기는 소유 클라이언트가 로컬로 스폰한다(SetPreview).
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

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void BeginPlay() override;
	virtual float TakeDamage(float DamageAmount, const FDamageEvent& DamageEvent, AController* EventInstigator, AActor* DamageCauser) override;

	/** 로컬 미리보기로 만든다: 충돌 없이 Material로만 보인다. */
	void SetPreview(UMaterialInterface* Material);

protected:
	/** 첫 칸. 나머지 칸은 같은 메시 · 재질로 OnConstruction에서 만든다. */
	UPROPERTY(VisibleAnywhere, Category = "Shield")
	TObjectPtr<UStaticMeshComponent> Mesh;

private:
	UFUNCTION()
	void OnRep_BrokenSegments();

	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> SegmentMeshes;

	/** 서버: 칸마다 남은 체력. */
	TArray<float> SegmentHealthLeft;

	/** 부서진 칸 비트. */
	UPROPERTY(ReplicatedUsing = OnRep_BrokenSegments)
	int32 BrokenSegments = 0;
};
