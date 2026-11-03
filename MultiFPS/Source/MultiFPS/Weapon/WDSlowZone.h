// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "GenericTeamAgentInterface.h"
#include "WDSlowZone.generated.h"

class UDecalComponent;
class UMaterialInterface;
class UNiagaraComponent;
class UStaticMesh;
class UStaticMeshComponent;

/**
 * 바닥에 깔린 둔화 지역. 원기둥 안에 선 캐릭터는 이동 속도와 점프가 줄어든다(겹쳐도 가장 센 것 하나만).
 * 끝나는 시각이 복제되고 이동 컴포넌트가 이동마다 위치로 물어보므로, 소유 클라이언트의 예측과 서버가 같게 느려진다.
 * 놓은 사람 팀도 느려진다(bAffectsAllies). 모양 · 효과는 블루프린트에서 정한다.
 */
UCLASS()
class MULTIFPS_API AWDSlowZone : public AActor
{
	GENERATED_BODY()

public:
	AWDSlowZone();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void PostInitializeComponents() override;
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	/** 서버, 지연 스폰부터 FinishSpawning 사이. */
	void SetSourceTeam(FGenericTeamId Team) { SourceTeam = Team.GetId(); }

	/** Location(캡슐 중심)에 선 Team 캐릭터가 지금 이 지역에 느려지는지. */
	bool Affects(const FVector& Location, FGenericTeamId Team) const;

	/** 지역 안 최고 속도 배율. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Slow Zone", meta = (ClampMin = "0", ClampMax = "1"))
	float MoveSpeedScale = 0.5f;

	/** 지역 안 점프 속도 배율. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Slow Zone", meta = (ClampMin = "0", ClampMax = "1"))
	float JumpScale = 0.6f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Slow Zone", meta = (ClampMin = "0", Units = "cm"))
	float Radius = 550.f;

	/** 바닥(액터 위치)에서 위로 이 높이까지. 아래로는 계단 · 경사를 위해 MaxStepDown만큼. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Slow Zone", meta = (ClampMin = "0", Units = "cm"))
	float Height = 250.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Slow Zone", meta = (ClampMin = "0", Units = "cm"))
	float MaxStepDown = 60.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Slow Zone", meta = (ClampMin = "0.1", Units = "s"))
	float Duration = 6.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Slow Zone")
	bool bAffectsAllies = true;

	/**
	 * 있으면 지역 바닥에 이 메시를 DressingCount개 흩어 놓는다(예: 철조망 뭉치). 표시 전용(충돌 없음)이고
	 * 지역 위치로 배치를 정해 머신마다 같다. 끝날 때 바닥 표시와 함께 사라진다.
	 */
	UPROPERTY(EditDefaultsOnly, Category = "Slow Zone|Effects")
	TObjectPtr<UStaticMesh> DressingMesh;

	UPROPERTY(EditDefaultsOnly, Category = "Slow Zone|Effects", meta = (ClampMin = "0", ClampMax = "32"))
	int32 DressingCount = 6;

	/** 메시의 모든 재질 슬롯을 덮는다. 맵 장식과 같은 메시를 쓰되 능력임이 잘 보이게 할 때. 비우면 메시 재질. */
	UPROPERTY(EditDefaultsOnly, Category = "Slow Zone|Effects")
	TObjectPtr<UMaterialInterface> DressingMaterial;

	UPROPERTY(EditDefaultsOnly, Category = "Slow Zone|Effects", meta = (ClampMin = "0.1"))
	float DressingScale = 1.f;

	/** 끝나기 전 이 시간 동안 바닥 표시가 옅어진다. */
	UPROPERTY(EditDefaultsOnly, Category = "Slow Zone|Effects", meta = (ClampMin = "0", Units = "s"))
	float FadeOutTime = 0.5f;

protected:
	/** 바닥 표시. 크기는 Radius · Height에 맞춰진다. 재질은 블루프린트에서. */
	UPROPERTY(VisibleAnywhere, Category = "Slow Zone")
	TObjectPtr<UDecalComponent> Decal;

	/** 지역 위 입자(선택). 시스템은 블루프린트에서. */
	UPROPERTY(VisibleAnywhere, Category = "Slow Zone")
	TObjectPtr<UNiagaraComponent> Effect;

private:
	/** 지금 서버 시계(클라이언트는 추정값). */
	double GetServerTime() const;

	UFUNCTION()
	void OnRep_EndTime();

	/** 모든 머신: 남은 시간에 맞춰 바닥 표시가 옅어지게 한다. */
	void ScheduleFadeOut();
	/** 모든 머신: DressingMesh를 흩어 놓는다. */
	void PlaceDressing();
	void HideDressing();

	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> Dressings;

	FTimerHandle DressingTimer;

	UPROPERTY(Replicated)
	uint8 SourceTeam = FGenericTeamId::NoTeam.GetId();

	/** 끝나는 서버 시계. 시작 전에는 0. */
	UPROPERTY(ReplicatedUsing = OnRep_EndTime)
	double EndTime = 0.0;
};
