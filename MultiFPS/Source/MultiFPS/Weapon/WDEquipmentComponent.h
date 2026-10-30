// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "WDEquipmentComponent.generated.h"

class AWDCharacter;
class AWDWeapon;
class UWDLoadout;
enum class EWDWeaponSlot : uint8;

DECLARE_MULTICAST_DELEGATE_TwoParams(FWDOnWeaponChanged, AWDWeapon* /*NewWeapon*/, AWDWeapon* /*OldWeapon*/);

/**
 * 캐릭터의 무기 슬롯. 서버가 받은 로드아웃을 스폰하고 들고 있는 무기를 소유한다.
 * 소유 클라이언트는 즉시 전환하고 서버에 알린다.
 */
UCLASS(ClassGroup = (MultiFPS), meta = (BlueprintSpawnableComponent))
class MULTIFPS_API UWDEquipmentComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UWDEquipmentComponent();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	/** 서버: 지닌 것을 Loadout의 무기로 바꾸고 들 수 있는 첫 무기를 든다. */
	void GiveLoadout(const UWDLoadout* Loadout);

	/** 서버: 지닌 것을 Weapons(슬롯당 하나)로 바꾸고 들 수 있는 첫 무기를 든다. */
	void GiveWeapons(TConstArrayView<TSubclassOf<AWDWeapon>> WeaponClasses);

	/** 서버: 슬롯의 기존 무기 대신 WeaponClass의 새 무기를 넣고, bEquip이면 든다. */
	AWDWeapon* GiveWeapon(TSubclassOf<AWDWeapon> WeaponClass, bool bEquip = true);

	/** 서버: Slot의 무기를 빼고, 들고 있었다면 다른 무기를 든다. */
	void RemoveWeapon(EWDWeaponSlot Slot);

	AWDWeapon* GetWeapon(EWDWeaponSlot Slot) const;

	/** 소유 클라이언트 또는 서버: Slot(EWDWeaponSlot)의 무기를 든다. 슬롯이 비었거나 탄이 없거나 이미 들고 있으면 무시. */
	void EquipSlot(int32 Slot);

	/** 소유 클라이언트 또는 서버: 들 수 있는 다음(+1)/이전(-1) 무장을 든다. 끝에서 순환. */
	void CycleWeapon(int32 Direction);

	/** 소유 클라이언트 또는 서버: 마지막에 들었던 무장으로, 없으면 들 수 있는 첫 무장으로 돌아간다. */
	void EquipPreviousWeapon();

	AWDWeapon* GetCurrentWeapon() const { return CurrentWeapon; }
	const TArray<TObjectPtr<AWDWeapon>>& GetWeapons() const { return Weapons; }

	FWDOnWeaponChanged OnWeaponChanged;

	/** 지닌 것이 바뀌었다. 서버와 클라이언트 모두에서 발생. */
	FSimpleMulticastDelegate OnWeaponsChanged;

protected:
	UFUNCTION(Server, Reliable)
	void ServerEquipSlot(int32 Slot);

	UFUNCTION()
	void OnRep_Weapons();

	UFUNCTION()
	void OnRep_CurrentWeapon(AWDWeapon* OldWeapon);

	void SetCurrentWeapon(AWDWeapon* NewWeapon);

	/** 든 무기를 보이고 나머지를 숨기며 이전 무기의 재장전을 멈춘다. 모든 머신에서 실행. */
	void ApplyCurrentWeapon(AWDWeapon* OldWeapon);

	AWDCharacter* GetCharacter() const;

	/** Slot에 현재 무기가 아닌, 탄이 남은 무기가 있으면 true. */
	bool CanEquip(int32 Slot) const;

	/** 서버: Slot의 무기를 파괴한다. 들고 있으면 먼저 놓는다. */
	void ClearSlot(int32 Slot);

	/** EWDWeaponSlot마다 하나, 지닌 게 없으면 null. */
	UPROPERTY(ReplicatedUsing = OnRep_Weapons)
	TArray<TObjectPtr<AWDWeapon>> Weapons;

	/** 이 머신에서 마지막에 든 무장(WDWeaponSlots::IsArmament). */
	TWeakObjectPtr<AWDWeapon> PreviousWeapon;

	UPROPERTY(ReplicatedUsing = OnRep_CurrentWeapon)
	TObjectPtr<AWDWeapon> CurrentWeapon;
};
