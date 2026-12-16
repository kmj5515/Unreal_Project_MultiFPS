// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimInstanceProxy.h"
#include "Weapon/WDWeapon.h"
#include "WDFirstPersonArmsAnimInstance.generated.h"

/** UWDFirstPersonArmsAnimInstance의 워커 스레드 쪽. 손을 든 무기에 얹거나 무기의 FirstPersonHands대로 편다. */
struct FWDFirstPersonArmsAnimInstanceProxy : public FAnimInstanceProxy
{
	FWDFirstPersonArmsAnimInstanceProxy() = default;
	explicit FWDFirstPersonArmsAnimInstanceProxy(UAnimInstance* Instance) : FAnimInstanceProxy(Instance) {}

	virtual void PreUpdate(UAnimInstance* InAnimInstance, float DeltaSeconds) override;
	virtual bool Evaluate(FPoseContext& Output) override;

private:
	// PreUpdate에서 복사한 게임 스레드 상태
	bool bHasWeapon = false;
	bool bTwoHanded = false;
	/** 팔 컴포넌트 공간에서의 무기 그립(1인칭 메시 × AWDWeapon::Grip). */
	FTransform Weapon = FTransform::Identity;
	/** 왼손이 쥐는 곳 · 방향. 그립 공간(AWDWeapon::GetLeftHandGrip). */
	FTransform LeftHandGrip = FTransform::Identity;
	/** AWDWeapon::LeftHandRollLimit(도) */
	float LeftHandRoll = 0.f;
	FTransform WeaponSocket = FTransform::Identity;
	FWDFirstPersonHandPose HandPose;
	/** 볼트 액션: 오른손이 손잡이(Weapon) 대신 노리쇠(BoltGrip, 팔 컴포넌트 공간)에 가 있는 정도. */
	float BoltHandAlpha = 0.f;
	FTransform BoltGrip = FTransform::Identity;
	/** 편 손(HandPose.bOpenHands)에 더하는 움직임. 팔 컴포넌트 공간(cm). 폭탄 해체에서 번갈아 누를 때. */
	FVector RightHandWork = FVector::ZeroVector;
	FVector LeftHandWork = FVector::ZeroVector;
	/** 재장전: 왼손이 손잡이 덮개(LeftHandGrip) 대신 탄창(ReloadHand, 그립 공간)에 가 있는 정도. AWDWeapon::GetReloadHandTarget. */
	float ReloadHandAlpha = 0.f;
	/** 탄창이 숨고 나타날 때 손이 튀지 않게 보간해 프레임을 넘겨 유지한다. */
	FVector ReloadHand = FVector::ZeroVector;
};

/**
 * 애님 그래프 없는 1인칭 팔. 팔은 무기와 함께 1인칭 리그에 달려 있어 리그의 스웨이와 반동이 둘을 같이
 * 움직이므로, 여기서는 손이 그립에 붙어 있도록 팔만 굽힌다.
 */
UCLASS(Transient, NotBlueprintable)
class MULTIFPS_API UWDFirstPersonArmsAnimInstance : public UAnimInstance
{
	GENERATED_BODY()

protected:
	virtual FAnimInstanceProxy* CreateAnimInstanceProxy() override;
};
