// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "WDBombSite.generated.h"

class UBoxComponent;

/**
 * 공격 팀이 폭탄(AWDBomb)을 설치할 수 있는 구역. 레벨에 놓인 박스 볼륨이며, 모든 머신이 레벨과 함께
 * 로드하므로 복제하지 않는다.
 */
UCLASS()
class MULTIFPS_API AWDBombSite : public AActor
{
	GENERATED_BODY()

public:
	AWDBombSite();

	/** 플레이어에게 보이는 지점 이름 (A, B 등). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Bomb Site")
	FText SiteName;

	bool Contains(const FVector& Location) const;

	/** Location이 속한 지점. 없으면 null. */
	static AWDBombSite* FindAt(const UWorld* World, const FVector& Location);

	/** 레벨의 모든 지점. 이름순 고정 순서라 모든 머신에서 같다. */
	static TArray<AWDBombSite*> GetAll(const UWorld* World);

	/** 레벨에 지점이 하나라도 있는지. 없으면 폭탄도 없다. */
	static bool HasAny(const UWorld* World);

private:
	UPROPERTY(VisibleAnywhere, Category = "Bomb Site")
	TObjectPtr<UBoxComponent> Area;
};
