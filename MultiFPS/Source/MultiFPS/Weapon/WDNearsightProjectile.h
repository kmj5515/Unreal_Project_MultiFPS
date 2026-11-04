// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Weapon/WDFlashProjectile.h"
#include "WDNearsightProjectile.generated.h"

class UAudioComponent;
class UNiagaraComponent;
class UNiagaraSystem;

/**
 * 최루탄(아틀라스 Q). 섬광처럼 던지고 터지지만(봇도 섬광처럼 던진다) 그 자리에 GasTime 동안 가스가 남는다.
 * 그동안 GasInterval마다 NearsightRadius 안에서 가스 중심과 직선 시야가 있는 적의 시야를 NearsightTime만큼 좁힌다
 * (AWDCharacter::Nearsight) — 가스를 벗어나도 NearsightTime 동안 남는다. 바라보는 방향과 상관없고 던진 팀은 안전하다.
 */
UCLASS()
class MULTIFPS_API AWDNearsightProjectile : public AWDFlashProjectile
{
	GENERATED_BODY()

public:
	AWDNearsightProjectile();

	UPROPERTY(EditDefaultsOnly, Category = "Projectile|Nearsight", meta = (ClampMin = "0", Units = "cm"))
	float NearsightRadius = 450.f;

	UPROPERTY(EditDefaultsOnly, Category = "Projectile|Nearsight", meta = (ClampMin = "0", Units = "s"))
	float NearsightTime = 1.5f;

	/** 가스가 남는 시간. 0이면 터질 때 한 번만. */
	UPROPERTY(EditDefaultsOnly, Category = "Projectile|Nearsight", meta = (ClampMin = "0", Units = "s"))
	float GasTime = 6.f;

	UPROPERTY(EditDefaultsOnly, Category = "Projectile|Nearsight", meta = (ClampMin = "0.1", Units = "s"))
	float GasInterval = 0.25f;

	/** 가스 모양. 모든 머신에서 터진 자리에 내고 GasTime 뒤 멈춘다(떠 있던 연기는 스스로 사라짐). */
	UPROPERTY(EditDefaultsOnly, Category = "Projectile|Nearsight")
	TObjectPtr<UNiagaraSystem> GasEffect;

	UPROPERTY(EditDefaultsOnly, Category = "Projectile|Nearsight", meta = (ClampMin = "0.01"))
	float GasEffectScale = 1.f;

	/** 가스가 남아 있는 동안 그 자리에서 나는 반복음. GasTime 뒤 잦아든다. 반복은 소리 에셋에서 켠다. */
	UPROPERTY(EditDefaultsOnly, Category = "Projectile|Nearsight")
	TObjectPtr<USoundBase> GasSound;

protected:
	virtual void Detonate() override;
	virtual void PlayDetonationEffects(const FVector& Origin) override;

private:
	/** 서버: 가스 안의 적에게 시야 좁힘을 건다. */
	void ApplyGas();

	FVector GasOrigin = FVector::ZeroVector;
	double GasEndTime = 0.0;
	FTimerHandle GasTimer;

	TWeakObjectPtr<UNiagaraComponent> GasComponent;
	TWeakObjectPtr<UAudioComponent> GasAudio;
	FTimerHandle GasEffectTimer;
};
