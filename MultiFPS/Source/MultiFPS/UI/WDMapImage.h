// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Game/WDMapInfo.h"
#include "Styling/SlateBrush.h"
#include "WDMapImage.generated.h"

class UTexture2D;

/**
 * 위에서 본 레벨. 지도 화면과 미니맵이 그리는 대로: 레벨 AWDMapInfo의 이미지와 그것이 덮는 월드의 정사각 영역,
 * 없으면 스폰과 구역 주위의 단색 영역. +X가 위, +Y가 오른쪽.
 */
USTRUCT()
struct MULTIFPS_API FWDMapImage
{
	GENERATED_BODY()

	/** 레벨의 맵 정보를 읽거나, 없으면 단색 영역을 스폰과 구역에 맞춘다. */
	void Init(const UWorld* World);

	/** Location이 이미지에서 놓이는 위치: 왼쪽과 위에서 0~1. */
	FVector2D ToImage(const FVector& Location) const;
	/** ToImage의 반대: 이미지 위치(0~1)의 월드 XY. */
	FVector2D FromImage(const FVector2D& ImagePosition) const;

	/** 레벨에 이미지가 없으면 null. */
	UPROPERTY(Transient)
	TObjectPtr<UTexture2D> Texture;

	FSlateBrush Brush;

	/** 이미지가 보여주는 월드 영역: 중심과 한 변 길이. */
	FVector2D Center = FVector2D::ZeroVector;
	double Extent = 100000.0;

	/** 레벨의 이름 붙은 구역(AWDMapInfo::Callouts). */
	TArray<FWDMapCallout> Callouts;
};
