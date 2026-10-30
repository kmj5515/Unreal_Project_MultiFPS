// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "WDLagCompensation.generated.h"

class AWDCharacter;

/**
 * 각 캐릭터 캡슐의 위치 기록(서버). 지금 서버 위치가 아니라 사수가 본 대로 대상에 대해 사격을 판정한다.
 *
 * 클라이언트는 서버가 약 왕복 1회 전에 보낸 상태를 보고 쏜다. 대상 상태가 오는 데 편도, 사격이 돌아오는 데 편도가 걸린다.
 * 그래서 서버는 사수의 핑만큼(MaxRewind로 제한) 되감고, 그때 캡슐 위에 있는 주장된 명중을 인정한다.
 * 팔다리와 캡슐 밖 몸통을 위해 HitTolerance만큼 여유를 둔다. 샘플은 초당 SampleRate번 찍고 되감을 수 있는 만큼 보관한다.
 *
 * 튜닝: wd.LagComp.MaxRewind, wd.LagComp.HitTolerance, wd.LagComp.TimeSlack, wd.LagComp.SampleRate.
 */
UCLASS()
class MULTIFPS_API UWDLagCompensation : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Deinitialize() override;

	/** 서버: AWDCharacter가 플레이에 들어가고 나올 때 호출한다. */
	void Register(AWDCharacter* Character);
	void Unregister(AWDCharacter* Character);

	/**
	 * 서버: PingSeconds의 사수가 본 Target 캡슐 위에 Point가 있는지(허용 오차 포함).
	 * 기록이 없는 대상은 현재 위치로 확인한다.
	 */
	bool IsPointOnTarget(const AWDCharacter* Target, const FVector& Point, float PingSeconds) const;

	/** PingSeconds 사수의 되감기 시간(상한 적용 후). */
	static float GetRewindTime(float PingSeconds);

private:
	struct FCapsuleSample
	{
		double Time = 0.0;
		FVector Center = FVector::ZeroVector;
		float Radius = 0.f;
		float HalfHeight = 0.f;
	};

	struct FHistory
	{
		TWeakObjectPtr<AWDCharacter> Character;
		/** 오래된 순. */
		TArray<FCapsuleSample> Samples;
	};

	/** 등록된 모든 캐릭터의 샘플을 추가하고, 되감을 수 없을 만큼 오래된 것은 버린다. */
	void RecordSamples();

	static FCapsuleSample SampleCharacter(const AWDCharacter& Character, double Time);
	/** Point에서 캡슐 바깥면까지의 거리. 안이면 0. */
	static float DistanceToCapsule(const FCapsuleSample& Sample, const FVector& Point);
	/** Time의 캡슐. 앞뒤 샘플 사이를 보간한다. */
	static FCapsuleSample Interpolate(const TArray<FCapsuleSample>& Samples, double Time);

	TArray<FHistory> Histories;
	FTimerHandle SampleTimer;
};
