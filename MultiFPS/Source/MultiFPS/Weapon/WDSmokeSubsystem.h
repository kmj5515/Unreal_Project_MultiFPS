// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "WDSmokeSubsystem.generated.h"

class AWDSmokeProjectile;
class APlayerState;

/**
 * 월드의 연막 구름. 각각 수명 동안 커지고 옅어지는 구로, 시야 판정을 막는다.
 * 플레이어는 파티클 자체로 가려지고, 봇은 AWDCharacter::CanBeSeenFrom으로 판정한다.
 */
UCLASS()
class MULTIFPS_API UWDSmokeSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	void Register(AWDSmokeProjectile* Smoke);
	void Unregister(AWDSmokeProjectile* Smoke);

	/** From에서 To로 가는 선이 구름을 지나거나 구름 안에서 시작·끝나면 true. */
	bool BlocksSight(const FVector& From, const FVector& To) const;

	/** Location을 품은 구름. Source가 있으면 그 플레이어가 만든 것만. 없으면 null. */
	AWDSmokeProjectile* FindCloud(const FVector& Location, const APlayerState* Source = nullptr) const;

	/** 지금 있는 구름들(커지는 중 · 옅어지는 중 포함). */
	const TArray<TWeakObjectPtr<AWDSmokeProjectile>>& GetClouds() const { return Clouds; }

private:
	TArray<TWeakObjectPtr<AWDSmokeProjectile>> Clouds;
};
