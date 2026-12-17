// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Audio/WDVoiceLine.h"
#include "Engine/DataAsset.h"
#include "Weapon/WDWeapon.h"
#include "WDAgentDefinition.generated.h"

class USkeletalMesh;
class UStaticMesh;
class UTexture2D;

/** 3인칭 몸 외형. 초상화(Tools/Portraits/render_portraits.py)와 같은 조합을 넣는다. */
USTRUCT(BlueprintType)
struct FWDAgentAppearance
{
	GENERATED_BODY()

	/** 몸 메시의 포즈를 따라 그리는 부위(몸과 같은 스켈레톤). 비면 캐릭터 BP의 기본 몸을 그대로 그린다. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Appearance")
	TArray<TSoftObjectPtr<USkeletalMesh>> BodyParts;

	/** 머리 뼈에 붙는 모자 등. 원점이 기준 자세 머리 뼈 위치이고 방향은 컴포넌트 공간 그대로인 메시(Quantum SM_Cap_*). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Appearance")
	TSoftObjectPtr<UStaticMesh> Headwear;

	/**
	 * 부위 색(리니어). RGB가 그 부위의 평균 색이 되고 A는 섞는 정도(0이면 원래 텍스처, 1이면 이 색).
	 * 머티리얼 파라미터는 Tools/Character/add_recolor_params.py가 넣는다. 1인칭 팔 · 소매에도 같이 들어간다.
	 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Appearance|Colors")
	FLinearColor SkinTone = FLinearColor(1.f, 1.f, 1.f, 0.f);

	/** 셔츠. 흑백으로 바꾼 뒤 이 색을 입혀 주름 · 질감은 남는다. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Appearance|Colors")
	FLinearColor TopColor = FLinearColor(1.f, 1.f, 1.f, 0.f);

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Appearance|Colors")
	FLinearColor BottomColor = FLinearColor(1.f, 1.f, 1.f, 0.f);

	/** 조끼 · 모자 · 파우치 · 홀스터. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Appearance|Colors")
	FLinearColor GearColor = FLinearColor(1.f, 1.f, 1.f, 0.f);

	bool IsEmpty() const { return BodyParts.IsEmpty(); }
	bool HasColors() const { return SkinTone.A > 0.f || TopColor.A > 0.f || BottomColor.A > 0.f || GearColor.A > 0.f; }
};

/** 팀 안에서 요원이 맡는 역할. */
UENUM(BlueprintType)
enum class EWDAgentRole : uint8
{
	/** 선봉: 빠르게 움직이며 근접전을 한다. */
	Entry,
	/** 팀이 적과 마주치기 전에 적을 찾는다. */
	Recon,
	/** 연막과 섬광으로 맵을 갈라 팀이 진출하게 한다. */
	Strategist,
	/** 자리를 지키며 팀이 버티게 한다. */
	Guardian,
};

/** 요원 능력 하나: 능력 슬롯에 든 무기이며, 탄창 수가 충전 횟수다. */
USTRUCT(BlueprintType)
struct FWDAgentAbility
{
	GENERATED_BODY()

	/** 이 슬롯(AWDWeapon::Slot, 능력 슬롯 중 하나)으로 쓴다. MagazineSize가 최대 보유 충전 횟수다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ability")
	TSubclassOf<AWDWeapon> WeaponClass;

	/** 라운드 시작 시 살아 있는 모든 요원이 무료로 최소로 가지는 충전 횟수. 나머지는 Price로 산다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ability", meta = (ClampMin = "0"))
	int32 ChargesPerRound = 1;

	/** 구매 단계에 충전 1회 값(AWDGameMode::BuyAbilityCharge). 0이면 살 수 없다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ability", meta = (ClampMin = "0"))
	int32 Price = 0;

	/** 소모한 충전이 라운드 중 ChargesPerRound까지 돌아오는 데 걸리는 초. 0이면 다음 라운드까지 기다린다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ability", meta = (ClampMin = "0", Units = "s"))
	float RechargeTime = 0.f;

	/**
	 * 필요한 궁극기 포인트(AWDPlayerState::GetUltimatePoints): 매 라운드가 아니라 플레이어가 이 만큼 모았을 때
	 * 충전되고, 사용하면 전부 소모한다. 일반 능력은 0.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ability", meta = (ClampMin = "0"))
	int32 UltimateCost = 0;

	/** 이 능력을 쓸 때 요원이 하는 말(UWDVoiceComponent). 여러 개면 직전과 다른 것을 무작위로. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Voice")
	TArray<FWDVoiceLine> VoiceLines;
};

/**
 * 플레이 가능한 요원: 이름, 역할, 능력 슬롯에 든 능력. 라운드마다 충전 횟수를 ChargesPerRound까지 채우고,
 * 그 위는 구매 단계에 산다. 남은 충전은 죽어도 다음 라운드로 이어진다. 궁극기는 대신 궁극기 포인트로 충전된다.
 * 게임 모드가 모든 병사에게 소유 플레이어의 요원을 준다(AWDPlayerState::GetAgent).
 */
UCLASS(BlueprintType)
class MULTIFPS_API UWDAgentDefinition : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Agent")
	FText DisplayName;

	/** 요원 선택 화면용 플레이 스타일 한 줄 설명. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Agent")
	FText Description;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Agent")
	EWDAgentRole Role = EWDAgentRole::Strategist;

	/** 요원 선택 화면과 점수판에 쓰는 정사각형 이미지. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Agent")
	TSoftObjectPtr<UTexture2D> Portrait;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Agent")
	FWDAgentAppearance Appearance;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Agent")
	TArray<FWDAgentAbility> Abilities;

	/** 요원 선택 화면에서 이 요원을 고르면 그 사람에게만 나오는 한 줄(무작위). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Voice")
	TArray<FWDVoiceLine> SelectLines;

	/** 죽을 때 한 줄(UWDVoiceComponent::HandleDied, 팀원에겐 무전 · 적에겐 그 자리에서). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Voice")
	TArray<FWDVoiceLine> DeathLines;

	/** 맞았을 때 짧은 신음(UWDVoiceComponent::HandleHurt). 자막 없이, 나 말고는 그 몸에서 들린다. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Voice")
	TArray<FWDVoiceLine> HurtLines;

	/** Slot에 든 능력. 그 슬롯에 없으면 null. */
	const FWDAgentAbility* FindAbility(EWDWeaponSlot Slot) const;

	/** Weapon(능력 무기 인스턴스)이 이 요원의 몇 번째 능력인지. 아니면 INDEX_NONE. */
	int32 FindAbilityIndex(const AWDWeapon& Weapon) const;

	/** 궁극기 충전에 필요한 포인트. 궁극기가 없으면 0. */
	int32 GetUltimateCost() const;

	static FText GetRoleName(EWDAgentRole Role);

	/** 요원 색. 스킬 아이콘 빛과 같은 계열(돌격 노랑 · 전략 보라 · 수호 하늘색). */
	static FLinearColor GetRoleColor(EWDAgentRole Role);

#if WITH_EDITOR
	virtual EDataValidationResult IsDataValid(class FDataValidationContext& Context) const override;
#endif
};
