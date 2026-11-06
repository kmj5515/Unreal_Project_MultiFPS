// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "Weapon/WDShotEffects.h"
#include "WDThirdPersonAnimSet.generated.h"

class UAnimSequence;

/** 몸이 향한 방향 기준 각 방향의 걷기 사이클 하나. */
USTRUCT(BlueprintType)
struct FWDDirectionalClips
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Animation")
	TObjectPtr<UAnimSequence> Forward;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Animation")
	TObjectPtr<UAnimSequence> Backward;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Animation")
	TObjectPtr<UAnimSequence> Left;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Animation")
	TObjectPtr<UAnimSequence> Right;

	bool IsComplete() const { return Forward && Backward && Left && Right; }
};

/**
 * 무기를 든 동안 다른 플레이어가 보는 몸 움직임. 무기마다 세트를 지정하며, 세트가 없는 무기는
 * 캐릭터의 맨손 클립 위에 포즈한 쥐기로 든다(UWDCharacterAnimInstance).
 *
 * 걷기 클립은 루트 모션을 가진다: 전방 클립 속도가 한 걸음 주기의 이동 거리를 정해 어떤 속도에서도
 * 발이 캐릭터와 맞고, 클립끼리는 발 디딤 싱크 마커로 맞춘다(WDGait). 조준 · 재장전 · 장착 클립은 상체에 재생한다.
 */
UCLASS(BlueprintType)
class MULTIFPS_API UWDThirdPersonAnimSet : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Stand")
	TObjectPtr<UAnimSequence> Idle;

	/** 조준기를 보는 동안 상체가 이 포즈를 취한다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Stand")
	TObjectPtr<UAnimSequence> AimIdle;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Stand")
	FWDDirectionalClips Walk;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Stand")
	FWDDirectionalClips Run;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Crouch")
	TObjectPtr<UAnimSequence> CrouchIdle;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Crouch")
	FWDDirectionalClips CrouchWalk;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Air")
	TObjectPtr<UAnimSequence> Fall;

	/** 발사마다. 메시 공간 가산 클립은 현재 포즈에 킥을 더하고, 그 외는 상체에 재생한다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Actions")
	TObjectPtr<UAnimSequence> Fire;

	/** 발사 클립이 휘두르기나 던지기처럼 손을 직접 움직인다: 재생 중 무기는 시점이 아니라 클립을 따른다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Actions")
	bool bFireMovesHands = false;

	/** 우클릭 공격(칼 강공격)마다. 없으면 Fire. AltFirePlayRate로 재생한다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Actions")
	TObjectPtr<UAnimSequence> AltFire;

	/** 1보다 작으면 느리고 묵직하게. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Actions", meta = (ClampMin = "0.1"))
	float AltFirePlayRate = 1.f;

	/** Attack 공격에 재생할 클립과 속도. */
	const UAnimSequence* GetFireClip(EWDAttack Attack, float& OutPlayRate) const
	{
		const bool bAlt = Attack == EWDAttack::Alt;
		OutPlayRate = bAlt ? AltFirePlayRate : 1.f;
		return bAlt && AltFire ? AltFire.Get() : Fire.Get();
	}

	/** 무기 재장전 시간에 맞춰 늘린다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Actions")
	TObjectPtr<UAnimSequence> Reload;

	/** 무기를 꺼내는 동작. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Actions")
	TObjectPtr<UAnimSequence> Equip;

	/**
	 * 클립이 정한 오른손 위치에서 든 무기를 이만큼 옮긴다: 전방, 오른쪽, 위. 클립이 더 마른 몸으로
	 * 만들어져 이것이 없으면 두꺼운 가슴에 팔이 파묻힌다. 팔은 그 뒤를 따라간다.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Hold", meta = (Units = "cm"))
	FVector HoldOffset = FVector(10.f, 3.f, 0.f);

	/** 서기 · 걷기 · 달리기 클립이 있으면 true이며, 나머지는 이를 대체로 쓴다. */
	bool CanAnimate() const { return Idle && Walk.IsComplete() && Run.IsComplete(); }
	bool CanCrouch() const { return CrouchIdle && CrouchWalk.IsComplete(); }

	/** 걷기 방식의 전방 클립 한 걸음 주기(WDGait)가 이동하는 거리. 루트 모션 기준. 게임 스레드 전용. */
	float GetWalkCycleLength() const { CacheCycleLengths(); return WalkCycleLength; }
	float GetRunCycleLength() const { CacheCycleLengths(); return RunCycleLength; }
	float GetCrouchCycleLength() const { CacheCycleLengths(); return CrouchCycleLength; }
	/** 걷기 방식의 전방 클립 속도. */
	float GetWalkSpeed() const { CacheCycleLengths(); return WalkSpeed; }
	float GetRunSpeed() const { CacheCycleLengths(); return RunSpeed; }

private:
	void CacheCycleLengths() const;

	mutable bool bCycleLengthsCached = false;
	mutable float WalkCycleLength = 0.f;
	mutable float RunCycleLength = 0.f;
	mutable float CrouchCycleLength = 0.f;
	mutable float WalkSpeed = 0.f;
	mutable float RunSpeed = 0.f;
};
