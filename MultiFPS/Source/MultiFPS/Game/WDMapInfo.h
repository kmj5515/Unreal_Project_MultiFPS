// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "WDMapInfo.generated.h"

class UTexture2D;

/** 레벨의 이름 붙은 구역 (폭탄 지점, 통로 등). 지도, 미니맵 아래, 콜아웃에 쓴다. */
USTRUCT(BlueprintType)
struct MULTIFPS_API FWDMapCallout
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Map")
	FText Name;

	/** 지면 평면에서 구역의 중심. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Map", meta = (Units = "cm"))
	FVector2D Center = FVector2D::ZeroVector;

	/** X축·Y축 방향 크기의 절반. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Map", meta = (Units = "cm"))
	FVector2D Extent = FVector2D(500.0);

	bool Contains(const FVector& Location) const;

	/** Location이 속한 Callouts 중 가장 작은 것. 어디에도 없으면 null. */
	static const FWDMapCallout* Find(TConstArrayView<FWDMapCallout> Callouts, const FVector& Location);
};

/**
 * 지도 화면에 레벨을 위에서 본 모습을 알려준다: 이 액터를 중심으로 한 변이 MapExtent인 정사각형의
 * 탑다운 이미지 (+X가 위, +Y가 오른쪽)와 구역 이름(Callouts). 레벨마다 하나, 항상 로드된다.
 * 없는 레벨은 스폰과 구역에 맞춘 단순한 지도를 쓴다.
 *
 * Tools/Map은 그레이박스 레벨의 이미지를 박스로 그린다: export_level.py, draw_map.py, place_map_info.py 순서.
 */
UCLASS(NotBlueprintable)
class MULTIFPS_API AWDMapInfo : public AActor
{
	GENERATED_BODY()

public:
	AWDMapInfo();

	/** 레벨의 지도 정보. 없으면 null. */
	static const AWDMapInfo* Find(const UWorld* World);

	/** 탑다운 이미지. +X가 위, +Y가 오른쪽. */
	UPROPERTY(EditInstanceOnly, Category = "Map")
	TSoftObjectPtr<UTexture2D> MapTexture;

	/** 이미지가 보여주는 영역의 가로·세로 길이. */
	UPROPERTY(EditInstanceOnly, Category = "Map", meta = (ClampMin = "100", Units = "cm"))
	float MapExtent = 806400.f;

	/** 레벨의 이름 붙은 구역. 겹치면 더 작은 쪽이 그 자리의 이름이 된다. */
	UPROPERTY(EditInstanceOnly, Category = "Map")
	TArray<FWDMapCallout> Callouts;
};
