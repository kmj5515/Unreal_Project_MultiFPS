// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/EngineBaseTypes.h"
#include "Engine/GameInstance.h"
#include "WDGameInstance.generated.h"

class UNetDriver;

/**
 * 마지막 접속·이동 실패 이유를 보관한다. 엔진이 기본 맵(메인 메뉴)으로 돌아가면 메뉴가 그 이유를 한 번
 * 보여준다 (TakeLastError). 엔진의 GameInstanceClass로 지정한다.
 */
UCLASS()
class MULTIFPS_API UWDGameInstance : public UGameInstance
{
	GENERATED_BODY()

public:
	virtual void Init() override;
	virtual void Shutdown() override;

	/** 마지막 접속·이동 실패 이유. 호출하면 비워진다. 실패가 없으면 빈 값. */
	FText TakeLastError();

private:
	/** 엔진은 모든 게임 인스턴스의 실패를 알린다 (PIE에서는 여럿이 동시에 돈다). 자기 것만 센다. */
	bool IsOwnFailure(const UWorld* World, const UNetDriver* NetDriver) const;

	void HandleNetworkFailure(UWorld* World, UNetDriver* NetDriver, ENetworkFailure::Type FailureType, const FString& ErrorString);
	void HandleTravelFailure(UWorld* World, ETravelFailure::Type FailureType, const FString& ErrorString);

	FText LastError;
};
