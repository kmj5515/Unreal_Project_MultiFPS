// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Weapon/WDShotEffects.h"

class AActor;
class AWDCharacter;
class AWDWeapon;
class UPrimitiveComponent;
class UWorld;
struct FHitResult;

/** 탄과 근접 명중: 벽을 관통하는 탄 추적과, 사수가 보고한 명중에 대한 서버 쪽 처리. */
namespace WDWeaponHits
{
	/** 탄 하나가 통과하는 최대 벽 수. */
	constexpr int32 MaxWalls = 3;

	/** 아무리 얇아도 어떤 탄도 통과하지 못하는 벽의 컴포넌트 태그. 예: 설치된 방어벽. */
	MULTIFPS_API extern const FName ImpenetrableTag;

	/**
	 * 탄이 Entry에서 부딪힌 Wall의 Direction 쪽 반대면(ImpactPoint, 바깥을 향한 ImpactNormal). 그 자리 두께가 MaxThickness보다 크거나
	 * 관통 불가(ImpenetrableTag)면 false. Wall 자체만 추적한다.
	 */
	bool FindWallExit(UPrimitiveComponent& Wall, const FVector& Entry, const FVector& Direction, float MaxThickness, FHitResult& OutExit);

	/**
	 * 소유 클라이언트: Weapon의 탄 하나를 Start에서 Direction으로 추적하며, 폰이 아닌 것은 무기의 PenetrationDepth까지 통과한다.
	 * 벽마다 두께에 표면의 관통 배율(UWDSurfaceSettings)을 곱해 관통력을 쓴다.
	 * 명중은 처음 맞은 폰, 탄을 막은 벽, 또는 사거리(Attack의 GetMaxRange)에서의 빗나감이다.
	 * TraceStart와 TraceEnd는 항상 탄 전체의 것이다(Start, Direction 방향 사거리).
	 * OutWallHits가 있으면 뚫고 지나간 벽마다 들어간 곳과 나온 곳을 차례로 더한다(탄흔 연출용, 판정에는 안 씀).
	 * 다른 머신도 같은 지형을 같은 식으로 추적하므로 사수와 같은 자리에 탄흔이 난다.
	 */
	FHitResult TraceBullet(const UWorld& World, const AActor* Shooter, const AWDWeapon& Weapon, const FVector& Start, const FVector& Direction,
		TArray<FHitResult>* OutWallHits = nullptr, EWDAttack Attack = EWDAttack::Primary);

	/**
	 * 서버: Start와 End 사이 레벨 지오메트리(스태틱 오브젝트)의 총 두께(표면 관통 배율을 곱한 값). Target은 제외하고, 탄이 지나갈 때처럼 잰다.
	 * 벽 하나가 MaxThickness보다 두껍거나 MaxWalls보다 많으면 false.
	 */
	bool MeasureWalls(const UWorld& World, const AActor* Shooter, const AActor* Target, const FVector& Start, const FVector& End, float MaxThickness, float& OutThickness);

	/**
	 * Hit의 대상이 사수가 본 곳에 있었는지. 캐릭터는 사수의 핑만큼 되감고(UWDLagCompensation),
	 * 그 외는 되감지 않으므로 서버 위치와 대략 맞으면 된다.
	 */
	bool IsTargetWhereShooterSawIt(const AWDCharacter* Shooter, const FHitResult& Hit);

	/**
	 * Hit이 맞힌 것에 Weapon의 피해를 준다. 부위와 DamageScale(중간 벽을 지나고 남은 비율)을 곱한다.
	 * 죽은 캐릭터, 어빌리티 시스템이 없는 액터, 무기 발사 어빌리티가 팀킬을 허용하지 않을 때의 팀원에게는 주지 않는다.
	 */
	void ApplyHit(AWDCharacter* Shooter, const AWDWeapon* Weapon, const FHitResult& Hit, float DamageScale = 1.f);
}
