// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GenericTeamAgentInterface.h"

class AActor;
class UAbilitySystemComponent;
class UWorld;

/** 폭발 형태. 폭발 투사체가 터뜨릴 때 쓴다. */
struct FWDExplosionParams
{
	/** 중심에서의 피해량. */
	float Damage = 150.f;
	float Radius = 600.f;
	/** 반경 가장자리에 남는 피해 비율. */
	float MinDamageFraction = 0.1f;

	/** 상대뿐 아니라 발사한 팀도 피해를 입힌다. */
	bool bFriendlyFire = false;

	/** 중심에서 느슨한 물리 바디에 주는 속도. 가장자리로 갈수록 줄고 무거울수록 덜 움직인다. */
	float BlastSpeed = 500.f;
	/** 이보다 무거운 바디는 비례해서 속도를 덜 받는다. */
	float BlastFullSpeedMass = 150.f;

	/** 열린 곳에 있는 살아 있는 캐릭터가 중심에서 밀려나는 속도. 가장자리로 갈수록 줄어든다. */
	float CharacterBlastSpeed = 800.f;

	/** Radius에 이 값을 곱한 거리보다 가까운 로컬 플레이어는 폭발로 화면이 흔들린다. */
	float ViewShakeRadiusScale = 3.f;

	/** 봇이 폭발음을 듣는 거리. */
	float NoiseRange = 15000.f;
};

namespace WDExplosion
{
	/**
	 * 서버: 반경 안 시야에 있는 어빌리티 시스템 보유 대상 모두에게 거리에 따라 줄어드는 피해를,
	 * Source의 UWDGameplayEffect_Damage로 준다. Source의 소유자가 instigator, Causer가 damage causer다.
	 * SourceTeam은 팀킬이 꺼져 있으면 제외하되 AlwaysDamaged(던진 사람)는 예외다.
	 * NoiseRange 안의 봇은 Causer의 instigator 또는 Causer 자신으로부터 소리를 듣는다.
	 */
	void ApplyDamage(UWorld* World, const FVector& Origin, const FWDExplosionParams& Params, UAbilitySystemComponent* Source, AActor* Causer,
		FGenericTeamId SourceTeam, const AActor* AlwaysDamaged, TArrayView<const AActor* const> IgnoredActors = {});

	/**
	 * 반경 안에서 시뮬레이션 중인 바디를 Origin에서 밀어내고, 엄폐물 뒤가 아닌 살아 있는 캐릭터를 넉백한다.
	 * 래그돌이 로컬이므로 모든 머신에서 실행한다. 캐릭터는 서버와 해당 클라이언트가 민다.
	 * UnpushedCharacters의 캐릭터는 다른 방식으로 이미 날아간 경우라 건드리지 않는다.
	 */
	void PushPhysicsBodies(UWorld* World, const FVector& Origin, const FWDExplosionParams& Params, const AActor* IgnoredActor = nullptr,
		TArrayView<const AActor* const> UnpushedCharacters = {});

	/** Origin 근처 로컬 플레이어의 화면을 흔든다. */
	void ShakeLocalViews(UWorld* World, const FVector& Origin, const FWDExplosionParams& Params);
}
