// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "WDSurgeCueComponent.generated.h"

class AWDCharacter;
class UMaterialInterface;
class UStaticMesh;
class UStaticMeshComponent;

/**
 * 아드레날린(전류 폭주) 중 남에게 보이는 몸 둘레 효과: 주황 불티가 빠르게 위로 스친다. 본인은 1인칭을 가리므로 안 보이고
 * 화면 효과(UWDSurgeScreenWidget)를 본다. 캐릭터 OnSurgeChanged · OnDied로 켜고, 남은 시간 뒤 타이머로 끈다(틱 없음).
 * 메시 · 재질은 블루프린트에서(SourceArt/Warden/build_medical_fx.py) — 생성자에서 찾으면 재질을 다시 만들 때 루트라 멈춘다.
 */
UCLASS(ClassGroup = (WD), meta = (BlueprintSpawnableComponent))
class MULTIFPS_API UWDSurgeCueComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UWDSurgeCueComponent();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

protected:
	/** 재질이 정점을 움직이는 입자 메시(SM_AuraMotes). */
	UPROPERTY(EditDefaultsOnly, Category = "Effects")
	TObjectPtr<UStaticMesh> MotesMesh;

	UPROPERTY(EditDefaultsOnly, Category = "Effects")
	TObjectPtr<UMaterialInterface> MotesMaterial;

private:
	void HandleStateChanged(AWDCharacter* Character);
	void Refresh();

	UPROPERTY(Transient)
	TObjectPtr<UStaticMeshComponent> MotesComponent;

	FTimerHandle EndTimer;
};
