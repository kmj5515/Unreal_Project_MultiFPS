// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "AttributeSet.h"
#include "AbilitySystemComponent.h"
#include "WDAttributeSet.generated.h"

/** DamageInstigator is the attacker's ability system owner (its PlayerState for players), DamageCauser the attacking actor. */
DECLARE_MULTICAST_DELEGATE_TwoParams(FWDOnOutOfHealth, AActor* /*DamageInstigator*/, AActor* /*DamageCauser*/);
DECLARE_MULTICAST_DELEGATE_ThreeParams(FWDOnDamaged, AActor* /*DamageInstigator*/, AActor* /*DamageCauser*/, float /*Damage*/);
/** Context holds where it came from: the hit (bullets, impacts) or the origin (explosions). */
DECLARE_MULTICAST_DELEGATE_TwoParams(FWDOnDamageReceived, const FGameplayEffectContextHandle& /*Context*/, float /*Damage*/);

#define WD_ATTRIBUTE_ACCESSORS(ClassName, PropertyName) \
	GAMEPLAYATTRIBUTE_PROPERTY_GETTER(ClassName, PropertyName) \
	GAMEPLAYATTRIBUTE_VALUE_GETTER(PropertyName) \
	GAMEPLAYATTRIBUTE_VALUE_SETTER(PropertyName) \
	GAMEPLAYATTRIBUTE_VALUE_INITTER(PropertyName)

/**
 * Core survival attributes shared by every player: health and stamina.
 */
UCLASS()
class MULTIFPS_API UWDAttributeSet : public UAttributeSet
{
	GENERATED_BODY()

public:
	UWDAttributeSet();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void PreAttributeChange(const FGameplayAttribute& Attribute, float& NewValue) override;
	// Periodic and instant effects change the base value, so it needs the same clamp
	virtual void PreAttributeBaseChange(const FGameplayAttribute& Attribute, float& NewValue) const override;
	virtual void PostAttributeChange(const FGameplayAttribute& Attribute, float OldValue, float NewValue) override;
	virtual void PostGameplayEffectExecute(const FGameplayEffectModCallbackData& Data) override;

	/** Server: an effect brought Health to 0. Fires once until Health is above 0 again. */
	FWDOnOutOfHealth OnOutOfHealth;

	/** Server: an effect lowered Health. Broadcast before OnOutOfHealth. */
	FWDOnDamaged OnDamaged;

	/** Server: the same as OnDamaged, with the whole effect context. */
	FWDOnDamageReceived OnDamageReceived;

	UPROPERTY(BlueprintReadOnly, ReplicatedUsing = OnRep_Health, Category = "Attributes|Health")
	FGameplayAttributeData Health;
	WD_ATTRIBUTE_ACCESSORS(UWDAttributeSet, Health)

	UPROPERTY(BlueprintReadOnly, ReplicatedUsing = OnRep_MaxHealth, Category = "Attributes|Health")
	FGameplayAttributeData MaxHealth;
	WD_ATTRIBUTE_ACCESSORS(UWDAttributeSet, MaxHealth)

	UPROPERTY(BlueprintReadOnly, ReplicatedUsing = OnRep_Stamina, Category = "Attributes|Stamina")
	FGameplayAttributeData Stamina;
	WD_ATTRIBUTE_ACCESSORS(UWDAttributeSet, Stamina)

	UPROPERTY(BlueprintReadOnly, ReplicatedUsing = OnRep_MaxStamina, Category = "Attributes|Stamina")
	FGameplayAttributeData MaxStamina;
	WD_ATTRIBUTE_ACCESSORS(UWDAttributeSet, MaxStamina)

protected:
	/** Keeps Health and Stamina inside [0, Max]. */
	void ClampAttribute(const FGameplayAttribute& Attribute, float& NewValue) const;

	UFUNCTION()
	void OnRep_Health(const FGameplayAttributeData& OldValue);

	UFUNCTION()
	void OnRep_MaxHealth(const FGameplayAttributeData& OldValue);

	UFUNCTION()
	void OnRep_Stamina(const FGameplayAttributeData& OldValue);

	UFUNCTION()
	void OnRep_MaxStamina(const FGameplayAttributeData& OldValue);

private:
	bool bOutOfHealth = false;
};
