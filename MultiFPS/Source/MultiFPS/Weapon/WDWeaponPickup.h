// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Weapon/WDWeapon.h"
#include "WDWeaponPickup.generated.h"

class AWDCharacter;
class USkeletalMeshComponent;
class USoundBase;
class USphereComponent;

/**
 * 바닥에 놓인 무기. 사망이나 버리기 키로 남은 탄과 함께 떨어진다. 줍는 키는 없고, 슬롯이 비어 있으면
 * 그 위를 걸어 줍는다. 구매 단계에 버리면 팀원에게 사 주는 방법이 된다. 게임 모드가 매 라운드 시작에 모두 치운다.
 */
UCLASS()
class MULTIFPS_API AWDWeaponPickup : public AActor
{
	GENERATED_BODY()

public:
	AWDWeaponPickup();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	/** 서버: Character가 Slot의 무기를 앞에(bInFront false면 발밑에) 버린다. 버릴 게 없으면 null. */
	static AWDWeaponPickup* Drop(AWDCharacter& Character, EWDWeaponSlot Slot, bool bInFront);

	/** Slot의 무기를 버릴 수 있는지: 주무기와 보조무기. */
	static bool CanDrop(EWDWeaponSlot Slot);

protected:
	virtual void BeginPlay() override;

private:
	/** 서버: Weapon으로 픽업을 채운다. */
	void Fill(const AWDWeapon& Weapon, const AActor* Dropper);
	/** 서버: Character가 무기를 빈 슬롯에 넣는다. */
	void GiveTo(AWDCharacter& Character);
	/** 무기의 3인칭 메시를 눕혀서 보여 준다. */
	void ApplyMesh();

	UFUNCTION()
	void OnRep_WeaponClass();

	UFUNCTION()
	void OnPickupOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor, UPrimitiveComponent* OtherComp,
		int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult);

	UPROPERTY(VisibleAnywhere, Category = "Pickup")
	TObjectPtr<USphereComponent> PickupArea;

	UPROPERTY(VisibleAnywhere, Category = "Pickup")
	TObjectPtr<USkeletalMeshComponent> Mesh;

	UPROPERTY(ReplicatedUsing = OnRep_WeaponClass)
	TSubclassOf<AWDWeapon> WeaponClass;

	/** 서버 전용: 무기에 남아 있던 탄. */
	int32 Ammo = 0;
	int32 ReserveAmmo = 0;

	/** 서버 전용: 버린 사람이 바로 다시 줍지 못하게 한다. */
	TWeakObjectPtr<const AActor> Dropper;
	double DropTime = 0.0;

	/** 버린 서버 시계. 막 버려진 것만 BeginPlay에서 떨어지는 소리를 낸다(늦게 보이게 된 것은 조용히). */
	UPROPERTY(Replicated)
	double DropServerTime = 0.0;

	/** 모든 머신: 누가 주웠다. 사라지기 직전에 보낸다. */
	UFUNCTION(NetMulticast, Reliable)
	void MulticastPickedUp();

	UPROPERTY(EditDefaultsOnly, Category = "Pickup")
	TObjectPtr<USoundBase> DropSound;

	UPROPERTY(EditDefaultsOnly, Category = "Pickup")
	TObjectPtr<USoundBase> PickupSound;
};
