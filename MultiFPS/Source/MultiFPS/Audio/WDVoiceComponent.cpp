// Copyright Epic Games, Inc. All Rights Reserved.

#include "Audio/WDVoiceComponent.h"
#include "Audio/WDAudioSettings.h"
#include "Audio/WDVoiceLine.h"
#include "Character/WDAgentDefinition.h"
#include "Components/AudioComponent.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "Kismet/GameplayStatics.h"
#include "Player/WDPlayerController.h"
#include "Player/WDPlayerState.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundBase.h"
#include "Weapon/WDWeapon.h"

namespace WDVoice
{
	/** 목소리가 없을 때 자막이 머무는 시간. */
	constexpr float SubtitleOnlyDuration = 2.5f;
}

UWDVoiceComponent::UWDVoiceComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	SetIsReplicatedByDefault(true);
}

void UWDVoiceComponent::HandleAbilityUsed(const AWDWeapon& Weapon)
{
	const AWDPlayerState* Speaker = GetOwner<AWDPlayerState>();
	const UWDAgentDefinition* Agent = Speaker ? Speaker->GetAgent() : nullptr;
	if (!Agent || !GetOwner()->HasAuthority() || !WDWeaponSlots::IsAbility(Weapon.Slot))
	{
		return;
	}
	const int32 AbilityIndex = Agent->FindAbilityIndex(Weapon);
	if (AbilityIndex == INDEX_NONE)
	{
		return;
	}
	const FWDAgentAbility& Ability = Agent->Abilities[AbilityIndex];
	const int32 NumLines = Ability.VoiceLines.Num();
	if (NumLines == 0)
	{
		return;
	}

	const double Now = GetWorld()->GetTimeSeconds();
	const bool bUltimate = Ability.UltimateCost > 0;
	if (!bUltimate && Now - LastLineTime < GetDefault<UWDAudioSettings>()->MinVoiceInterval)
	{
		return;
	}
	LastLineTime = Now;

	int32 Line = FMath::RandRange(0, NumLines - 1);
	const int32* Previous = LastLines.Find(AbilityIndex);
	if (NumLines > 1 && Previous && *Previous == Line)
	{
		Line = (Line + 1) % NumLines;
	}
	LastLines.Add(AbilityIndex, Line);
	MulticastSay(static_cast<uint8>(AbilityIndex), static_cast<uint8>(Line));
}

void UWDVoiceComponent::MulticastSay_Implementation(uint8 AbilityIndex, uint8 LineIndex)
{
	if (GetNetMode() == NM_DedicatedServer)
	{
		return;
	}
	const AWDPlayerState* Speaker = GetOwner<AWDPlayerState>();
	const UWDAgentDefinition* Agent = Speaker ? Speaker->GetAgent() : nullptr;
	if (!Agent || !Agent->Abilities.IsValidIndex(AbilityIndex) || !Agent->Abilities[AbilityIndex].VoiceLines.IsValidIndex(LineIndex))
	{
		return;
	}
	const FWDAgentAbility& Ability = Agent->Abilities[AbilityIndex];
	const FWDVoiceLine& Line = Ability.VoiceLines[LineIndex];

	// 듣는 사람은 이 머신의 로컬 플레이어(죽어서 관전 중이어도 자기 팀 기준)
	AWDPlayerController* Listener = Cast<AWDPlayerController>(GetWorld()->GetFirstPlayerController());
	if (!Listener || !Listener->IsLocalController())
	{
		return;
	}
	const AWDPlayerState* ListenerState = Listener->GetPlayerState<AWDPlayerState>();
	const bool bSelf = ListenerState == Speaker;
	const bool bTeammate = !bSelf && ListenerState && Speaker->GetTeamIndex() != INDEX_NONE && ListenerState->GetTeamIndex() == Speaker->GetTeamIndex();
	const bool bHeardEverywhere = bSelf || bTeammate || Ability.UltimateCost > 0;

	if (UAudioComponent* Previous = CurrentVoice.Get())
	{
		Previous->Stop();
	}
	CurrentVoice.Reset();

	const UWDAudioSettings* Settings = GetDefault<UWDAudioSettings>();
	if (Line.Sound)
	{
		if (bHeardEverywhere)
		{
			// 사운드 클래스는 대사 에셋 자체에 있다(설정의 대사 음량 분류)
			if (UAudioComponent* Voice = UGameplayStatics::CreateSound2D(this, Line.Sound, bSelf ? 1.f : Settings->TeamVoiceVolume))
			{
				Voice->Play();
				CurrentVoice = Voice;
			}
		}
		else if (const APawn* SpeakerPawn = Speaker->GetPawn())
		{
			// 폰이 이 머신에 없으면 멀리 있는 적이라 들리지 않는다
			CurrentVoice = UGameplayStatics::SpawnSoundAttached(Line.Sound, SpeakerPawn->GetRootComponent(), NAME_None, FVector::ZeroVector,
				EAttachLocation::KeepRelativeOffset, true, 1.f, 1.f, 0.f, Settings->EnemyVoiceAttenuation.LoadSynchronous());
		}
	}

	if (bHeardEverywhere && !Line.Subtitle.IsEmpty())
	{
		FWDVoiceSubtitle Subtitle;
		Subtitle.SpeakerName = Speaker->GetPlayerName();
		Subtitle.AgentName = Agent->DisplayName;
		Subtitle.SpeakerTeam = Speaker->GetTeamIndex();
		Subtitle.Text = Line.Subtitle;
		Subtitle.Duration = Line.Sound ? Line.Sound->GetDuration() : WDVoice::SubtitleOnlyDuration;
		Listener->OnVoiceSubtitle.Broadcast(Subtitle);
	}
}
