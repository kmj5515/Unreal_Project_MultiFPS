// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/NetSerialization.h"
#include "Subsystems/WorldSubsystem.h"
#include "WDShotEffects.generated.h"

class AWDCharacter;
class AWDTracer;
class AWDWeapon;

/** 어느 입력의 공격인지. 우클릭 공격은 무기의 AltAttack 스탯과 동작을 쓴다(칼 강공격). */
UENUM()
enum class EWDAttack : uint8
{
	Primary,
	Alt,
};

/** 다른 머신에서 재생하는 방아쇠 한 번: 탄이 나간 곳과 각 탄의 방향. */
USTRUCT()
struct FWDShot
{
	GENERATED_BODY()

	UPROPERTY()
	EWDAttack Attack = EWDAttack::Primary;

	/** 사수의 눈. */
	UPROPERTY()
	FVector_NetQuantize10 Origin;

	/** 탄마다 하나. 샷건은 여러 개, 투척은 없다. */
	UPROPERTY()
	TArray<FVector_NetQuantizeNormal> Directions;
};

/**
 * 사격 연출. 탄은 히트스캔이다. 사수의 머신이 발사 즉시 추적하고, 발사 어빌리티가 명중을 서버에 보낸다(UWDGameplayAbility_FireWeapon).
 * 여기서는 보여 주기만 한다. 다른 머신은 착탄 이펙트를 위해 각 탄을 사수와 같은 관통 추적(WDWeaponHits::TraceBullet)으로 다시 추적하고,
 * 모든 머신이 총구에서 탄이 멈춘 곳까지 예광을 무기의 TracerSpeed로 날린다. 서브시스템은 예광이 날아가는 동안만 틱한다.
 */
UCLASS()
class MULTIFPS_API UWDShotEffects : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Deinitialize() override;

	// FTickableGameObject. 예광이 날아가는 동안만 틱을 켠다
	virtual ETickableTickType GetTickableTickType() const override;
	virtual void Tick(float DeltaSeconds) override;
	virtual TStatId GetStatId() const override;

	/** Shooter가 다른 머신에서 쏜 사격: 뚫은 벽 · 착탄 이펙트와 예광을 위해 탄을 다시 추적한다. */
	void PlayShot(AWDCharacter* Shooter, AWDWeapon* Weapon, const FWDShot& Shot);

	/** Weapon의 총구에서 End까지의 예광. TracerMesh가 없는 무기나 데디케이티드 서버에서는 없다. */
	void SpawnTracer(AWDWeapon* Weapon, const FVector& End);

private:
	struct FTracerFlight
	{
		TWeakObjectPtr<AWDTracer> Tracer;
		FVector Start = FVector::ZeroVector;
		FVector Direction = FVector::ForwardVector;
		float Length = 0.f;
		float Flown = 0.f;
		float Speed = 0.f;
		/** Flown이 기준으로 하는 월드 시간. 이번 프레임에 스폰된 예광은 다음 프레임을 기다린다. */
		double Time = 0.0;
	};

	/** Flight를 DeltaSeconds만큼 진행한다. 끝에 닿았으면 false. */
	static bool StepTracer(FTracerFlight& Flight, float DeltaSeconds);

	void SetTicking(bool bTicking);

	TArray<FTracerFlight> Tracers;
};
