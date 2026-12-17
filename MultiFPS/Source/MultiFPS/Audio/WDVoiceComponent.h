// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "WDVoiceComponent.generated.h"

class AWDWeapon;
class UAudioComponent;
struct FWDVoiceLine;

/** 무엇 때문에 말하는지. 줄은 요원 데이터에서 찾는다. */
UENUM()
enum class EWDVoiceEvent : uint8
{
	/** 능력 사용. 번호는 요원 능력 번호(FWDAgentAbility::VoiceLines). */
	Ability,
	/** 죽음(UWDAgentDefinition::DeathLines). */
	Death,
	/** 맞음(UWDAgentDefinition::HurtLines). 무전이 아니라 몸에서 나는 소리. */
	Hurt,
};

/**
 * 요원 대사. 플레이어 상태에 붙는다(항상 모두에게 복제되므로 멀리 있는 팀원에게도 무전처럼 간다).
 * 서버가 능력 사용을 보고 줄을 골라 모두에게 보내고, 각 머신이 듣는 사람과의 관계로 재생한다:
 * 나 · 팀원은 거리 무관 2D + 자막, 적은 그 몸에서 감쇠(UWDAudioSettings::EnemyVoiceAttenuation),
 * 궁극기는 적도 2D + 자막. 대사 내용은 요원 데이터(능력은 FWDAgentAbility::VoiceLines, 죽음은 DeathLines).
 */
UCLASS(ClassGroup = (Audio))
class MULTIFPS_API UWDVoiceComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UWDVoiceComponent();

	/** 서버: 이 플레이어가 Weapon을 썼다(AWDWeapon::MulticastFired). 요원 능력이고 대사가 있으면 말한다. */
	void HandleAbilityUsed(const AWDWeapon& Weapon);

	/** 서버: 이 플레이어의 병사가 죽었다. 간격과 상관없이 말한다(하던 말은 끊는다). */
	void HandleDied();

	/** 서버: 죽지 않을 피해를 입었다. HurtMinDamage 이상이고 HurtInterval이 지났으면 신음한다. 능력 대사 간격과는 따로 센다. */
	void HandleHurt(float Damage);

	UPROPERTY(EditDefaultsOnly, Category = "Voice", meta = (ClampMin = "0"))
	float HurtMinDamage = 10.f;

	UPROPERTY(EditDefaultsOnly, Category = "Voice", meta = (ClampMin = "0", Units = "s"))
	float HurtInterval = 2.5f;

private:
	/** 서버: Lines 중 하나를 직전 줄을 피해 골라 모두에게 보낸다. Key는 직전 줄 기억용. */
	void Say(EWDVoiceEvent Event, uint8 Index, const TArray<FWDVoiceLine>& Lines, int32 Key);

	/** 이 플레이어 요원의 Event 줄들. 없으면 null. bOutLoud면 적에게도 2D + 자막(궁극기). */
	const TArray<FWDVoiceLine>* FindLines(EWDVoiceEvent Event, uint8 Index, bool& bOutLoud) const;

	UFUNCTION(NetMulticast, Reliable)
	void MulticastSay(EWDVoiceEvent Event, uint8 Index, uint8 LineIndex);

	/** 서버: 마지막으로 말한 시각. 궁극기가 아니면 UWDAudioSettings::MinVoiceInterval 안에는 말하지 않는다. */
	double LastLineTime = -1.0e9;

	/** 서버: 마지막 신음 시각. */
	double LastHurtTime = -1.0e9;

	/** 서버: 능력 번호(죽음은 -1) → 직전 줄. 같은 줄이 연달아 나오지 않게. */
	TMap<int32, int32> LastLines;

	/** 로컬: 재생 중인 이 사람의 대사. 새 대사가 오면 끊는다(한 사람은 한 번에 한 줄). */
	TWeakObjectPtr<UAudioComponent> CurrentVoice;
};
