// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "Weapon/WDShotEffects.h"
#include "WDHighlight.generated.h"

class AWDCharacter;
class AWDPlayerState;
class AWDWeapon;
class UWDAgentDefinition;

/** 하이라이트 한 표본: 한 병사의 한 순간. 복제되므로 작게. */
USTRUCT()
struct FWDHighlightFrame
{
	GENERATED_BODY()

	/** 캡슐 바닥. 웅크려 캡슐이 줄어도 재생하는 몸(서 있는 캡슐)이 바닥에 붙게 발밑을 적는다. */
	UPROPERTY()
	FVector_NetQuantize Feet;

	/** FRotator::CompressAxisToShort. */
	UPROPERTY()
	uint16 Yaw = 0;

	UPROPERTY()
	uint16 Pitch = 0;

	/** WDHighlightFlags. */
	UPROPERTY()
	uint8 Flags = 0;

	/** FWDHighlightTrack::Weapons의 번호. NoWeapon이면 맨손. */
	UPROPERTY()
	uint8 Weapon = 0;
};

namespace WDHighlightFlags
{
	constexpr uint8 Crouched = 1 << 0;
	/** 1인칭 재생의 조준(확대 · 조준기 정렬)과 재장전 동작에 쓴다. */
	constexpr uint8 Aiming = 1 << 1;
	constexpr uint8 Reloading = 1 << 2;
}

/** 하이라이트에 나오는 한 병사. */
USTRUCT()
struct FWDHighlightTrack
{
	GENERATED_BODY()

	UPROPERTY()
	TObjectPtr<const UWDAgentDefinition> Agent;

	/** 이 장면에서 든 무기(능력 제외). 표본 · 사격이 번호로 가리킨다. */
	UPROPERTY()
	TArray<TSubclassOf<AWDWeapon>> Weapons;

	/** 클립 시작부터 SampleInterval마다. 장면 안에서 죽었으면 거기서 끝난다. */
	UPROPERTY()
	TArray<FWDHighlightFrame> Frames;
};

USTRUCT()
struct FWDHighlightShot
{
	GENERATED_BODY()

	/** 클립 시작부터(초). */
	UPROPERTY()
	float Time = 0.f;

	UPROPERTY()
	uint8 Track = 0;

	UPROPERTY()
	uint8 Weapon = 0;

	UPROPERTY()
	FWDShot Shot;
};

USTRUCT()
struct FWDHighlightKill
{
	GENERATED_BODY()

	UPROPERTY()
	float Time = 0.f;

	UPROPERTY()
	uint8 Victim = 0;

	/** 주인공(0번 트랙)이 죽였다. 화면에 처치 수를 세는 것. */
	UPROPERTY()
	bool bBySubject = false;

	UPROPERTY()
	bool bHeadshot = false;

	UPROPERTY()
	FVector_NetQuantizeNormal FallDirection;
};

/**
 * 한 선수의 명장면: 라운드 안 연속 처치 앞뒤 몇 초 동안 주변 병사의 위치 · 조준 · 사격 · 죽음.
 * 서버가 기록하고(UWDHighlightRecorder) 매치가 끝나면 MVP 것을 게임 상태로 복제해 각 화면이 다시 연기한다(AWDHighlightReplay).
 */
USTRUCT()
struct FWDHighlightClip
{
	GENERATED_BODY()

	UPROPERTY()
	TObjectPtr<AWDPlayerState> Player;

	UPROPERTY()
	int32 Round = 0;

	UPROPERTY()
	float SampleInterval = 0.1f;

	/** 클립 시각의 길이(초). 실제 재생은 처치 앞뒤를 느리게 해 더 길다(GetPlaybackLength). */
	UPROPERTY()
	float Duration = 0.f;

	/** 0번이 주인공. */
	UPROPERTY()
	TArray<FWDHighlightTrack> Tracks;

	/** 시간순. */
	UPROPERTY()
	TArray<FWDHighlightShot> Shots;

	/** 시간순. */
	UPROPERTY()
	TArray<FWDHighlightKill> Kills;

	/** 모든 화면이 이 서버 월드 시각에 재생을 시작한다. */
	UPROPERTY()
	double StartTime = -1.0;

	/** 장면을 고른 점수. 서버만. */
	UPROPERTY(NotReplicated)
	int32 Score = 0;

	static constexpr uint8 NoWeapon = MAX_uint8;

	bool IsValid() const { return Player && !Tracks.IsEmpty() && Duration > 0.f; }

	/** 클립 시각 Time의 재생 속도(1 = 제 속도). 주인공 처치 앞뒤만 느리다. */
	float GetPlayRate(float Time) const;

	/** 처음부터 끝까지 재생하는 데 걸리는 실제 시간(초). 서버가 결과 화면 시간을 이만큼 늘린다. */
	float GetPlaybackLength() const;
};

/**
 * 서버: 라운드마다 병사들의 움직임 · 사격 · 죽음을 적어 두고, 라운드가 끝나면 선수마다 그 라운드의 가장 좋은
 * 연속 처치 장면을 매치 최고 장면과 견줘 남긴다. 게임 모드가 라운드 시작 · 끝 · 죽음을, 무기가 사격을 알린다.
 * 표본은 라운드 동안만 SampleRate로(매 프레임 아님).
 */
UCLASS()
class MULTIFPS_API UWDHighlightRecorder : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Deinitialize() override;

	void BeginRound(int32 Round);
	/** 기록을 멈추고 장면을 고른다. Clutcher(혼자 남아 이긴 사람)의 장면은 점수를 더 준다. */
	void EndRound(const AWDPlayerState* Clutcher);
	bool IsRecording() const { return bRecording; }

	void RecordShot(AWDCharacter& Shooter, const AWDWeapon& Weapon, const FWDShot& Shot);
	void RecordDeath(AWDCharacter& Victim, const AWDPlayerState* Killer, bool bHeadshot);

	/** 매치에서 Player의 가장 좋은 장면. 처치가 없었으면 null. */
	const FWDHighlightClip* FindBestClip(const AWDPlayerState& Player) const;

private:
	struct FRoundTrack
	{
		TWeakObjectPtr<AWDCharacter> Character;
		TWeakObjectPtr<const AWDPlayerState> Player;
		const UWDAgentDefinition* Agent = nullptr;
		/** Frames[0]의 라운드 표본 번호. */
		int32 FirstSample = 0;
		/** Weapon은 Weapons의 번호. */
		TArray<FWDHighlightFrame> Frames;
		TArray<TSubclassOf<AWDWeapon>> Weapons;
		bool bDead = false;
	};
	struct FRoundShot
	{
		float Time = 0.f;
		int32 Track = INDEX_NONE;
		int32 Weapon = INDEX_NONE;
		FWDShot Shot;
	};
	struct FRoundDeath
	{
		float Time = 0.f;
		int32 Victim = INDEX_NONE;
		TWeakObjectPtr<const AWDPlayerState> Killer;
		bool bHeadshot = false;
		FVector FallDirection = FVector::ZeroVector;
	};

	void Sample();
	float GetRoundTime() const;
	int32 FindOrAddTrack(AWDCharacter& Character);
	int32 FindOrAddWeapon(FRoundTrack& Track, TSubclassOf<AWDWeapon> WeaponClass);
	/** Subject 트랙의 라운드 시각 [Start, End] 장면. */
	FWDHighlightClip BuildClip(int32 Subject, float Start, float End) const;

	TArray<FRoundTrack> Tracks;
	TArray<FRoundShot> Shots;
	TArray<FRoundDeath> Deaths;
	TMap<TWeakObjectPtr<const AWDPlayerState>, FWDHighlightClip> BestClips;
	FTimerHandle SampleTimer;
	double RoundStartTime = 0.0;
	int32 RoundNumber = 0;
	int32 NumSamples = 0;
	bool bRecording = false;
};
