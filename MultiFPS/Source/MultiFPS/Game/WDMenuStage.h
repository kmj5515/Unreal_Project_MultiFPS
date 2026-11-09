// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "WDMenuStage.generated.h"

class AGameStateBase;
class AWDCharacter;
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
};

/**
 * 메뉴 맵의 배경 무대: 자리(Slots)마다 요원 캐릭터를 세워 숨 쉬게 하고, 메뉴 HUD가 이 액터의 카메라로 화면을 잡는다.
 * 캐릭터는 각 기기가 자기 화면용으로만 세운다(복제 안 함, 데디 서버는 안 세움). 조명 · 바닥은 맵에 둔다.
 */
UCLASS()
class MULTIFPS_API AWDMenuStage : public AActor
{
	GENERATED_BODY()

public:
	AWDMenuStage();

	/** 맵에 무대가 있으면 그 카메라로 화면을 잡는다. */
	static void ViewFromStage(APlayerController* Controller);

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	UPROPERTY(VisibleAnywhere, Category = "Stage")
	TObjectPtr<UCameraComponent> Camera;

	UPROPERTY(EditAnywhere, Category = "Stage")
	EWDMenuStageLineup Lineup = EWDMenuStageLineup::Showroom;

	/** 액터 기준 발밑 위치 · 방향. 0번이 주인공(로비에서는 나), 앞(+X)이 카메라 쪽. */
	UPROPERTY(EditAnywhere, Category = "Stage", meta = (MakeEditWidget))
	TArray<FTransform> Slots;

	UPROPERTY(EditAnywhere, Category = "Stage", meta = (ClampMin = "1", EditCondition = "Lineup == EWDMenuStageLineup::Showroom"))
	int32 ShowroomCount = 3;

	/** 몸 메시 · 클립이 설정된 캐릭터 BP. */
	UPROPERTY(EditAnywhere, Category = "Stage")
	TSoftClassPtr<AWDCharacter> CharacterClass;

	/** 자리 순서대로 돌려 입힌다. */
	UPROPERTY(EditAnywhere, Category = "Stage")
	TArray<TSoftObjectPtr<UWDAgentDefinition>> Agents;

	/** 자리 순서대로 돌려 들린다. 비면 맨손. */
	UPROPERTY(EditAnywhere, Category = "Stage")
	TArray<TSoftClassPtr<AWDWeapon>> Weapons;

private:
	void WatchGameState(AGameStateBase* NewGameState);
	/** 지금 세울 인원 수(앞 자리부터). */
	int32 CountLineup() const;
	void RefreshLineup();
	AWDCharacter* SpawnModel(int32 SlotIndex);

	UPROPERTY(Transient)
	TArray<TObjectPtr<AWDCharacter>> Models;

	TWeakObjectPtr<AWDLobbyGameState> LobbyState;
	FDelegateHandle GameStateSetHandle;
};
