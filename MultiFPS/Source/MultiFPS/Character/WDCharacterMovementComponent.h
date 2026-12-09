// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "WDCharacterMovementComponent.generated.h"

class AWDSlowZone;

/**
 * 클라이언트 예측 걷기를 더한다: 소리 없이 느리게 움직인다. 걷기 요청은 저장된 이동마다(FLAG_Custom_0)
 * 실려서 서버가 클라이언트와 같은 속도로 재현하므로 보정되지 않는다.
 * 속도 부스트(StartSpeedBoost)는 그 능력이 양쪽에서 시작하며 이동 시간에 따라 끝나고,
 * 보정 후 재현이 처음과 같도록 저장된 이동마다 보관한다.
 * 아드레날린(AWDCharacter::StartSurge) 중, 연막 잠행(StartSmokeStealth) 중 자기 연막 안에서는 최고 속도가 빨라진다(끝 시각이 서버 시계로 복제되어 양쪽이 같게 판단).
 * 둔화 지역(AWDSlowZone) 안에서는 최고 속도와 점프가 줄어든다. 지역 끝 시각이 복제되므로 위치만으로 양쪽이 같게 판단한다.
 * 구매 시간에는 소유 클라이언트와 서버 모두 캐릭터를 자기 팀 스폰 구역(AWDGameState::GetSpawnArea) 안에 둔다.
 */
UCLASS()
class MULTIFPS_API UWDCharacterMovementComponent : public UCharacterMovementComponent
{
	GENERATED_BODY()

public:
	UWDCharacterMovementComponent();

	void SetWantsToSlowWalk(bool bInWantsToSlowWalk) { bWantsToSlowWalk = bInWantsToSlowWalk; }
	bool WantsToSlowWalk() const { return bWantsToSlowWalk; }

	/** 걷기 요청 중이고 서 있고 지상일 때 true. 걷기는 발소리가 없다. */
	UFUNCTION(BlueprintPure, Category = "Movement|Slow Walk")
	bool IsSlowWalking() const;

	/** Duration만큼의 이동 시간 동안 최고 속도에 Scale을 곱한다. 소유 클라이언트와 서버 모두. */
	void StartSpeedBoost(float Scale, float Duration);
	bool IsSpeedBoosted() const { return SpeedBoostTimeLeft > 0.f; }

	/** 지금 서 있는 곳에서 이 캐릭터를 느리게 하는 둔화 지역. 없으면 null. */
	const AWDSlowZone* GetSlowZone() const;

	/** 설치 · 해체로 제자리에 묶여 있으면 0. */
	virtual float GetMaxSpeed() const override;
	virtual bool CanAttemptJump() const override;
	virtual bool DoJump(bool bReplayingMoves, float DeltaTime) override;
	virtual void UpdateFromCompressedFlags(uint8 Flags) override;
	virtual FNetworkPredictionData_Client* GetPredictionData_Client() const override;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Movement|Slow Walk", meta = (ClampMin = "0", Units = "cm/s"))
	float MaxSlowWalkSpeed = 300.f;

protected:
	virtual void OnMovementUpdated(float DeltaSeconds, const FVector& OldLocation, const FVector& OldVelocity) override;
	/** 설치 · 해체 중엔 무릎을 꿇는다(앉기). 플레이어의 앉기 입력은 건드리지 않아 끝나면 그 입력대로 돌아간다. */
	virtual void UpdateCharacterStateBeforeMovement(float DeltaSeconds) override;

	/** 캐릭터가 제자리에 묶여 있다(AWDCharacter::IsHeldInPlace). */
	bool IsHeldInPlace() const;

	/** 구매 시간: 캐릭터를 스폰 구역 안으로 되돌리고 더 나가지 못하게 한다. */
	void KeepInSpawnArea();

	bool bWantsToSlowWalk = false;

	float SpeedBoostScale = 1.f;
	float SpeedBoostTimeLeft = 0.f;

	friend class FWDSavedMove;
};
