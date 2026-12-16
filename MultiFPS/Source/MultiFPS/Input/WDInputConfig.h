// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "WDInputConfig.generated.h"

class UInputAction;
class UInputMappingContext;

/**
 * 조종 대상 한 종류의 입력: 조종하는 동안 추가하는 매핑 컨텍스트와 코드가 바인딩하는 액션.
 * 키는 매핑 컨텍스트 에셋에 있어 키를 바꿔도 코드 수정이 필요 없다.
 */
UCLASS(Abstract, BlueprintType)
class MULTIFPS_API UWDInputConfig : public UDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditDefaultsOnly, Category = "Input")
	TObjectPtr<UInputMappingContext> MappingContext;
};

UCLASS()
class MULTIFPS_API UWDCharacterInputConfig : public UWDInputConfig
{
	GENERATED_BODY()

public:
	UPROPERTY(EditDefaultsOnly, Category = "Input|Movement")
	TObjectPtr<UInputAction> MoveAction;

	UPROPERTY(EditDefaultsOnly, Category = "Input|Movement")
	TObjectPtr<UInputAction> LookAction;

	UPROPERTY(EditDefaultsOnly, Category = "Input|Movement")
	TObjectPtr<UInputAction> JumpAction;

	/** 누르는 동안 느리고 조용하게 걷는다. */
	UPROPERTY(EditDefaultsOnly, Category = "Input|Movement")
	TObjectPtr<UInputAction> WalkAction;

	UPROPERTY(EditDefaultsOnly, Category = "Input|Movement")
	TObjectPtr<UInputAction> CrouchAction;

	UPROPERTY(EditDefaultsOnly, Category = "Input|Weapon")
	TObjectPtr<UInputAction> FireAction;

	UPROPERTY(EditDefaultsOnly, Category = "Input|Weapon")
	TObjectPtr<UInputAction> AimAction;

	UPROPERTY(EditDefaultsOnly, Category = "Input|Weapon")
	TObjectPtr<UInputAction> ReloadAction;

	/** 든 무기를 1인칭으로 살펴본다(보기만, 복제 안 함). */
	UPROPERTY(EditDefaultsOnly, Category = "Input|Weapon")
	TObjectPtr<UInputAction> InspectAction;

	/** 축: 부호로 다음 · 이전 무기를 고른다. */
	UPROPERTY(EditDefaultsOnly, Category = "Input|Weapon")
	TObjectPtr<UInputAction> CycleWeaponAction;
};

UCLASS()
class MULTIFPS_API UWDPlayerInputConfig : public UWDInputConfig
{
	GENERATED_BODY()

public:
	/** 사용 키. 누르고 있으면 폭탄을 해체한다. */
	UPROPERTY(EditDefaultsOnly, Category = "Input")
	TObjectPtr<UInputAction> InteractAction;

	/** 든 무기나 폭탄을 버린다. */
	UPROPERTY(EditDefaultsOnly, Category = "Input")
	TObjectPtr<UInputAction> DropAction;

	/** 누르는 동안 점수판을 보인다. */
	UPROPERTY(EditDefaultsOnly, Category = "Input")
	TObjectPtr<UInputAction> ScoreboardAction;

	/** 구매 메뉴를 열고 닫는다. */
	UPROPERTY(EditDefaultsOnly, Category = "Input")
	TObjectPtr<UInputAction> ShopAction;

	/** 맵을 열고 닫는다. */
	UPROPERTY(EditDefaultsOnly, Category = "Input")
	TObjectPtr<UInputAction> MapAction;

	/** 플레이어가 보는 대상을 팀에 핑으로 알린다. */
	UPROPERTY(EditDefaultsOnly, Category = "Input")
	TObjectPtr<UInputAction> PingAction;

	/** 프레임레이트와 타이밍 오버레이를 켜고 끈다. */
	UPROPERTY(EditDefaultsOnly, Category = "Input")
	TObjectPtr<UInputAction> DebugStatsAction;

	/** 누르는 동안 내 요원의 능력 설명을 보인다. */
	UPROPERTY(EditDefaultsOnly, Category = "Input")
	TObjectPtr<UInputAction> AbilityHelpAction;

	/** 채팅창을 연다. */
	UPROPERTY(EditDefaultsOnly, Category = "Input")
	TObjectPtr<UInputAction> ChatAction;

	/** 게임 메뉴(설정, 매치 나가기)를 열고 닫는다. */
	UPROPERTY(EditDefaultsOnly, Category = "Input")
	TObjectPtr<UInputAction> MenuAction;

	/** EWDWeaponSlot마다 액션 하나, 슬롯 순서대로: 팔, 폭탄, 능력. */
	UPROPERTY(EditDefaultsOnly, Category = "Input")
	TArray<TObjectPtr<UInputAction>> SlotActions;
};

