// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "WDTracer.generated.h"

class UStaticMesh;
class UStaticMeshComponent;

/**
 * 총구에서 탄이 멈춘 곳까지의 빛나는 줄기. UWDShotEffects가 날리고 끝에서 제거한다.
 * 메시는 X축을 따라 누워 있다.
 *
 * 머신마다 로컬이며 복제하지 않는다.
 */
UCLASS(NotBlueprintable)
class MULTIFPS_API AWDTracer : public AActor
{
	GENERATED_BODY()

public:
	AWDTracer();

	void SetMesh(UStaticMesh* InMesh);

	/** 줄기의 머리를 Head에 두고 Direction 반대로 꼬리를 늘인다. 자기 길이만큼 날기 전까지는 숨긴다. */
	void PlaceHead(const FVector& Head, const FVector& Direction, float Flown);

protected:
	UPROPERTY(VisibleAnywhere, Category = "Tracer")
	TObjectPtr<UStaticMeshComponent> Mesh;

private:
	float HalfLength = 0.f;
};
