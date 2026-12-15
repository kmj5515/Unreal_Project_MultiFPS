// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "WDNavBlockArea.generated.h"

class UBoxComponent;
class UNavModifierComponent;

/**
 * 맵에 놓는 "봇 길 없음" 상자. 내비메시는 지나갈 수 있다는데 캐릭터 캡슐은 못 지나가는 좁은 틈(소품 · 벽 사이)을 막는다.
 * 보이지 않고 충돌도 없어 조명을 다시 굽지 않아도 된다. Tools/Map/check_nav_gaps.py가 찾아서 놓는다.
 */
UCLASS()
class MULTIFPS_API AWDNavBlockArea : public AActor
{
	GENERATED_BODY()

public:
	AWDNavBlockArea();

	virtual void OnConstruction(const FTransform& Transform) override;

	/** 막는 범위의 절반 크기(액터 위치가 가운데, 회전 따름). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Navigation", meta = (Units = "cm"))
	FVector Extent = FVector(50.f, 50.f, 100.f);

	UFUNCTION(BlueprintCallable, Category = "Navigation")
	void SetExtent(const FVector& NewExtent);

private:
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UNavModifierComponent> Modifier;

#if WITH_EDITORONLY_DATA
	/** 에디터에서만 보이는 범위 표시. 충돌 · 내비게이션에 안 들어가 Modifier는 FailsafeExtent로 범위를 정한다. */
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UBoxComponent> Preview;
#endif
};
