// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/SaveGame.h"
#include "Progression/WDProgressionTypes.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "WDProfileSubsystem.generated.h"

class AWDPlayerState;

DECLARE_MULTICAST_DELEGATE(FWDOnProfileChanged);

/** 프로필 저장소. 로컬은 세이브 게임이며 백엔드가 생기면 이 뒤에서 대체한다. */
class IWDProfileStore
{
public:
	virtual ~IWDProfileStore() = default;

	/** 저장된 프로필. 아직 없으면 false. */
	virtual bool Load(FWDPlayerProfile& OutProfile) = 0;
	virtual void Save(const FWDPlayerProfile& Profile) = 0;
};

/** 로컬 프로필 저장소의 파일. */
UCLASS()
class MULTIFPS_API UWDProfileSaveGame : public USaveGame
{
	GENERATED_BODY()

public:
	UPROPERTY()
	FWDPlayerProfile Profile;
};

/**
 * 로컬 플레이어의 프로필: 이름, 경험치, 기록. 게임 시작 때 불러오고 접속하는 모든 서버에 보낸다(AWDPlayerController).
 * 서버는 매치에서 번 것을 플레이어의 AWDPlayerState에 센다. 그것이 복제되면 RecordMatchProgress가
 * 새로 늘어난 것을 프로필에 더하므로 일찍 나가도 번 것은 남는다.
 * 변경 몇 초 뒤, 매치가 끝날 때, 종료할 때 저장한다.
 */
UCLASS()
class MULTIFPS_API UWDProfileSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	static UWDProfileSubsystem* Get(const UObject* WorldContextObject);

	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	const FWDPlayerProfile& GetProfile() const { return Profile; }
	int32 GetLevel() const { return WDProgression::GetLevel(Profile.Experience); }

	/** 정리된 값. 다음에 접속하는 게임부터 적용된다. */
	void SetDisplayName(const FString& Name);

	/** 소유 클라이언트: 지난 호출 이후 서버가 PlayerState에 센 것을 더한다. */
	void RecordMatchProgress(const AWDPlayerState& PlayerState);

	/** 프로필이 바뀔 때마다 발생한다. */
	FWDOnProfileChanged OnProfileChanged;

private:
	void Changed(bool bSaveNow);
	void SaveNow();

	TUniquePtr<IWDProfileStore> Store;
	FWDPlayerProfile Profile;

	/** RecordMatchProgress가 RecordedState에서 이미 더한 것. */
	TWeakObjectPtr<const AWDPlayerState> RecordedState;
	FWDMatchProgress RecordedProgress;
	int32 RecordedKills = 0;
	int32 RecordedDeaths = 0;

	FTimerHandle SaveTimer;
};
