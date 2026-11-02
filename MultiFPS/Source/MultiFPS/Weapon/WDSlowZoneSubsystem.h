// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GenericTeamAgentInterface.h"
#include "Subsystems/WorldSubsystem.h"
#include "WDSlowZoneSubsystem.generated.h"

class AWDSlowZone;

/** 월드의 둔화 지역. 이동 컴포넌트가 이동마다 자기 위치로 묻는다. */
UCLASS()
class MULTIFPS_API UWDSlowZoneSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	void Register(AWDSlowZone* Zone);
	void Unregister(AWDSlowZone* Zone);

	/** Location에 선 Team 캐릭터를 느리게 하는 지역 중 이동 배율이 가장 낮은 것. 없으면 null. */
	const AWDSlowZone* FindStrongest(const FVector& Location, FGenericTeamId Team) const;

private:
	TArray<TWeakObjectPtr<AWDSlowZone>> Zones;
};
