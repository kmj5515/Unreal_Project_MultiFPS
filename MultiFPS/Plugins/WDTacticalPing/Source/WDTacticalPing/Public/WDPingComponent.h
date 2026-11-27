#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "TimerManager.h"
#include "WDPingTypes.h"
#include "WDPingComponent.generated.h"

class APlayerState;
class USoundBase;
class USoundClass;

DECLARE_MULTICAST_DELEGATE(FWDOnPingsChanged);

/** 받은 팀원 핑을 보여 줄지. false면 버린다. 예: 시야를 가리는 효과 안에서는 남의 핑을 받지 못한다. */
DECLARE_DELEGATE_RetVal_OneParam(bool, FWDPingReceiveFilter, const FWDPing& /*Ping*/);

/**
 * PlayerController에 붙는다. 로컬 플레이어가 바라보는 것에 핑을 찍으면(RequestPing) 서버가 그것이 무엇을
 * 가리키는지 정해(UWDPingSubsystem) 팀에 보내고, 팀 컨트롤러는 팀원당 하나씩 핑을 여기에 보관하다가
 * 각각 만료되면 지운다. 만료는 매 프레임 검사하지 않고 가장 이른 만료 시각에 맞춘 타이머 하나로 처리한다.
 * HUD는 GetPings를 그리고 OnPingsChanged를 듣는다.
 */
UCLASS(ClassGroup = (WDTacticalPing), meta = (BlueprintSpawnableComponent))
class WDTACTICALPING_API UWDPingComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UWDPingComponent();

	/** 로컬: 시점이 가리키는 것에 핑을 찍는다. 최대 UWDPingSubsystem::MaxDistance까지. */
	void RequestPing();

	/** 팀원의 핑. 그 사람의 이전 핑을 대체한다. */
	UFUNCTION(Client, Reliable)
	void ClientReceivePing(const FWDPing& Ping);

	/** Pinger가 핑을 내렸다. */
	UFUNCTION(Client, Reliable)
	void ClientClearPing(APlayerState* Pinger);

	struct FShownPing
	{
		FWDPing Ping;
		/** 이 머신의 시계 기준. */
		double ExpireTime = 0.0;
	};

	/** 팀의 유효한 핑. 핑 찍은 사람당 하나. Pinger는 약참조이므로 나간 사람은 건너뛴다. */
	const TArray<FShownPing>& GetPings() const { return Pings; }

	/** 핑이 추가, 교체, 제거되었다. */
	FWDOnPingsChanged OnPingsChanged;

	/** 로컬: 게임이 묶으면 자기 핑이 아닌 받은 핑마다 묻는다. */
	FWDPingReceiveFilter ReceiveFilter;

protected:
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	/** 팀원의 핑이 도착할 때 재생한다. 적 핑은 EnemyPingSound가 있으면 그것을 재생한다. */
	UPROPERTY(EditDefaultsOnly, Category = "Ping")
	TObjectPtr<USoundBase> PingSound;

	UPROPERTY(EditDefaultsOnly, Category = "Ping")
	TObjectPtr<USoundBase> EnemyPingSound;

	/** 핑 소리는 자체 설정과 상관없이 이 클래스로 재생되어 그 볼륨(예: 인터페이스 볼륨)을 따른다. */
	UPROPERTY(EditDefaultsOnly, Category = "Ping")
	TObjectPtr<USoundClass> SoundClass;

private:
	UFUNCTION(Server, Reliable)
	void ServerPing(FVector_NetQuantize Location, AActor* HitActor);

	/** 만료된 핑을 지우고 다음 만료까지 기다린다. */
	void PruneExpired();

	TArray<FShownPing> Pings;
	FTimerHandle ExpireTimer;
};
