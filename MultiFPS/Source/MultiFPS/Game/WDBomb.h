// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "WDPingTarget.h"
#include "WDBomb.generated.h"

class AWDBombBlast;
class AWDBombSite;
class AWDCharacter;
class AWDWeapon;
class UAudioComponent;
class UPointLightComponent;
class USoundBase;
class USphereComponent;
class UStaticMeshComponent;

UENUM(BlueprintType)
enum class EWDBombState : uint8
{
	/** 공격 팀이 들고 있다. 화면에는 보이지 않는다. */
	Carried,
	/** 들고 있던 사람이 죽은 자리에 떨어져 있다. 처음 닿는 공격 팀이 줍는다. */
	Dropped,
	/** 폭탄 지점에 설치돼 폭발까지 카운트다운 중이다. */
	Planted,
	Defused,
	Detonated,
};

/**
 * 라운드의 폭탄. 게임 모드가 라운드 시작 때 공격 팀 한 명에게 주고, 든 사람은 폭탄 슬롯에
 * CarriedWeaponClass를 받는다. 폭탄 지점(AWDBombSite)에서 폭탄을 든 채 발사 입력을 누르고 가만히 서 있으면
 * PlantTime 뒤 설치된다. 그 FuseTime 뒤 폭발해 공격 팀이 라운드를 이기며, 그 전에 수비 팀이 옆에서
 * 사용 키를 DefuseTime 동안 누르면 해체된다. 든 사람이 죽으면 떨어뜨린다.
 * 서버가 돌리고 모든 머신이 상태를 본다. 상태가 바뀔 때마다 AWDGameState::OnBombChanged가 호출된다.
 */
UCLASS()
class MULTIFPS_API AWDBomb : public AActor, public IWDPingTarget
{
	GENERATED_BODY()

public:
	AWDBomb();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	// IWDPingTarget: 바닥의 폭탄은 작으므로 근처 핑도 받는다. 누가 들면 숨긴다(소지자 위치가 드러나지 않게)
	virtual EWDPingKind GetPingKind(FGenericTeamId PingerTeam) const override;
	virtual bool IsPingMarkable() const override { return !Carrier; }
	virtual float GetPingSnapRadius() const override { return 200.f; }

	UPROPERTY(EditDefaultsOnly, Category = "Bomb", meta = (ClampMin = "0", Units = "s"))
	float PlantTime = 4.f;

	UPROPERTY(EditDefaultsOnly, Category = "Bomb", meta = (ClampMin = "0", Units = "s"))
	float DefuseTime = 7.f;

	/** 해체가 이 비율을 넘긴 뒤 끊기면 진행도를 유지한다. 다음 해체는 누가 하든 거기서 시작한다. 0이면 유지하지 않는다. */
	UPROPERTY(EditDefaultsOnly, Category = "Bomb", meta = (ClampMin = "0", ClampMax = "1"))
	float DefuseCheckpoint = 0.5f;

	/** 설치부터 폭발까지의 시간. */
	UPROPERTY(EditDefaultsOnly, Category = "Bomb", meta = (ClampMin = "1", Units = "s"))
	float FuseTime = 45.f;

	/** 해체하려면 폭탄에서 이 거리 안에 서 있어야 한다. 몸 중심 기준. */
	UPROPERTY(EditDefaultsOnly, Category = "Bomb", meta = (ClampMin = "0", Units = "cm"))
	float DefuseRange = 200.f;

	/** 설치되는 자리가 설치자 몸 중심에서 앞으로 떨어진 거리. 무릎 꿇은 손이 폭탄을 놓는 곳(3인칭 동작과 맞춤). */
	UPROPERTY(EditDefaultsOnly, Category = "Bomb", meta = (ClampMin = "0", Units = "cm"))
	float PlantForward = 45.f;

	/** 킬피드에 표시하는 이름. */
	UPROPERTY(EditDefaultsOnly, Category = "Bomb")
	FText DisplayName;

	/** 들고 있는 동안 든 사람의 폭탄 슬롯에 들어가는 무기 (기본 AWDBombWeapon). */
	UPROPERTY(EditDefaultsOnly, Category = "Bomb")
	TSubclassOf<AWDWeapon> CarriedWeaponClass;

	/** 폭발 중심의 피해량. 아군도 피해를 입는다. */
	UPROPERTY(EditDefaultsOnly, Category = "Bomb|Explosion", meta = (ClampMin = "0"))
	float ExplosionDamage = 500.f;

	UPROPERTY(EditDefaultsOnly, Category = "Bomb|Explosion", meta = (ClampMin = "0", Units = "cm"))
	float ExplosionRadius = 2000.f;

	/** 반경 끝에서 남는 피해 비율. */
	UPROPERTY(EditDefaultsOnly, Category = "Bomb|Explosion", meta = (ClampMin = "0", ClampMax = "1"))
	float MinDamageFraction = 0.2f;

	/** 터질 때 각 머신이 띄우는 빛 · 충격파 · 불덩이 · 소리 · 먹먹함. */
	UPROPERTY(EditDefaultsOnly, Category = "Bomb|Explosion")
	TSubclassOf<AWDBombBlast> BlastClass;

	/** 비프음 간격. 설치 직후와 해체 가능 시간(DefuseTime)이 남았을 때를 오가며 점점 빨라진다. */
	UPROPERTY(EditDefaultsOnly, Category = "Bomb|Warning", meta = (ClampMin = "0.05", Units = "s"))
	FVector2D BeepInterval = FVector2D(1.f, 0.35f);

	/** 해체할 시간이 부족해진 뒤의 비프음 간격. */
	UPROPERTY(EditDefaultsOnly, Category = "Bomb|Warning", meta = (ClampMin = "0.05", Units = "s"))
	float LastBeepInterval = 0.15f;

	/** 비프마다 조명이 켜져 있는 시간. */
	UPROPERTY(EditDefaultsOnly, Category = "Bomb|Warning", meta = (ClampMin = "0", Units = "s"))
	float BlinkTime = 0.06f;

	/** 설치 중 반복해서 들리는 소리. 상대도 듣고 끊기면 멈춘다. */
	UPROPERTY(EditDefaultsOnly, Category = "Bomb|Sound")
	TObjectPtr<USoundBase> PlantSound;

	/** 해체 중 반복해서 들리는 소리. */
	UPROPERTY(EditDefaultsOnly, Category = "Bomb|Sound")
	TObjectPtr<USoundBase> DefuseSound;

	/** 설치가 끝난 순간 폭탄 자리에서(잠김 철컥 + 짧은 삑). */
	UPROPERTY(EditDefaultsOnly, Category = "Bomb|Sound")
	TObjectPtr<USoundBase> PlantedSound;

	/** 떨어진 폭탄을 주운 순간 주운 사람 자리에서. 라운드 시작 때 받는 것은 소리 없음. */
	UPROPERTY(EditDefaultsOnly, Category = "Bomb|Sound")
	TObjectPtr<USoundBase> PickupSound;

	/** 든 사람이 죽거나 버려 땅에 떨어진 순간. 근처 모두가 폭탄 자리를 안다. */
	UPROPERTY(EditDefaultsOnly, Category = "Bomb|Sound")
	TObjectPtr<USoundBase> DropSound;

	EWDBombState GetState() const { return State; }
	/** Carried 상태일 때. */
	AWDCharacter* GetCarrier() const { return Carrier; }
	/** 설치된 뒤의 폭탄 지점. */
	AWDBombSite* GetSite() const { return Site; }
	/** 지금 설치 또는 해체 중인 사람. 없으면 null. */
	AWDCharacter* GetActionCharacter() const { return ActionCharacter; }
	/** 진행 중인 설치 또는 해체의 진행도 (0~1). */
	float GetActionProgress() const;
	/** Planted일 때 폭발하는 서버 월드 시간. */
	double GetDetonateTime() const { return DetonateTime; }
	float GetExplosionRadius() const { return ExplosionRadius; }

	// 서버 전용

	/** Character가 이제부터 든다. */
	void GiveTo(AWDCharacter& Character);
	/** Character가 설치를 시작한다. 지금 할 수 없으면 false. */
	bool StartPlant(AWDCharacter& Character);
	/** Character가 해체를 시작한다. 지금 할 수 없으면 false. */
	bool StartDefuse(AWDCharacter& Character);
	/** Character가 지금 가능한 쪽(설치 또는 해체)을 시작한다. 둘 다 안 되면 false. */
	bool StartAction(AWDCharacter& Character);
	/** Character가 손을 뗀다. 진행 중이던 설치 또는 해체가 멈춘다. */
	void StopAction(const AWDCharacter& Character);
	/** 든 사람 Character 앞에 떨어뜨린다. 들고 있지 않으면 false. */
	bool DropFrom(AWDCharacter& Character);
	/** Character가 죽었다. 하던 설치 또는 해체를 멈추고, 들고 있었다면 떨어뜨린다. */
	void HandleCharacterDied(const AWDCharacter& Character);
	/** 라운드가 끝났다. 진행 중인 설치 또는 해체와 도화선을 멈춘다. */
	void Freeze();
	/** InPlanter가 지금 설치하면 폭탄이 놓일 곳(지면)과 방향. 손에 든 폭탄을 미리 그 자리에 내려놓는 데도 쓴다. */
	FTransform FindPlantTransform(const AWDCharacter& InPlanter) const;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	/** ActionCharacter가 Duration이 걸리는 설치 또는 해체를 시작한다. StartFraction만큼은 이미 진행된 상태. */
	void BeginAction(AWDCharacter& Character, float Duration, float StartFraction = 0.f);
	bool CanPlant(const AWDCharacter& Character) const;
	bool CanDefuse(const AWDCharacter& Character) const;
	/** 살아 있고, 바닥에 있고, 라운드 전투 중이며, bAttacker면 공격 팀, 아니면 수비 팀일 때. */
	bool CanAct(const AWDCharacter& Character, bool bAttacker) const;
	void CompleteAction();
	void CancelAction();
	void Plant(AWDCharacter& Planter, AWDBombSite& PlantSite);
	void Defuse(AWDCharacter& Defuser);
	void Detonate();
	void Drop(const FVector& Location);
	/** 서버. 마지막으로 떨어뜨린 사람. 바로 다시 걸어서 줍지 못하게 한다. */
	TWeakObjectPtr<const AActor> LastDropper;
	double DropTime = 0.0;
	/** 든 사람을 따라가지 않게 하고 손에서 폭탄을 치운다. */
	void ReleaseCarrier();
	/** 설치될 자리(지면 찾기 전): 설치자 앞 PlantForward, 벽이 가까우면 벽 앞. */
	FVector FindPlantSpot(const AWDCharacter& InPlanter) const;
	/** Location 아래 지면. 아래에 아무것도 없으면 Location 그대로. */
	FVector FindGround(const FVector& Location, const AActor* Ignored) const;
	double GetServerTime() const;
	void NotifyChanged();

	UFUNCTION()
	void OnRep_Changed();

	UFUNCTION()
	void OnPickupOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor, UPrimitiveComponent* OtherComp,
		int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult);

	UFUNCTION()
	void OnCarrierDestroyed(AActor* DestroyedActor);

	/** 모든 머신에서 폭발 효과를 재생한다. */
	UFUNCTION(NetMulticast, Reliable)
	void MulticastDetonated(FVector_NetQuantize Origin);

	/** 전용 서버를 제외한 모든 머신. Planted 동안 비프음과 점멸, 폭발이 가까울수록 잦아진다. */
	void UpdateWarning();
	void Beep();
	void EndBlink();
	/** 전용 서버를 제외한 모든 머신. 설치 · 해체가 진행 중인 동안 그 소리를 반복한다. */
	void UpdateActionSound();
	/** 모든 머신. ActionCharacter가 바뀌면 이전 사람은 동작을 풀고 새 사람에게 설치 · 해체를 알린다(몸 · 1인칭 동작, 무기 숨김). */
	void UpdateActionCharacter();
	/** UpdateActionCharacter가 마지막으로 알린 사람. */
	TWeakObjectPtr<AWDCharacter> ShownActionCharacter;

	/** 전용 서버를 제외한 모든 머신. 직전에 본 상태와 비교해 설치 완료 · 줍기 · 떨어뜨림 소리를 낸다. */
	void PlayStateSounds();
	/** PlayStateSounds가 처음 본 상태는 소리 없이 기억만(늦게 들어온 머신). */
	bool bSeenState = false;
	EWDBombState ShownState = EWDBombState::Carried;

	UPROPERTY(VisibleAnywhere, Category = "Bomb")
	TObjectPtr<UAudioComponent> BeepAudio;

	UPROPERTY(VisibleAnywhere, Category = "Bomb")
	TObjectPtr<UPointLightComponent> BlinkLight;

	UPROPERTY(VisibleAnywhere, Category = "Bomb")
	TObjectPtr<UAudioComponent> ActionAudio;

	FTimerHandle BeepTimer;
	FTimerHandle BlinkTimer;

	/** Dropped 상태에서 닿은 공격 팀이 폭탄을 줍게 한다. */
	UPROPERTY(VisibleAnywhere, Category = "Bomb")
	TObjectPtr<USphereComponent> PickupArea;

	UPROPERTY(VisibleAnywhere, Category = "Bomb")
	TObjectPtr<UStaticMeshComponent> Mesh;

	UPROPERTY(ReplicatedUsing = OnRep_Changed)
	EWDBombState State = EWDBombState::Carried;

	UPROPERTY(ReplicatedUsing = OnRep_Changed)
	TObjectPtr<AWDCharacter> Carrier;

	UPROPERTY(ReplicatedUsing = OnRep_Changed)
	TObjectPtr<AWDBombSite> Site;

	UPROPERTY(ReplicatedUsing = OnRep_Changed)
	TObjectPtr<AWDCharacter> ActionCharacter;

	/** 진행 중인 설치 또는 해체의 시작·종료 서버 월드 시간. */
	UPROPERTY(ReplicatedUsing = OnRep_Changed)
	double ActionStartTime = 0.0;

	UPROPERTY(ReplicatedUsing = OnRep_Changed)
	double ActionEndTime = 0.0;

	UPROPERTY(ReplicatedUsing = OnRep_Changed)
	double DetonateTime = 0.0;

	/** 폭발의 주인. 피해는 설치한 사람의 능력 시스템이 적용한다. */
	TWeakObjectPtr<AWDCharacter> Planter;

	/** 서버. 해체가 끊기기 전에 DefuseCheckpoint를 넘겼다. */
	bool bDefuseCheckpointReached = false;

	FTimerHandle ActionTimer;
	FTimerHandle FuseTimer;
};
