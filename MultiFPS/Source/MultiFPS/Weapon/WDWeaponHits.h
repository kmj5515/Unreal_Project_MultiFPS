// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Weapon/WDShotEffects.h"

class AActor;
class AWDCharacter;
class AWDWeapon;
class UWorld;
struct FHitResult;

/**
 * 이 게임의 탄 명중 규칙. 추적 · 관통 · 지연 보상은 WDHitRegistration 플러그인(WDPenetration, UWDLagCompensation)이 하고,
 * 여기서는 무기 값을 그 입력으로 바꾸고 피해 · 팀킬 · 부위 배율 같은 게임 규칙을 적용한다.
 */
namespace WDWeaponHits
{
	/**
	 * Weapon의 탄 하나를 추적한다(WDPenetration::TraceBullet에 무기의 사거리 · 관통력 · 굵기 · 무기 채널을 넘긴다).
	 * 소유 클라이언트의 판정과 다른 머신의 연출 재추적이 같은 함수를 써서 같은 자리에 탄흔이 난다.
	 */
	FHitResult TraceBullet(const UWorld& World, const AActor* Shooter, const AWDWeapon& Weapon, const FVector& Start, const FVector& Direction,
		TArray<FHitResult>* OutWallHits = nullptr, EWDAttack Attack = EWDAttack::Primary);

	/**
	 * Hit이 맞힌 것에 Weapon의 피해를 준다. 부위와 DamageScale(중간 벽을 지나고 남은 비율)을 곱한다.
	 * 죽은 캐릭터, 어빌리티 시스템이 없는 액터, 무기 발사 어빌리티가 팀킬을 허용하지 않을 때의 팀원에게는 주지 않는다.
	 */
	void ApplyHit(AWDCharacter* Shooter, const AWDWeapon* Weapon, const FHitResult& Hit, float DamageScale = 1.f);
}
