// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "GenericTeamAgentInterface.h"
#include "WDProjectile.generated.h"

class AWDWeapon;
class UAbilitySystemComponent;
class UAudioComponent;
class UParticleSystem;
class UParticleSystemComponent;
class UProjectileMovementComponent;
class USoundBase;
class USphereComponent;
class UStaticMeshComponent;

/**
 * 던진 수류탄이나 발사된 탄. 서버가 스폰하고 비행을 시뮬레이션하며, 클라이언트는 복제된 이동을 본다.
 * 퓨즈가 다하거나 bDetonateOnImpact면 충돌 시 터진다. 터진 뒤 동작은 하위 클래스가 정한다(폭발, 연막, 섬광).
 *
 * 블루프린트 하위 클래스(Content/Blueprints/Weapons)에서 메시, 궤적, 이펙트와 ProjectileMovement 컴포넌트의
 * 비행 설정(튕김, 중력)을 정한다.
 */
UCLASS(Abstract)
class MULTIFPS_API AWDProjectile : public AActor
{
	GENERATED_BODY()

public:
	AWDProjectile();

	virtual void PostInitializeComponents() override;
	virtual void BeginPlay() override;
	virtual void PostNetReceiveVelocity(const FVector& NewVelocity) override;

	/** 서버, 지연 스폰부터 FinishSpawning 사이: 누가, 무엇으로, 얼마나 빠르게 발사했는지. */
	void InitLaunch(UAbilitySystemComponent* InSourceAbilitySystem, const AWDWeapon* InSourceWeapon, const FVector& Velocity);

	/** 발사한 무기. 킬피드에 이 이름이 나온다. */
	TSubclassOf<AWDWeapon> GetSourceWeaponClass() const { return SourceWeaponClass; }

	/** 던질 곳을 조준하기 위한 비행 설정(중력 등). */
	const UProjectileMovementComponent* GetProjectileMovement() const { return ProjectileMovement; }

	/** 발사 후 이 시간이 지나면, 그 전에 터지지 않은 경우 폭발한다. */
	UPROPERTY(EditDefaultsOnly, Category = "Projectile", meta = (ClampMin = "0", Units = "s"))
	float FuseTime = 3.5f;

	/** 로켓처럼 퓨즈가 다할 때까지 튕기지 않고 처음 닿은 것에서 폭발한다. */
	UPROPERTY(EditDefaultsOnly, Category = "Projectile")
	bool bDetonateOnImpact = false;

	/** 캐릭터를 통과하지 않고 맞는다. */
	UPROPERTY(EditDefaultsOnly, Category = "Projectile")
	bool bHitCharacters = false;

	/** 터지는 곳에서 재생. */
	UPROPERTY(EditDefaultsOnly, Category = "Projectile|Effects")
	TObjectPtr<UParticleSystem> DetonationEffect;

	UPROPERTY(EditDefaultsOnly, Category = "Projectile|Effects")
	TObjectPtr<USoundBase> DetonationSound;

	UPROPERTY(EditDefaultsOnly, Category = "Projectile|Effects")
	TObjectPtr<USoundBase> BounceSound;

	/** 날아가는 동안 반복 재생. 예: 로켓 엔진. */
	UPROPERTY(EditDefaultsOnly, Category = "Projectile|Effects")
	TObjectPtr<USoundBase> FlightSound;

	/** 이보다 느린 튕김은 소리가 없어, 구르는 수류탄은 조용하다. */
	UPROPERTY(EditDefaultsOnly, Category = "Projectile|Effects", meta = (ClampMin = "0", Units = "cm/s"))
	float MinBounceSoundSpeed = 150.f;

protected:
	/** 서버, 한 번: 퓨즈가 다하거나 충돌했을 때. */
	virtual void Detonate() PURE_VIRTUAL(AWDProjectile::Detonate, );

	/** 서버: 모든 머신에서 PlayDetonationEffects를 재생한다. */
	UFUNCTION(NetMulticast, Reliable)
	void MulticastDetonated(FVector_NetQuantize Origin);

	/** 모든 머신: 비행, 궤적, 비행 소리를 멈추고 메시를 숨기며 폭발 이펙트와 소리를 재생한다. */
	virtual void PlayDetonationEffects(const FVector& Origin);

	/** 서버, 터지면 소모되는 투사체: 숨기고, 멀티캐스트가 나간 뒤 제거한다. */
	void Retire();

	/** 발사자의 것. 발사자 폰보다 오래 살도록 PlayerState에 있다. */
	UAbilitySystemComponent* GetSourceAbilitySystem() const { return SourceAbilitySystem.Get(); }
	FGenericTeamId GetSourceTeam() const { return SourceTeam; }

	UPROPERTY(VisibleAnywhere, Category = "Projectile")
	TObjectPtr<USphereComponent> Collision;

	UPROPERTY(VisibleAnywhere, Category = "Projectile")
	TObjectPtr<UStaticMeshComponent> Mesh;

	UPROPERTY(VisibleAnywhere, Category = "Projectile")
	TObjectPtr<UParticleSystemComponent> Trail;

	UPROPERTY(VisibleAnywhere, Category = "Projectile")
	TObjectPtr<UProjectileMovementComponent> ProjectileMovement;

private:
	/** 서버: Detonate를 한 번만 실행한다. */
	void TriggerDetonation();

	UFUNCTION()
	void OnBounce(const FHitResult& ImpactResult, const FVector& ImpactVelocity);

	UFUNCTION()
	void OnStop(const FHitResult& ImpactResult);

	TWeakObjectPtr<UAbilitySystemComponent> SourceAbilitySystem;
	FGenericTeamId SourceTeam = FGenericTeamId::NoTeam;
	TSubclassOf<AWDWeapon> SourceWeaponClass;

	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> FlightAudio;

	FTimerHandle FuseTimer;
	bool bDetonated = false;
};
