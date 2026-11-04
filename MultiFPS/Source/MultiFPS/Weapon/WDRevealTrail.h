// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "WDRevealTrail.generated.h"

class AWDCharacter;
class AWDLightningBolt;

/**
 * 돌진이 지나간 바닥에 뿌린 감지 센서 흔적. 서버가 처음 RecordTime 동안 주인의 발 위치를 점으로 남기고(복제),
 * Duration 동안 흔적을 밟은 적을 드러낸다(AWDCharacter::Reveal). 흔적 모양은 머신마다 점으로 그린다.
 */
UCLASS()
class MULTIFPS_API AWDRevealTrail : public AActor
{
	GENERATED_BODY()

public:
	AWDRevealTrail();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	/** 서버, 스폰 직후. 이 사람의 발자취를 따라 그리고 그 상대 팀을 드러낸다. */
	void Follow(AWDCharacter& InUser);

	/** 스폰부터 흔적이 사라질 때까지. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Trail", meta = (ClampMin = "0.1", Units = "s"))
	float Duration = 2.f;

	/** 돌진이 끝날 때까지 발자취를 남기는 시간. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Trail", meta = (ClampMin = "0", Units = "s"))
	float RecordTime = 0.4f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Trail", meta = (ClampMin = "0.02", Units = "s"))
	float RecordInterval = 0.05f;

	/** 흔적 선에서 이 거리 안(수평)에 발이 있으면 밟은 것. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Trail", meta = (ClampMin = "0", Units = "cm"))
	float Radius = 90.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Trail", meta = (ClampMin = "0", Units = "s"))
	float RevealDuration = 2.f;

	UPROPERTY(EditDefaultsOnly, Category = "Trail|Effects")
	TSubclassOf<AWDLightningBolt> BoltClass;

protected:
	virtual void BeginPlay() override;

private:
	void Record();
	void RevealSteppers();
	void UpdateBolt();

	UFUNCTION()
	void OnRep_Points();

	/** 바닥에서 조금 띄운 발자취. */
	UPROPERTY(ReplicatedUsing = OnRep_Points)
	TArray<FVector_NetQuantize> Points;

	TWeakObjectPtr<AWDCharacter> User;
	uint8 UserTeam = 255;
	double StartTime = 0.0;
	FTimerHandle RecordTimer;
	FTimerHandle RevealTimer;

	UPROPERTY(Transient)
	TObjectPtr<AWDLightningBolt> Bolt;
};
