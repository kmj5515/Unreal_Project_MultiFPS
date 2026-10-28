// Copyright Epic Games, Inc. All Rights Reserved.

#include "Input/WDInputHelpers.h"
#include "EnhancedInputSubsystems.h"
#include "Engine/LocalPlayer.h"
#include "GameFramework/PlayerController.h"
#include "Input/WDInputConfig.h"
#include "Input/WDInputSettings.h"
#include "InputMappingContext.h"
#include "UserSettings/EnhancedInputUserSettings.h"
#include "MultiFPS.h"

namespace WDInput
{
	namespace
	{
		UEnhancedInputLocalPlayerSubsystem* GetInputSubsystem(const AController* Controller)
		{
			const APlayerController* PlayerController = Cast<APlayerController>(Controller);
			return PlayerController
				? ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(PlayerController->GetLocalPlayer())
				: nullptr;
		}
	}

	void ReportMissingConfig(const UObject& User, const FSoftObjectPath& Path)
	{
		UE_LOGF(LogMultiFPS, Error, "%ls has no input: input config '%ls' is unset or failed to load. Set it in Project Settings > Game > MultiFPS Input.",
			*User.GetName(), *Path.ToString());
	}

	void MoveMappingContext(const UInputMappingContext* Context, int32 Priority, const AController* OldController, const AController* NewController)
	{
		if (!Context)
		{
			return;
		}

		if (UEnhancedInputLocalPlayerSubsystem* OldSubsystem = OldController != NewController ? GetInputSubsystem(OldController) : nullptr)
		{
			OldSubsystem->RemoveMappingContext(Context);
		}

		if (UEnhancedInputLocalPlayerSubsystem* NewSubsystem = GetInputSubsystem(NewController))
		{
			NewSubsystem->AddMappingContext(Context, Priority);
		}
	}

	TArray<const UInputMappingContext*> GetProjectContexts()
	{
		const UWDInputSettings* Settings = GetDefault<UWDInputSettings>();
		TArray<const UWDInputConfig*> Configs;
		Configs.Add(Settings->CharacterInput.LoadSynchronous());
		Configs.Add(Settings->PlayerInput.LoadSynchronous());
		Configs.Add(Settings->GroundVehicleInput.LoadSynchronous());
		Configs.Add(Settings->AircraftInput.LoadSynchronous());

		TArray<const UInputMappingContext*> Contexts;
		for (const UWDInputConfig* Config : Configs)
		{
			if (Config && Config->MappingContext)
			{
				Contexts.AddUnique(Config->MappingContext);
			}
		}
		return Contexts;
	}

	void RegisterPlayerMappableKeys(ULocalPlayer* LocalPlayer)
	{
		const UEnhancedInputLocalPlayerSubsystem* InputSubsystem = LocalPlayer ? LocalPlayer->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>() : nullptr;
		UEnhancedInputUserSettings* UserSettings = InputSubsystem ? InputSubsystem->GetUserSettings() : nullptr;
		if (!UserSettings)
		{
			return;
		}
		// Registering again is harmless; the user settings keep each context once
		for (const UInputMappingContext* Context : GetProjectContexts())
		{
			UserSettings->RegisterInputMappingContext(Context);
		}
	}

	FText GetMappedKeyName(const APlayerController* Controller, const UInputAction* Action, const FText& Fallback)
	{
		const UEnhancedInputLocalPlayerSubsystem* InputSubsystem = GetInputSubsystem(Controller);
		const TArray<FKey> Keys = InputSubsystem && Action ? InputSubsystem->QueryKeysMappedToAction(Action) : TArray<FKey>();
		return Keys.IsEmpty() ? Fallback : Keys[0].GetDisplayName(false);
	}
}
