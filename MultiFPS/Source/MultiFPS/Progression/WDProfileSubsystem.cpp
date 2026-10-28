// Copyright Epic Games, Inc. All Rights Reserved.

#include "Progression/WDProfileSubsystem.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Kismet/GameplayStatics.h"
#include "Player/WDPlayerState.h"
#include "TimerManager.h"
#include "MultiFPS.h"

namespace WDProfileSave
{
	const TCHAR* SlotName = TEXT("Profile");
	constexpr int32 UserIndex = 0;
	/** Changes during a match are saved together after this. */
	constexpr float SaveDelay = 10.f;

	/** The profile in a save game slot on this machine. */
	class FLocalStore final : public IWDProfileStore
	{
	public:
		explicit FLocalStore(const FString& InSlot) : Slot(InSlot) {}

		virtual bool Load(FWDPlayerProfile& OutProfile) override
		{
			if (!UGameplayStatics::DoesSaveGameExist(Slot, UserIndex))
			{
				return false;
			}
			const UWDProfileSaveGame* SaveGame = Cast<UWDProfileSaveGame>(UGameplayStatics::LoadGameFromSlot(Slot, UserIndex));
			if (!SaveGame)
			{
				return false;
			}
			OutProfile = SaveGame->Profile;
			return true;
		}

		virtual void Save(const FWDPlayerProfile& Profile) override
		{
			UWDProfileSaveGame* SaveGame = Cast<UWDProfileSaveGame>(UGameplayStatics::CreateSaveGameObject(UWDProfileSaveGame::StaticClass()));
			SaveGame->Profile = Profile;
			if (!UGameplayStatics::SaveGameToSlot(SaveGame, Slot, UserIndex))
			{
				UE_LOGF(LogMultiFPS, Warning, "Could not save the profile to slot %ls", *Slot);
			}
		}

	private:
		FString Slot;
	};
}

UWDProfileSubsystem* UWDProfileSubsystem::Get(const UObject* WorldContextObject)
{
	const UWorld* World = GEngine ? GEngine->GetWorldFromContextObject(WorldContextObject, EGetWorldErrorMode::ReturnNull) : nullptr;
	const UGameInstance* GameInstance = World ? World->GetGameInstance() : nullptr;
	return GameInstance ? GameInstance->GetSubsystem<UWDProfileSubsystem>() : nullptr;
}

void UWDProfileSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);

	// Each PIE window keeps a profile of its own, so clients side by side do not overwrite each other
	FString Slot = WDProfileSave::SlotName;
	const FWorldContext* Context = GetGameInstance()->GetWorldContext();
	if (Context && Context->PIEInstance > 0)
	{
		Slot += FString::Printf(TEXT("_PIE%d"), Context->PIEInstance);
	}
	Store = MakeUnique<WDProfileSave::FLocalStore>(Slot);
	if (!Store->Load(Profile))
	{
		Profile = FWDPlayerProfile();
	}
	Profile.DisplayName = WDProgression::SanitizeName(Profile.DisplayName);
	Profile.Experience = FMath::Max(Profile.Experience, 0);
}

void UWDProfileSubsystem::Deinitialize()
{
	if (SaveTimer.IsValid())
	{
		SaveNow();
	}
	Store.Reset();
	Super::Deinitialize();
}

void UWDProfileSubsystem::SetDisplayName(const FString& Name)
{
	const FString Clean = WDProgression::SanitizeName(Name);
	if (Clean == Profile.DisplayName)
	{
		return;
	}
	Profile.DisplayName = Clean;
	Changed(true);
}

void UWDProfileSubsystem::RecordMatchProgress(const AWDPlayerState& PlayerState)
{
	// A new match, or a new game: nothing of it added yet
	if (RecordedState.Get() != &PlayerState)
	{
		RecordedState = &PlayerState;
		RecordedProgress = FWDMatchProgress();
		RecordedKills = 0;
		RecordedDeaths = 0;
	}

	const FWDMatchProgress& Progress = PlayerState.GetMatchProgress();
	const int32 Kills = PlayerState.GetKills();
	const int32 Deaths = PlayerState.GetDeaths();
	const bool bResultIn = Progress.Result != EWDMatchResult::None && RecordedProgress.Result == EWDMatchResult::None;
	if (Progress.Experience == RecordedProgress.Experience && Kills == RecordedKills && Deaths == RecordedDeaths
		&& Progress.Revives == RecordedProgress.Revives && Progress.VehiclesDestroyed == RecordedProgress.VehiclesDestroyed
		&& Progress.Transports == RecordedProgress.Transports && Progress.ZoneTime == RecordedProgress.ZoneTime && !bResultIn)
	{
		return;
	}

	// Counts only go up within a match
	Profile.Experience += FMath::Max(Progress.Experience - RecordedProgress.Experience, 0);
	Profile.Kills += FMath::Max(Kills - RecordedKills, 0);
	Profile.Deaths += FMath::Max(Deaths - RecordedDeaths, 0);
	Profile.Revives += FMath::Max(Progress.Revives - RecordedProgress.Revives, 0);
	Profile.VehiclesDestroyed += FMath::Max(Progress.VehiclesDestroyed - RecordedProgress.VehiclesDestroyed, 0);
	Profile.Transports += FMath::Max(Progress.Transports - RecordedProgress.Transports, 0);
	Profile.ZoneTime += FMath::Max(Progress.ZoneTime - RecordedProgress.ZoneTime, 0.f);
	if (bResultIn)
	{
		++Profile.Matches;
		switch (Progress.Result)
		{
		case EWDMatchResult::Victory: ++Profile.Victories; break;
		case EWDMatchResult::Defeat: ++Profile.Defeats; break;
		case EWDMatchResult::Draw: ++Profile.Draws; break;
		default: break;
		}
	}

	RecordedProgress = Progress;
	RecordedKills = Kills;
	RecordedDeaths = Deaths;
	Changed(bResultIn);
}

void UWDProfileSubsystem::Changed(bool bSaveNow)
{
	if (bSaveNow)
	{
		SaveNow();
	}
	else if (!SaveTimer.IsValid())
	{
		GetGameInstance()->GetTimerManager().SetTimer(SaveTimer, this, &ThisClass::SaveNow, WDProfileSave::SaveDelay, false);
	}
	OnProfileChanged.Broadcast();
}

void UWDProfileSubsystem::SaveNow()
{
	if (UGameInstance* GameInstance = GetGameInstance())
	{
		GameInstance->GetTimerManager().ClearTimer(SaveTimer);
	}
	SaveTimer.Invalidate();
	if (Store)
	{
		Store->Save(Profile);
	}
}
