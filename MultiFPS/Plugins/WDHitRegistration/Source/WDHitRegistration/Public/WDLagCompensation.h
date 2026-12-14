#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "WDLagCompensation.generated.h"

class APawn;
class UCapsuleComponent;
struct FHitResult;

/** 한 시각의 서 있는 캡슐(월드 좌표, cm). */
struct FWDCapsuleSample
{
	double Time = 0.0;
	FVector Center = FVector::ZeroVector;
	float Radius = 0.f;
	float HalfHeight = 0.f;
};

/**
 * 서버가 검사한 명중 주장(등록된 대상만) 집계. 지연 환경에서 인정 비율을 재고 허용 오차를 정할 때 쓴다.
 * 콘솔 wd.LagComp.Stats(출력) · wd.LagComp.Stats reset. 한 건씩은 LogWDHitReg Verbose.
 */
struct FWDLagCompStats
{
	int32 Checked = 0;
	int32 Accepted = 0;
	/** 되감지 않고 지금 서버 캡슐로만 봤다면 인정됐을 수. 지연 보상이 살린 몫과 비교용. */
	int32 AcceptedWithoutRewind = 0;
	double PingMsSum = 0.0;
};

/** 되감기 계산. 월드 없이 검증할 수 있게 서브시스템 밖에 둔다(Tests/WDLagCompensationTests.cpp). */
namespace WDLagCompensationMath
{
	/** Point에서 캡슐 바깥면까지의 거리. 안이면 0. 캡슐은 서 있다고 본다(캐릭터 캡슐은 기울지 않음). */
	WDHITREGISTRATION_API float DistanceToCapsule(const FWDCapsuleSample& Sample, const FVector& Point);

	/** DistanceToCapsule과 같되 안이면 음수(바깥면까지 거리). 명중이 캡슐에서 얼마나 벗어났는지 잴 때. */
	WDHITREGISTRATION_API float SignedDistanceToCapsule(const FWDCapsuleSample& Sample, const FVector& Point);

	/** Time의 캡슐. Samples는 오래된 순이고 비어 있지 않아야 한다. 범위 밖이면 가장 가까운 끝 샘플. */
	WDHITREGISTRATION_API FWDCapsuleSample Interpolate(TConstArrayView<FWDCapsuleSample> Samples, double Time);
}

/**
 * 서버: 등록된 액터 캡슐의 위치 기록. 지금 서버 위치가 아니라 사수가 본 대로 명중을 판정한다.
 *
 * 클라이언트는 약 왕복 1회 전의 서버 상태를 보고 쏜다(대상 상태가 오는 데 편도, 사격이 돌아오는 데 편도).
 * 그래서 사수의 핑만큼(MaxRewind로 제한) 되감고, 그때 캡슐 위에 있는 주장된 명중을 인정한다.
 * 팔다리와 캡슐 밖 몸통을 위해 HitTolerance만큼 여유를 둔다. 샘플은 매 프레임이 아니라 SampleRate 타이머로 찍는다.
 *
 * 튜닝: wd.LagComp.MaxRewind, wd.LagComp.HitTolerance, wd.LagComp.TimeSlack, wd.LagComp.SampleRate.
 */
UCLASS()
class WDHITREGISTRATION_API UWDLagCompensation : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Deinitialize() override;

	/**
	 * 서버: 판정 대상(보통 캐릭터)이 플레이에 들어가고 나올 때 호출한다.
	 * 루트가 캡슐이면 그것을, 아니면 첫 캡슐 컴포넌트를 기록한다. 캡슐이 없으면 등록하지 않는다.
	 */
	void Register(AActor* Actor);
	void Unregister(AActor* Actor);

	bool IsRegistered(const AActor* Actor) const;

	/**
	 * 서버: PingSeconds의 사수가 본 Target 위에 Point가 있었는지(허용 오차 포함).
	 * 등록된 대상은 기록된 캡슐로, 아닌 것(문, 설치물 등)은 되감지 않고 현재 경계와 대략 맞는지로 본다.
	 */
	bool IsPointOnTarget(const AActor* Target, const FVector& Point, float PingSeconds) const;

	/** 서버: 클라이언트가 보고한 Hit의 대상이 Shooter가 본 곳에 있었는지. 핑은 Shooter의 PlayerState에서 읽는다. */
	static bool IsHitWhereShooterSawIt(const APawn* Shooter, const FHitResult& Hit);

	/** PingSeconds 사수의 되감기 시간(상한 적용 후). */
	static float GetRewindTime(float PingSeconds);

	const FWDLagCompStats& GetStats() const { return Stats; }
	void ResetStats() { Stats = FWDLagCompStats(); }

private:
	/**
	 * 등록된 Target이면 Point에서 캡슐 바깥면까지 부호 있는 거리(cm, 안이면 음수)를 되감은 창 안 최솟값(OutRewound)과 지금 위치(OutNow)로.
	 * 등록되지 않았으면 false.
	 */
	bool GetDistances(const AActor* Target, const FVector& Point, float PingSeconds, float& OutRewound, float& OutNow) const;

	/** 판정 함수가 const · static이라 집계만 따로 바꾼다. */
	mutable FWDLagCompStats Stats;

	struct FHistory
	{
		TWeakObjectPtr<AActor> Actor;
		TWeakObjectPtr<const UCapsuleComponent> Capsule;
		/** 오래된 순. */
		TArray<FWDCapsuleSample> Samples;
	};

	/** 등록된 모든 대상의 샘플을 추가하고, 되감을 수 없을 만큼 오래된 것은 버린다. */
	void RecordSamples();

	static FWDCapsuleSample SampleCapsule(const UCapsuleComponent& Capsule, double Time);

	TArray<FHistory> Histories;
	FTimerHandle SampleTimer;
};
