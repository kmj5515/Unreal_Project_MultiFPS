// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "AttributeSet.h"
#include "AbilitySystemComponent.h"
#include "WDAttributeSet.generated.h"

/** DamageInstigator는 공격자의 어빌리티 시스템 소유자(플레이어면 PlayerState), DamageCauser는 공격한 액터. */
DECLARE_MULTICAST_DELEGATE_TwoParams(FWDOnOutOfHealth, AActor* /*DamageInstigator*/, AActor* /*DamageCauser*/);
DECLARE_MULTICAST_DELEGATE_ThreeParams(FWDOnDamaged, AActor* /*DamageInstigator*/, AActor* /*DamageCauser*/, float /*Damage*/);
/** Context에 출처가 있다: 피격(총알, 충격) 또는 원점(폭발). */
DECLARE_MULTICAST_DELEGATE_TwoParams(FWDOnDamageReceived, const FGameplayEffectContextHandle& /*Context*/, float /*Damage*/);

#define WD_ATTRIBUTE_ACCESSORS(ClassName, PropertyName) \
	GAMEPLAYATTRIBUTE_PROPERTY_GETTER(ClassName, PropertyName) \
	GAMEPLAYATTRIBUTE_VALUE_GETTER(PropertyName) \
	GAMEPLAYATTRIBUTE_VALUE_SETTER(PropertyName) \
	GAMEPLAYATTRIBUTE_VALUE_INITTER(PropertyName)

/**
 * 모든 플레이어가 공유하는 기본 생존 속성: 체력과 방어구. 피해는 IncomingDamage로 들어오며
 * 방어구가 체력보다 먼저 받는다.
 */
UCLASS()
class MULTIFPS_API UWDAttributeSet : public UAttributeSet
{
	GENERATED_BODY()

public:
	UWDAttributeSet();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void PreAttributeChange(const FGameplayAttribute& Attribute, float& NewValue) override;
	// 주기 · 즉시 효과는 기본값을 바꾸므로 같은 클램프가 필요하다
	virtual void PreAttributeBaseChange(const FGameplayAttribute& Attribute, float& NewValue) const override;
	virtual void PostAttributeChange(const FGameplayAttribute& Attribute, float OldValue, float NewValue) override;
	virtual void PostGameplayEffectExecute(const FGameplayEffectModCallbackData& Data) override;

	/** 서버: 효과가 Health를 0으로 만들었다. Health가 다시 0을 넘을 때까지 한 번만 발생한다. */
	FWDOnOutOfHealth OnOutOfHealth;

	/** 서버: 피해가 들어왔다. Damage는 방어구 몫까지 포함한 전체. OnOutOfHealth보다 먼저 방송한다. */
	FWDOnDamaged OnDamaged;

	/** 서버: OnDamaged와 같지만 효과 컨텍스트 전체를 넘긴다. */
	FWDOnDamageReceived OnDamageReceived;

	UPROPERTY(BlueprintReadOnly, ReplicatedUsing = OnRep_Health, Category = "Attributes|Health")
	FGameplayAttributeData Health;
	WD_ATTRIBUTE_ACCESSORS(UWDAttributeSet, Health)

	UPROPERTY(BlueprintReadOnly, ReplicatedUsing = OnRep_MaxHealth, Category = "Attributes|Health")
	FGameplayAttributeData MaxHealth;
	WD_ATTRIBUTE_ACCESSORS(UWDAttributeSet, MaxHealth)

	/** 다 쓸 때까지 Health보다 먼저 피해를 받는다. 구매 시간에 사며, 라운드를 살아남으면 유지된다. */
	UPROPERTY(BlueprintReadOnly, ReplicatedUsing = OnRep_Armor, Category = "Attributes|Armor")
	FGameplayAttributeData Armor;
	WD_ATTRIBUTE_ACCESSORS(UWDAttributeSet, Armor)

	/** 구매한 방어구: Armor의 시작 값. */
	UPROPERTY(BlueprintReadOnly, ReplicatedUsing = OnRep_MaxArmor, Category = "Attributes|Armor")
	FGameplayAttributeData MaxArmor;
	WD_ATTRIBUTE_ACCESSORS(UWDAttributeSet, MaxArmor)

	/** 메타 속성, 서버 전용: 효과가 주는 피해(UWDGameplayEffect_Damage). Armor와 Health에 나눠 적용된다. */
	UPROPERTY(BlueprintReadOnly, Category = "Attributes|Damage")
	FGameplayAttributeData IncomingDamage;
	WD_ATTRIBUTE_ACCESSORS(UWDAttributeSet, IncomingDamage)

protected:
	/** Health는 [0, MaxHealth], Armor는 [0, MaxArmor] 안에 둔다. */
	void ClampAttribute(const FGameplayAttribute& Attribute, float& NewValue) const;

	UFUNCTION()
	void OnRep_Health(const FGameplayAttributeData& OldValue);

	UFUNCTION()
	void OnRep_MaxHealth(const FGameplayAttributeData& OldValue);

	UFUNCTION()
	void OnRep_Armor(const FGameplayAttributeData& OldValue);

	UFUNCTION()
	void OnRep_MaxArmor(const FGameplayAttributeData& OldValue);

private:
	bool bOutOfHealth = false;
};
