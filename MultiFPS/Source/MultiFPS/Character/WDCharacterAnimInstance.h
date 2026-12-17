// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimInstanceProxy.h"
#include "Character/WDBombAction.h"
#include "WDCharacterAnimInstance.generated.h"

class UAnimSequence;
class UWDCharacterAnimInstance;
class UWDThirdPersonAnimSet;
struct FWDDirectionalClips;

/** 든 무기의 자세. 매 프레임 무기에서 복사한다. */
struct FWDThirdPersonHold
{
	bool bHasWeapon = false;
	bool bTwoHanded = false;
	/** 발 기준 무기 쥐는 위치: 전방, 오른쪽, 위. */
	FVector Location = FVector::ZeroVector;
	/** 왼손이 쥐는 곳 · 방향. 그립 공간(AWDWeapon::GetLeftHandGrip). */
	FTransform LeftHandGrip = FTransform::Identity;
	/** AWDWeapon::LeftHandRollLimit(도) */
	float LeftHandRoll = 0.f;
	/** 왼손이 긴 무기에 닿도록 상체가 오른쪽으로 이만큼 돈다. */
	float TorsoYaw = 0.f;
	/** 무기가 마지막으로 발사 · 재장전한 뒤의 초. 없으면 큰 값. */
	float TimeSinceFire = BIG_NUMBER;
	/** 마지막 공격이 우클릭(칼 강공격)이었다. */
	bool bAltFire = false;
	float TimeSinceReload = BIG_NUMBER;
	float TimeSinceEquip = BIG_NUMBER;
	float ReloadTime = 1.f;

	/** 무기의 클립. 없으면 Location과 TorsoYaw로 쥐는 자세를 잡는다. */
	const UWDThirdPersonAnimSet* AnimSet = nullptr;
	// 게임 스레드에서 AnimSet의 클립으로 계산한 값
	float WalkSpeed = 0.f;
	float RunSpeed = 0.f;
	float WalkCycleLength = 0.f;
	float RunCycleLength = 0.f;
	float CrouchCycleLength = 0.f;
	/** 조준 기준 전방, 오른쪽, 위. */
	FVector HoldOffset = FVector::ZeroVector;
};

/** UWDCharacterAnimInstance의 워커 스레드 쪽. 이동 클립을 섞고 몸을 절차적으로 포즈한다. */
struct FWDCharacterAnimInstanceProxy : public FAnimInstanceProxy
{
	FWDCharacterAnimInstanceProxy() = default;
	explicit FWDCharacterAnimInstanceProxy(UAnimInstance* Instance) : FAnimInstanceProxy(Instance) {}

	virtual void PreUpdate(UAnimInstance* InAnimInstance, float DeltaSeconds) override;
	virtual void Update(float DeltaSeconds) override;
	virtual bool Evaluate(FPoseContext& Output) override;

private:
	/** 걷기 클립과 낙하 루프를 루트를 원점에 둔 채 Output에 넣는다. */
	void EvaluateLocomotion(FPoseContext& Output) const;
	/** 웅크림, 몸통 회전, 조준 피치, 무기에 얹은 손. 컴포넌트 공간. */
	void ApplyProceduralPose(FPoseContext& Output) const;
	/** 웅크림만큼 엉덩이를 낮추고 발이 제자리에 있도록 다리를 굽힌다. 엉덩이가 내려간 거리를 반환한다. */
	float CrouchLegs(FCSPose<FCompactPose>& Pose) const;
	/** 가슴을 다리에서 시점 쪽으로 돌리고 조준에 맞춰 가슴과 머리의 피치를 준다. */
	void TurnSpine(FCSPose<FCompactPose>& Pose) const;
	/** 엉덩이를 CrouchDrop만큼 내린 상태에서 무기를 시점 방향으로 들고 손을 얹는다. */
	void PlaceHandsOnWeapon(FCSPose<FCompactPose>& Pose, float CrouchDrop) const;

	/** 무기의 걷기 · 웅크림 · 낙하 클립을 속도와 방향으로 섞는다. */
	void EvaluateArmedLocomotion(FPoseContext& Output) const;
	/** 네 클립을 이동 방향으로 섞으며, 모두 걸음 위상 Phase 지점을 재생한다. */
	void SampleDirectional(const FWDDirectionalClips& Clips, float Phase, FPoseContext& Output) const;
	/** 조준 · 장착 · 재장전 · 발사를 상체에 적용한다. 동작이 손을 차지한 정도를 반환한다. */
	float ApplyArmedActions(FPoseContext& Output) const;
	/** 조준 피치, 시점 방향으로 돌린 무기, 그 위의 왼손. ActionAlpha가 손을 차지하는 만큼 줄어든다. */
	void ApplyArmedPose(FPoseContext& Output, float ActionAlpha) const;
	/** 맞은 직후 상체와 머리를 탄이 날아간 쪽으로 잠깐 젖힌다(AWDCharacter::PlayHitReact). */
	void ApplyHitReact(FPoseContext& Output) const;
	/** 폭탄 설치 · 해체: 무릎을 꿇고 상체를 숙여 두 손으로 몸 앞 바닥을 번갈아 누른다. BombAlpha만큼. */
	void ApplyBombActionPose(FPoseContext& Output) const;
	/** 오른 무릎을 바닥에 대고 왼발을 앞에 디딘다. 골반도 앞으로 기울인다. Alpha만큼. */
	void KneelOnRightKnee(FCSPose<FCompactPose>& Pose, float Alpha) const;
	/** 엉덩이를 Drop만큼 내리고 발이 제자리에 있도록 다리를 굽힌다. */
	void DropPelvis(FCSPose<FCompactPose>& Pose, float Drop) const;

	// 캐릭터에서 복사한 클립
	const UAnimSequence* IdleClip = nullptr;
	const UAnimSequence* WalkClip = nullptr;
	const UAnimSequence* RunClip = nullptr;
	const UAnimSequence* FallClip = nullptr;
	// 맨손 걷기 · 달리기 클립의 속도 · 걸음 주기 거리. 클립이 바뀔 때만 다시 잰다(루트 모션 추출은 게임 스레드)
	const UAnimSequence* MeasuredWalkClip = nullptr;
	const UAnimSequence* MeasuredRunClip = nullptr;
	float WalkSpeed = 0.f;
	float RunSpeed = 0.f;
	float WalkCycleLength = 0.f;
	float RunCycleLength = 0.f;

	// PreUpdate에서 복사한 게임 스레드 상태
	FVector LocalVelocity = FVector::ZeroVector;
	bool bFalling = false;
	bool bCrouched = false;
	bool bAiming = false;
	bool bDead = false;
	float TargetAimPitch = 0.f;
	FWDThirdPersonHold Hold;
	FTransform WeaponSocket = FTransform::Identity;
	/** 마지막 피격 뒤의 초. 없으면 큰 값. */
	float TimeSinceHit = BIG_NUMBER;
	/** 메시 컴포넌트 공간에서 탄이 날아간 방향. */
	FVector HitDirection = FVector::ZeroVector;
	bool bHitHead = false;
	EWDBombAction BombAction = EWDBombAction::None;
	float BombActionElapsed = 0.f;
	/** 손이 가는 곳(AWDCharacter::GetBombActionTarget), 메시 컴포넌트 공간. 동작이 끝나도 자세가 빠지는 동안 유지. */
	FVector BombTarget = FVector(0.f, 45.f, 0.f);

	// Update에서 진행하는 보간 상태
	float IdleTime = 0.f;
	float FallTime = 0.f;
	/** 걸음 주기 위상 0~1: 0 왼발 디딤, 0.5 오른발 디딤(WDGait). */
	float StridePhase = 0.f;
	float Speed = 0.f;
	float LegYaw = 0.f;
	float FallAlpha = 0.f;
	float CrouchAlpha = 0.f;
	float AimAlpha = 0.f;
	float AimPitch = 0.f;
	/** 척추가 받는 조준 피치. 폭탄 동작 중엔 숙인 자세를 유지하려 줄어든다. */
	float SpineAimPitch = 0.f;
	/** 폭탄 동작 자세의 비율 0~1. */
	float BombAlpha = 0.f;
	/** 끝난 뒤 자세가 빠지는 동안에도 같은 손 움직임을 쓰려고 남겨 둔다. */
	EWDBombAction LastBombAction = EWDBombAction::Plant;
	float TorsoYaw = 0.f;
	/** 1은 앞으로, -1은 뒤로 걷는 중. */
	float StrideDirection = 1.f;
	FVector HoldLocation = FVector::ZeroVector;
	/** 몸 기준 이동 방향(전방, 오른쪽). 멈춰 있어도 유지한다. */
	FVector2D MoveDirection = FVector2D(1.f, 0.f);

	/** 콘솔 WD.LogClipLeftGrip을 몇 번째 실행까지 이 몸에서 기록했는지. */
	mutable int32 LoggedClipLeftGrip = 0;
};

/**
 * 애님 그래프 없는 3인칭 몸 애니메이션. 걷기 클립을 속도로 섞어 캐릭터 이동 속도에 맞춰 재생한다.
 * UWDThirdPersonAnimSet이 있는 무기는 그 클립으로 이동 방향에 맞춰 걸으며 몸을 움직이고,
 * 없으면 회전 · 웅크림 · 조준 · 무기 쥐기를 코드로 포즈한다.
 */
UCLASS(Transient, NotBlueprintable)
class MULTIFPS_API UWDCharacterAnimInstance : public UAnimInstance
{
	GENERATED_BODY()

protected:
	virtual FAnimInstanceProxy* CreateAnimInstanceProxy() override;

	friend struct FWDCharacterAnimInstanceProxy;
};
