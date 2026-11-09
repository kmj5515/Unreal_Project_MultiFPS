// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "WDMenuStage.generated.h"

class AGameStateBase;
class AWDCharacter;
class AWDGameState;
class AWDLobbyGameState;
class AWDWeapon;
class APlayerController;
class UCameraComponent;
class UWDAgentDefinition;

UENUM()
enum class EWDMenuStageLineup : uint8
{
	/** 메인 메뉴: 요원 목록 앞에서부터 ShowroomCount명. */
	Showroom,
	/** 로비: 내 팀의 플레이어(나는 가운데) · 봇. 들고 나거나 팀을 옮기면 다시 세운다. */
	Lobby,
	/** 매치 맵: 요원 선택 동안엔 우리 팀(나는 가운데, 고른 요원)을 선택 화면 배경으로 세우고, 매치가 끝나면 이긴 팀(무승부면 내 팀)을 성적순으로(MVP가 가운데) 세우고 카메라를 이리로 옮긴다. */
	Victory,
};

/**
 * 메뉴 · 결과 화면의 무대: 자리(Slots)마다 요원 캐릭터를 세워 숨 쉬게 하고, 이 액터의 카메라로 화면을 잡는다.
 * 캐릭터는 각 기기가 자기 화면용으로만 세운다(복제 안 함, 데디 서버는 안 세움). 조명 · 바닥은 맵에 둔다.
 */
UCLASS()
class MULTIFPS_API AWDMenuStage : public AActor
{
	GENERATED_BODY()

public:
	AWDMenuStage();

	/** 맵에서 Lineup인 첫 무대. */
	static AWDMenuStage* FindStage(const UWorld* World, EWDMenuStageLineup InLineup);

	/** 맵에 메뉴 무대(메인 메뉴 · 로비)가 있으면 그 카메라로 화면을 잡는다. */
	static void ViewFromStage(APlayerController* Controller);

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	UPROPERTY(VisibleAnywhere, Category = "Stage")
	TObjectPtr<UCameraComponent> Camera;

	UPROPERTY(EditAnywhere, Category = "Stage")
	EWDMenuStageLineup Lineup = EWDMenuStageLineup::Showroom;

	/** 액터 기준 발밑 위치 · 방향. 0번이 주인공(로비에서는 나, 결과에서는 MVP), 앞(+X)이 카메라 쪽. */
	UPROPERTY(EditAnywhere, Category = "Stage", meta = (MakeEditWidget))
	TArray<FTransform> Slots;

	UPROPERTY(EditAnywhere, Category = "Stage", meta = (ClampMin = "1", EditCondition = "Lineup == EWDMenuStageLineup::Showroom"))
	int32 ShowroomCount = 3;

	/** 결과 화면으로 카메라가 넘어가는 시간(초). */
	UPROPERTY(EditAnywhere, Category = "Stage", meta = (Units = "s", ClampMin = "0", EditCondition = "Lineup == EWDMenuStageLineup::Victory"))
	float VictoryBlendTime = 1.5f;

	/** 몸 메시 · 클립이 설정된 캐릭터 BP. */
	UPROPERTY(EditAnywhere, Category = "Stage")
	TSoftClassPtr<AWDCharacter> CharacterClass;

	/** 자리 순서대로 돌려 입힌다. 비면 요원 명단(UWDAgentSettings). 로비 · 결과 화면에서는 요원을 안 고른 사람 · 봇에게만. */
	UPROPERTY(EditAnywhere, Category = "Stage")
	TArray<TSoftObjectPtr<UWDAgentDefinition>> Agents;

	/** 자리 순서대로 돌려 들린다. 비면 맨손. 결과 화면에서는 주무기 · 보조무기가 없는 플레이어에게만. */
	UPROPERTY(EditAnywhere, Category = "Stage")
	TArray<TSoftClassPtr<AWDWeapon>> Weapons;

	/** 로비 · 결과 화면에서 머리 위에 이름을 띄운다. */
	UPROPERTY(EditAnywhere, Category = "Stage", meta = (EditCondition = "Lineup != EWDMenuStageLineup::Showroom"))
	bool bShowNames = true;

	/** 모두 같은 박자로 숨 쉬면 어색해 자리마다 대기 동작 속도를 1 ± 이만큼 무작위로. */
	UPROPERTY(EditAnywhere, Category = "Stage", meta = (ClampMin = "0", ClampMax = "0.5"))
	float IdleRateJitter = 0.12f;

private:
	/** 한 자리에 세울 사람. */
	struct FMember
	{
		const UWDAgentDefinition* Agent = nullptr;
		TSubclassOf<AWDWeapon> Weapon;
		/** 머리 위 이름. 비면 안 띄움(메인 메뉴). */
		FText Name;
		bool bLocal = false;
	};

	void WatchGameState(AGameStateBase* NewGameState);
	/** 지금 세울 사람들(앞 자리부터). */
	TArray<FMember> GatherLineup() const;
	FMember GetDefaultMember(int32 SlotIndex) const;
	void RefreshLineup();
	void HandleMatchPhaseChanged(AWDGameState* ChangedGameState);
	void HandleMatchAgentsChanged(AWDGameState* ChangedGameState);
	AWDCharacter* SpawnModel(int32 SlotIndex);
	void SetNameplate(AWDCharacter& Model, const FMember& Member);

	UPROPERTY(Transient)
	TArray<TObjectPtr<AWDCharacter>> Models;

	TWeakObjectPtr<AWDLobbyGameState> LobbyState;
	TWeakObjectPtr<AWDGameState> MatchGameState;
	FDelegateHandle GameStateSetHandle;
	/** 결과 화면을 이미 띄웠다. 매치가 끝난 뒤엔 다시 세우지 않는다. */
	bool bVictoryShown = false;
	/** 요원 선택 동안 우리 팀을 세워 두었다(뷰 타깃이 이 무대). */
	bool bAgentSelectShown = false;
};
