// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "Templates/SubclassOf.h"
#include "WDAssetPreloadSubsystem.generated.h"

class AWDWeapon;
class UWDAgentDefinition;
struct FStreamableHandle;

/**
 * 경기 중에 쓸 소프트 참조 에셋을 월드가 끝날 때까지 미리 비동기로 읽어 붙잡아 둔다.
 * 경기 중 LoadSynchronous는 게임 스레드를 멈추고 디스크에서 읽는다(디스크 캐시가 빈 첫 실행이면 더 김).
 * 에셋을 아는 쪽이 아는 때(요원 명단 · 카탈로그를 받을 때, 폭탄이 생길 때)에 Preload로 넘기면
 * 나중의 LoadSynchronous는 읽힌 것을 바로 돌려준다. 핸들을 붙잡아 쓰는 액터가 없어도 GC가 내리지 않는다.
 */
UCLASS()
class MULTIFPS_API UWDAssetPreloadSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	/** 이미 넘긴 경로는 건너뛴다. 게임 월드가 아니면(에디터 · 쿡) 아무것도 안 한다. */
	static void Preload(const UObject* WorldContext, TArray<FSoftObjectPath> Paths);

	/** 외형 메시 · 초상화 · 능력 아이콘. */
	static void AddAgentAssets(const UWDAgentDefinition* Agent, TArray<FSoftObjectPath>& OutPaths);

	static void AddWeaponAssets(TSubclassOf<AWDWeapon> WeaponClass, TArray<FSoftObjectPath>& OutPaths);

	/** 읽기를 요청한 경로 수. */
	int32 GetRequestedCount() const { return Requested.Num(); }

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;
	virtual void Deinitialize() override;

private:
	TSet<FSoftObjectPath> Requested;
	TArray<TSharedPtr<FStreamableHandle>> Handles;
};
