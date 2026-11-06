// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "WDFirstPersonMotion.generated.h"

/** 1인칭 리그 자세 하나. 리그 기본 자리에 더하며, 회전은 UWDFirstPersonAnimComponent::RotationPivot을 중심으로 돈다. */
USTRUCT(BlueprintType)
struct FWDMotionKey
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Motion", meta = (ClampMin = "0", Units = "s"))
	float Time = 0.f;

	/** X 앞, Y 오른쪽, Z 위. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Motion", meta = (Units = "cm"))
	FVector Offset = FVector::ZeroVector;

	/** 키 사이를 각도 그대로 보간하므로 360을 넘겨 한 바퀴 돌릴 수 있다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Motion")
	FRotator Rotation = FRotator::ZeroRotator;
};

/**
 * 애니메이션 에셋 없이 키 몇 개로 만드는 1인칭 동작(꺼내기 · 베기 · 살펴보기). 키는 시간 순이고 사이는 부드러운 곡선으로 잇는다.
 * 첫 키 전은 첫 키, 마지막 키 뒤는 끝난 것이므로 기본 자세로 돌아오려면 마지막 키를 0으로(또는 360도 돈 자세로) 둔다.
 */
USTRUCT(BlueprintType)
struct MULTIFPS_API FWDFirstPersonMotion
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Motion")
	TArray<FWDMotionKey> Keys;

	/**
	 * 키 회전의 중심(1인칭 리그 공간 cm, X 앞 · Y 오른쪽 · Z 위). 0이면 쥔 손 근처(RotationPivot)라 무기만 돈다.
	 * 휘두르기는 어깨 근처로 두어 팔째 돌게 한다(손 중심으로 크게 돌리면 어깨 · 소매가 화면을 쓸고 지나감).
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Motion", meta = (Units = "cm"))
	FVector Pivot = FVector::ZeroVector;

	bool IsEmpty() const { return Keys.IsEmpty(); }
	float GetLength() const { return Keys.IsEmpty() ? 0.f : Keys.Last().Time; }

	/** Time초의 자세. */
	void Evaluate(float Time, FVector& OutOffset, FRotator& OutRotation) const;

	/** 코드에서 기본값을 만들 때. */
	FWDFirstPersonMotion& Add(float Time, const FVector& Offset, const FRotator& Rotation)
	{
		FWDMotionKey& Key = Keys.AddDefaulted_GetRef();
		Key.Time = Time;
		Key.Offset = Offset;
		Key.Rotation = Rotation;
		return *this;
	}
};
