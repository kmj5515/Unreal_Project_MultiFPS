// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Subsystems/WorldSubsystem.h"
#include "WDFogZone.generated.h"

class UAudioComponent;
class USoundBase;
class UStaticMeshComponent;

/**
 * 전파 방해 지역(아틀라스 궁극기 전파 방해기): 바닥의 방해기(DeviceMesh) 둘레 Radius · Height 원기둥으로 Duration 동안 있다. 안에 있는 SourceTeam의 적은
 * 정보가 끊긴다 — 미니맵에 팀원 · 핑 · 폭탄이 안 나오고, 핑을 받지 못하며, 남의 발소리가 들리지 않는다. 봇은 소리를
 * 듣지 못한다. 시야는 막지 않는다(연막과 다르다).
 * 끝 시각은 서버 시계로 복제되므로 판정은 모든 머신에서 같다(UWDFogZoneSubsystem::IsFogged).
 */
UCLASS()
class MULTIFPS_API AWDFogZone : public AActor
{
	GENERATED_BODY()

public:
	AWDFogZone();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void PostInitializeComponents() override;
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	/** 서버: 스폰 직후. Team의 적에게 효과가 있다. */
	void Init(int32 Team);

	/** Location의 Team 캐릭터가 이 안개에 정보가 끊기는지. */
	bool Affects(const FVector& Location, int32 Team) const;

	UPROPERTY(EditDefaultsOnly, Category = "Fog", meta = (ClampMin = "100", Units = "cm"))
	float Radius = 1200.f;

	UPROPERTY(EditDefaultsOnly, Category = "Fog", meta = (ClampMin = "100", Units = "cm"))
	float Height = 600.f;

	UPROPERTY(EditDefaultsOnly, Category = "Fog", meta = (ClampMin = "1", Units = "s"))
	float Duration = 15.f;

	/** 켜져 있는 동안 가운데에서 나는 반복음(방해기 잡음). 반복은 소리 에셋에서 켠다. */
	UPROPERTY(EditDefaultsOnly, Category = "Fog")
	TObjectPtr<USoundBase> LoopSound;

	/** 꺼질 때 가운데에서 한 번(전원이 내려가는 소리). */
	UPROPERTY(EditDefaultsOnly, Category = "Fog")
	TObjectPtr<USoundBase> EndSound;

protected:
	/**
	 * 지역 경계 벽. 엔진 원기둥을 Radius · Height에 맞춰 늘린다. 재질은 블루프린트에서 — 재질 파라미터 StartTime · FadeStart(월드 시각,
	 * 재질 Time과 같은 시계) · Height · Radius(cm)를 동적 인스턴스로 넣어 펼쳐지고 걷히는 것을 재질이 그린다.
	 */
	UPROPERTY(VisibleAnywhere, Category = "Fog")
	TObjectPtr<UStaticMeshComponent> Volume;

	/** 바닥 경계 고리. 엔진 평면을 지름 2 × Radius로. 재질 파라미터는 Volume과 같다. */
	UPROPERTY(VisibleAnywhere, Category = "Fog")
	TObjectPtr<UStaticMeshComponent> Floor;

	/** 가운데 바닥에 놓인 방해기 모양(충돌 없음). 메시는 블루프린트에서, 끝나면 경계와 함께 숨는다. */
	UPROPERTY(VisibleAnywhere, Category = "Fog")
	TObjectPtr<UStaticMeshComponent> DeviceMesh;

private:
	UFUNCTION()
	void OnRep_EndTime();
	double GetServerTime() const;
	/** 끝났다: 경계가 걷히고(FadeOutTime) 방해기와 함께 숨으며 소리를 줄인다. */
	void Finish();
	/** 경계 재질에 시각 파라미터를 넣는다. */
	void SetLookParameter(FName Name, float Value) const;

	/** 경계가 걷히는 시간. 재질의 걷힘과 맞춘다. */
	static constexpr float FadeOutTime = 0.5f;

	UPROPERTY(Replicated)
	int32 SourceTeam = INDEX_NONE;

	/** 서버 시계. */
	UPROPERTY(ReplicatedUsing = OnRep_EndTime)
	double EndTime = -1.0;

	FTimerHandle HideTimer;
	TWeakObjectPtr<UAudioComponent> LoopAudio;
};

/** 월드의 짙은 안개들. 정보를 그리거나 내는 곳(미니맵 · 핑 · 발소리 · 봇 청각)이 그때그때 묻는다. */
UCLASS()
class MULTIFPS_API UWDFogZoneSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	void Register(AWDFogZone* Zone) { Zones.AddUnique(Zone); }
	void Unregister(AWDFogZone* Zone) { Zones.Remove(Zone); }

	/** Location의 Team 캐릭터가 적의 짙은 안개 안에 있다. */
	bool IsFogged(const FVector& Location, int32 Team) const;

	/** Pawn(살아 있는 캐릭터)이 안개 안에 있다. null이면 false. */
	static bool IsPawnFogged(const APawn* Pawn);

private:
	TArray<TWeakObjectPtr<AWDFogZone>> Zones;
};
