// Copyright Epic Games, Inc. All Rights Reserved.

#include "Game/WDHighlight.h"
#include "AbilitySystem/WDGameplayTags.h"
#include "AbilitySystemComponent.h"
#include "Character/WDCharacter.h"
#include "Components/CapsuleComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Player/WDPlayerState.h"
#include "TimerManager.h"
#include "Weapon/WDEquipmentComponent.h"
#include "Weapon/WDWeapon.h"

namespace WDHighlight
{
	/** 초당 표본. 재생은 사이를 보간한다. 복제 크기와 맞바꾼다. */
	constexpr float SampleRate = 12.f;
	/** 처치 사이가 이보다 길면 다른 장면. */
	constexpr float ChainGap = 6.f;
	/** 한 장면의 첫 처치 ~ 마지막 처치 최대 간격. 넘으면 끊는다(클립이 너무 길지 않게). */
	constexpr float MaxChainSpan = 9.f;
	/** 첫 처치 앞, 마지막 처치 뒤로 보여 줄 시간. */
	constexpr float LeadIn = 2.5f;
	constexpr float Tail = 1.75f;
	/** 주인공과 이만큼 가까이 온 병사까지 장면에 넣는다(cm). 처치당한 적은 거리와 상관없이 넣는다. */
	constexpr float NearbyDistance = 3500.f;
	constexpr int32 MaxTracks = 8;
	/** 주인공 처치 앞뒤 느린 구간(클립 초)과 그 속도. */
	constexpr float SlowBefore = 0.2f;
	constexpr float SlowAfter = 0.7f;
	constexpr float SlowRate = 0.35f;

	constexpr int32 KillScore = 100;
	constexpr int32 HeadshotScore = 40;
	/** 처치가 하나 늘 때마다 더하는 연속 처치 가산. */
	constexpr int32 MultiKillScore = 80;
	constexpr int32 ClutchScore = 150;
}

float FWDHighlightClip::GetPlayRate(float Time) const
{
	for (const FWDHighlightKill& Kill : Kills)
	{
		if (Kill.bBySubject && Time >= Kill.Time - WDHighlight::SlowBefore && Time <= Kill.Time + WDHighlight::SlowAfter)
		{
			return WDHighlight::SlowRate;
		}
	}
	return 1.f;
}

float FWDHighlightClip::GetPlaybackLength() const
{
	// 재생기(AWDHighlightReplay)와 같은 식으로 잘게 더한다
	constexpr float Step = 0.02f;
	float Length = 0.f;
	for (float Time = 0.f; Time < Duration; Time += Step)
	{
		Length += FMath::Min(Step, Duration - Time) / GetPlayRate(Time);
	}
	return Length;
}

bool UWDHighlightRecorder::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* World = Cast<UWorld>(Outer);
	return World && World->IsGameWorld() && Super::ShouldCreateSubsystem(Outer);
}

void UWDHighlightRecorder::Deinitialize()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(SampleTimer);
	}
	Super::Deinitialize();
}

void UWDHighlightRecorder::BeginRound(int32 Round)
{
	Tracks.Reset();
	Shots.Reset();
	Deaths.Reset();
	NumSamples = 0;
	RoundNumber = Round;
	RoundStartTime = GetWorld()->GetTimeSeconds();
	bRecording = true;
	GetWorld()->GetTimerManager().SetTimer(SampleTimer, FTimerDelegate::CreateUObject(this, &ThisClass::Sample), 1.f / WDHighlight::SampleRate, true);
	Sample();
}

float UWDHighlightRecorder::GetRoundTime() const
{
	return static_cast<float>(GetWorld()->GetTimeSeconds() - RoundStartTime);
}

int32 UWDHighlightRecorder::FindOrAddTrack(AWDCharacter& Character)
{
	const int32 Found = Tracks.IndexOfByPredicate([&Character](const FRoundTrack& Track) { return Track.Character.Get() == &Character; });
	if (Found != INDEX_NONE)
	{
		return Found;
	}
	FRoundTrack& Track = Tracks.AddDefaulted_GetRef();
	Track.Character = &Character;
	const AWDPlayerState* Player = Character.GetPlayerState<AWDPlayerState>();
	Track.Player = Player;
	Track.Agent = Player ? Player->GetAgent() : nullptr;
	Track.FirstSample = NumSamples;
	return Tracks.Num() - 1;
}

int32 UWDHighlightRecorder::FindOrAddWeapon(FRoundTrack& Track, TSubclassOf<AWDWeapon> WeaponClass)
{
	const int32 Index = Track.Weapons.AddUnique(WeaponClass);
	return Index < FWDHighlightClip::NoWeapon ? Index : INDEX_NONE;
}

void UWDHighlightRecorder::Sample()
{
	for (TActorIterator<AWDCharacter> It(GetWorld()); It; ++It)
	{
		AWDCharacter* Character = *It;
		const AWDPlayerState* Player = Character->GetPlayerState<AWDPlayerState>();
		if (Character->IsDead() || !Player || Player->GetTeamIndex() == INDEX_NONE)
		{
			continue;
		}
		FRoundTrack& Track = Tracks[FindOrAddTrack(*Character)];
		// 표본이 비면 보간이 어긋난다. 살아 있는 동안 매번 적으므로 FirstSample 뒤로 빈 칸이 없다
		if (Track.FirstSample + Track.Frames.Num() != NumSamples)
		{
			continue;
		}

		FWDHighlightFrame& Frame = Track.Frames.AddDefaulted_GetRef();
		Frame.Feet = Character->GetActorLocation() - FVector(0.f, 0.f, Character->GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
		Frame.Yaw = FRotator::CompressAxisToShort(Character->GetActorRotation().Yaw);
		Frame.Pitch = FRotator::CompressAxisToShort(Character->GetBaseAimRotation().Pitch);
		const UAbilitySystemComponent* AbilitySystem = Character->GetAbilitySystemComponent();
		Frame.Flags = (Character->bIsCrouched ? WDHighlightFlags::Crouched : 0)
			| (Character->IsAiming() ? WDHighlightFlags::Aiming : 0)
			| (AbilitySystem && AbilitySystem->HasMatchingGameplayTag(WDGameplayTags::State_Reloading) ? WDHighlightFlags::Reloading : 0);
		// 능력(수류탄 · 장치)은 재생하지 않으므로 그 동안은 앞서 든 무기를 그대로 든다
		const AWDWeapon* Weapon = Character->GetEquipment()->GetCurrentWeapon();
		const int32 WeaponIndex = Weapon && !WDWeaponSlots::IsAbility(Weapon->Slot) ? FindOrAddWeapon(Track, Weapon->GetClass()) : INDEX_NONE;
		const uint8 Previous = Track.Frames.Num() > 1 ? Track.Frames.Last(1).Weapon : FWDHighlightClip::NoWeapon;
		Frame.Weapon = WeaponIndex != INDEX_NONE ? static_cast<uint8>(WeaponIndex) : Previous;
	}
	++NumSamples;
}

void UWDHighlightRecorder::RecordShot(AWDCharacter& Shooter, const AWDWeapon& Weapon, const FWDShot& Shot)
{
	if (!bRecording || Shot.Directions.IsEmpty() || WDWeaponSlots::IsAbility(Weapon.Slot))
	{
		return;
	}
	const int32 TrackIndex = FindOrAddTrack(Shooter);
	FRoundShot& Recorded = Shots.AddDefaulted_GetRef();
	Recorded.Time = GetRoundTime();
	Recorded.Track = TrackIndex;
	Recorded.Weapon = FindOrAddWeapon(Tracks[TrackIndex], Weapon.GetClass());
	Recorded.Shot = Shot;
}

void UWDHighlightRecorder::RecordDeath(AWDCharacter& Victim, const AWDPlayerState* Killer, bool bHeadshot)
{
	if (!bRecording)
	{
		return;
	}
	const int32 TrackIndex = FindOrAddTrack(Victim);
	Tracks[TrackIndex].bDead = true;
	FRoundDeath& Death = Deaths.AddDefaulted_GetRef();
	Death.Time = GetRoundTime();
	Death.Victim = TrackIndex;
	Death.Killer = Killer;
	Death.bHeadshot = bHeadshot;
	Death.FallDirection = Victim.GetDeathFallDirection();
}

void UWDHighlightRecorder::EndRound(const AWDPlayerState* Clutcher)
{
	if (!bRecording)
	{
		return;
	}
	Sample();
	bRecording = false;
	GetWorld()->GetTimerManager().ClearTimer(SampleTimer);

	// 죽인 사람마다 적 처치를 시간순으로 이어 장면으로 묶는다
	struct FChain
	{
		const AWDPlayerState* Player = nullptr;
		float First = 0.f;
		float Last = 0.f;
		int32 Score = 0;
	};
	TMap<const AWDPlayerState*, FChain> Open;
	TMap<const AWDPlayerState*, FChain> Best;
	auto CloseChain = [&Best](const FChain& Chain)
	{
		FChain& Kept = Best.FindOrAdd(Chain.Player, Chain);
		if (Chain.Score > Kept.Score)
		{
			Kept = Chain;
		}
	};
	for (const FRoundDeath& Death : Deaths)
	{
		const AWDPlayerState* Killer = Death.Killer.Get();
		const AWDPlayerState* Victim = Tracks[Death.Victim].Player.Get();
		if (!Killer || Killer == Victim || (Victim && Victim->GetTeamIndex() == Killer->GetTeamIndex()))
		{
			continue;
		}
		FChain* Chain = Open.Find(Killer);
		if (Chain && (Death.Time - Chain->Last > WDHighlight::ChainGap || Death.Time - Chain->First > WDHighlight::MaxChainSpan))
		{
			CloseChain(*Chain);
			Chain = nullptr;
		}
		if (!Chain)
		{
			Chain = &Open.Add(Killer, FChain{ Killer, Death.Time, Death.Time, Killer == Clutcher ? WDHighlight::ClutchScore : 0 });
		}
		else
		{
			Chain->Score += WDHighlight::MultiKillScore;
		}
		Chain->Last = Death.Time;
		Chain->Score += WDHighlight::KillScore + (Death.bHeadshot ? WDHighlight::HeadshotScore : 0);
	}
	for (const TPair<const AWDPlayerState*, FChain>& Pair : Open)
	{
		CloseChain(Pair.Value);
	}

	const float RoundLength = (NumSamples - 1) / WDHighlight::SampleRate;
	for (const TPair<const AWDPlayerState*, FChain>& Pair : Best)
	{
		const FChain& Chain = Pair.Value;
		const FWDHighlightClip* Kept = BestClips.Find(Chain.Player);
		if (Kept && Kept->Score >= Chain.Score)
		{
			continue;
		}
		// 주인공 트랙: 첫 처치 때 살아 있던 그 선수의 병사
		const int32 FirstSample = FMath::FloorToInt32(Chain.First * WDHighlight::SampleRate);
		const int32 Subject = Tracks.IndexOfByPredicate([&Chain, FirstSample](const FRoundTrack& Track)
		{
			return Track.Player.Get() == Chain.Player && Track.FirstSample <= FirstSample && Track.FirstSample + Track.Frames.Num() > FirstSample;
		});
		if (Subject == INDEX_NONE)
		{
			continue;
		}
		FWDHighlightClip Clip = BuildClip(Subject, Chain.First - WDHighlight::LeadIn, FMath::Min(Chain.Last + WDHighlight::Tail, RoundLength));
		if (Clip.IsValid())
		{
			Clip.Score = Chain.Score;
			BestClips.Add(Chain.Player, MoveTemp(Clip));
		}
	}

	Tracks.Reset();
	Shots.Reset();
	Deaths.Reset();
}

FWDHighlightClip UWDHighlightRecorder::BuildClip(int32 Subject, float Start, float End) const
{
	FWDHighlightClip Clip;
	const float Interval = 1.f / WDHighlight::SampleRate;
	const FRoundTrack& SubjectTrack = Tracks[Subject];
	// 주인공이 그 전에 나타났으면 거기서부터
	const int32 StartSample = FMath::Max(FMath::FloorToInt32(Start * WDHighlight::SampleRate), SubjectTrack.FirstSample);
	const int32 EndSample = FMath::Min(FMath::CeilToInt32(End * WDHighlight::SampleRate), NumSamples - 1);
	if (EndSample <= StartSample)
	{
		return Clip;
	}
	const float ClipStart = StartSample * Interval;
	const float ClipEnd = EndSample * Interval;

	auto FrameAt = [](const FRoundTrack& Track, int32 SampleIndex) -> const FWDHighlightFrame*
	{
		const int32 Index = SampleIndex - Track.FirstSample;
		return Track.Frames.IsValidIndex(Index) ? &Track.Frames[Index] : nullptr;
	};

	// 처음부터 있던 병사만(중간에 나타나는 몸은 보간할 앞 표본이 없다). 주인공 → 처치당한 적 → 가까이 온 순
	TArray<TPair<float, int32>> Candidates;
	for (int32 Index = 0; Index < Tracks.Num(); ++Index)
	{
		const FRoundTrack& Track = Tracks[Index];
		if (Index == Subject || !FrameAt(Track, StartSample))
		{
			continue;
		}
		const bool bVictim = Deaths.ContainsByPredicate([&](const FRoundDeath& Death)
		{
			return Death.Victim == Index && Death.Killer.Get() == SubjectTrack.Player.Get() && Death.Time >= ClipStart && Death.Time <= ClipEnd;
		});
		float Nearest = bVictim ? -1.f : TNumericLimits<float>::Max();
		for (int32 SampleIndex = StartSample; !bVictim && SampleIndex <= EndSample; SampleIndex += 3)
		{
			const FWDHighlightFrame* Mine = FrameAt(SubjectTrack, SampleIndex);
			const FWDHighlightFrame* Theirs = FrameAt(Track, SampleIndex);
			if (Mine && Theirs)
			{
				Nearest = FMath::Min(Nearest, FVector::Dist(Mine->Feet, Theirs->Feet));
			}
		}
		if (bVictim || Nearest <= WDHighlight::NearbyDistance)
		{
			Candidates.Emplace(Nearest, Index);
		}
	}
	Candidates.Sort([](const TPair<float, int32>& A, const TPair<float, int32>& B) { return A.Key < B.Key; });
	Candidates.SetNum(FMath::Min(Candidates.Num(), WDHighlight::MaxTracks - 1));

	TArray<int32> Included = { Subject };
	for (const TPair<float, int32>& Candidate : Candidates)
	{
		Included.Add(Candidate.Value);
	}

	for (const int32 Index : Included)
	{
		const FRoundTrack& Track = Tracks[Index];
		FWDHighlightTrack& Out = Clip.Tracks.AddDefaulted_GetRef();
		Out.Agent = Track.Agent;
		Out.Weapons = Track.Weapons;
		for (int32 SampleIndex = StartSample; SampleIndex <= EndSample; ++SampleIndex)
		{
			const FWDHighlightFrame* Frame = FrameAt(Track, SampleIndex);
			if (!Frame)
			{
				break;
			}
			Out.Frames.Add(*Frame);
		}
	}

	for (const FRoundShot& Shot : Shots)
	{
		const int32 ClipTrack = Included.IndexOfByKey(Shot.Track);
		if (ClipTrack != INDEX_NONE && Shot.Weapon != INDEX_NONE && Shot.Time >= ClipStart && Shot.Time <= ClipEnd)
		{
			FWDHighlightShot& Out = Clip.Shots.AddDefaulted_GetRef();
			Out.Time = Shot.Time - ClipStart;
			Out.Track = static_cast<uint8>(ClipTrack);
			Out.Weapon = static_cast<uint8>(Shot.Weapon);
			Out.Shot = Shot.Shot;
		}
	}
	for (const FRoundDeath& Death : Deaths)
	{
		const int32 ClipTrack = Included.IndexOfByKey(Death.Victim);
		if (ClipTrack != INDEX_NONE && Death.Time >= ClipStart && Death.Time <= ClipEnd)
		{
			FWDHighlightKill& Out = Clip.Kills.AddDefaulted_GetRef();
			Out.Time = Death.Time - ClipStart;
			Out.Victim = static_cast<uint8>(ClipTrack);
			Out.bBySubject = Death.Killer.IsValid() && Death.Killer.Get() == SubjectTrack.Player.Get() && ClipTrack != 0;
			Out.bHeadshot = Death.bHeadshot;
			Out.FallDirection = Death.FallDirection;
		}
	}

	Clip.Player = const_cast<AWDPlayerState*>(SubjectTrack.Player.Get());
	Clip.Round = RoundNumber;
	Clip.SampleInterval = Interval;
	Clip.Duration = ClipEnd - ClipStart;
	return Clip;
}

const FWDHighlightClip* UWDHighlightRecorder::FindBestClip(const AWDPlayerState& Player) const
{
	return BestClips.Find(&Player);
}
