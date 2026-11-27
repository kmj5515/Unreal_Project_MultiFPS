#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "WDPingTarget.h"
#include "WDPingTestTarget.generated.h"

/** 테스트용 핑 대상. 게임 클래스 없이 인터페이스 계약만 검증한다. */
UCLASS(NotBlueprintable, Transient, HideDropdown)
class AWDPingTestTarget : public AActor, public IWDPingTarget
{
	GENERATED_BODY()

public:
	virtual EWDPingKind GetPingKind(FGenericTeamId PingerTeam) const override { return PingerTeam == Team ? EWDPingKind::Location : EWDPingKind::Enemy; }
	virtual bool IsPingMarkable() const override { return bMarkable; }

	FGenericTeamId Team = FGenericTeamId(1);
	bool bMarkable = true;
};
