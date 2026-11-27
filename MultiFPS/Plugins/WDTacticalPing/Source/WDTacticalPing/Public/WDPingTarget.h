#pragma once

#include "CoreMinimal.h"
#include "GenericTeamAgentInterface.h"
#include "UObject/Interface.h"
#include "WDPingTypes.h"
#include "WDPingTarget.generated.h"

UINTERFACE(MinimalAPI, meta = (CannotImplementInterfaceInBlueprint))
class UWDPingTarget : public UInterface
{
	GENERATED_BODY()
};

/**
 * 핑이 이 액터를 무엇으로 볼지 게임이 알려 주는 창구. 플러그인은 게임 클래스(캐릭터, 폭탄)를 모르고 이것만 묻는다.
 * 구현하지 않은 액터는 지점 핑이다. 무기처럼 붙은 액터를 맞히면 부모 쪽으로 올라가며 묻는다.
 */
class WDTACTICALPING_API IWDPingTarget
{
	GENERATED_BODY()

public:
	/** PingerTeam의 핑이 이 액터에 닿았을 때의 의미. Location이면 특별하지 않다(붙은 부모에게 계속 묻는다). */
	virtual EWDPingKind GetPingKind(FGenericTeamId PingerTeam) const { return EWDPingKind::Location; }

	/**
	 * 이 액터에 건 마커를 아직 보여도 되는지. 죽은 병사나 누가 주운 폭탄은 false(보여 주면 소지자 위치가 드러난다).
	 * 핑을 찍는 사람의 폰이 false면 그 사람은 핑을 찍을 수 없다(죽은 사람).
	 */
	virtual bool IsPingMarkable() const { return true; }

	/**
	 * 이 거리(cm) 안에 닿은 핑도 이 액터를 가리킨다. 작아서 정확히 맞히기 어려운 목표물용.
	 * 0보다 크면 UWDPingSubsystem::RegisterSnapTarget으로 등록해야 한다.
	 */
	virtual float GetPingSnapRadius() const { return 0.f; }
};
