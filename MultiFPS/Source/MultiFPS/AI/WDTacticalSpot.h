// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "WDTacticalSpot.generated.h"

class AWDBombSite;
class UArrowComponent;
class UBillboardComponent;

UENUM(BlueprintType)
enum class EWDTacticalSpotKind : uint8
{
	/** 수비가 설치 전에 지점을 지키는 자리. */
	Defend,
	/** 공격이 설치한 뒤 해체하러 오는 수비를 기다리는 자리. */
	PostPlant,
	/** 공격이 지점에 들어가기 전 모여 기다리는 자리. 화살표는 들어갈 입구. 없는 지점은 모였다 들어가지 않는다. */
	Stage,
};

/**
 * 봇이 설 자리를 레벨 디자이너가 찍어 두는 표시. 바닥에 놓고 화살표를 겨눌 쪽(적이 나올 입구)으로 돌린다.
 * 분대(UWDBotSquad)가 상황에 맞는 종류의 자리를 봇마다 하나씩 준다. 자리가 없거나 모자라면 분대가 내비메시에서
 * 자리를 찾는다(자동). 서버의 봇만 쓰므로 클라이언트에는 로드하지 않고 게임에서 보이지 않는다.
 */
UCLASS(HideCategories = (Rendering, Replication, Collision, Input, LOD, Cooking, HLOD, Physics, Networking, DataLayers, WorldPartition))
class MULTIFPS_API AWDTacticalSpot : public AActor
{
	GENERATED_BODY()

public:
	AWDTacticalSpot();

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tactical Spot")
	EWDTacticalSpotKind Kind = EWDTacticalSpotKind::Defend;

	/** 속한 폭탄 지점. 비우면 가장 가까운 지점. */
	UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category = "Tactical Spot")
	TObjectPtr<AWDBombSite> Site;

	/** 높을수록 먼저 쓴다. 같으면 라운드마다 무작위라 사람이 자리를 외우기 어렵다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tactical Spot", meta = (ClampMin = "0", ClampMax = "3"))
	int32 Priority = 1;

	AWDBombSite* GetSite() const;
	/** 화살표가 가리키는 바닥 높이의 점. 봇이 기다리며 겨눈다. */
	FVector GetWatchPoint() const;

	/** Site의 Kind 자리들. */
	static TArray<AWDTacticalSpot*> GetAll(const UWorld* World, EWDTacticalSpotKind InKind, const AWDBombSite* InSite);

#if WITH_EDITOR
	virtual void OnConstruction(const FTransform& Transform) override;
#endif

private:
#if WITH_EDITORONLY_DATA
	UPROPERTY()
	TObjectPtr<UArrowComponent> Arrow;

	UPROPERTY()
	TObjectPtr<UBillboardComponent> Sprite;
#endif
};
