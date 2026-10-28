// Copyright Epic Games, Inc. All Rights Reserved.

#include "Settings/WDGameUserSettings.h"
#include "Audio/WDAudioSettings.h"
#include "AudioDevice.h"
#include "AudioDeviceManager.h"
#include "Engine/Engine.h"
#include "Sound/SoundClass.h"
#include "Sound/SoundMix.h"

UWDGameUserSettings::UWDGameUserSettings()
{
	// The config values, when there are any, load over these
	LookSensitivity = 1.f;
	AimSensitivity = 1.f;
	bInvertLook = false;
	FieldOfView = DefaultFieldOfView;
	MasterVolume = 1.f;
	RenderScale = 0.f;

	if (!HasAnyFlags(RF_ClassDefaultObject))
	{
		AudioDeviceCreatedHandle = FAudioDeviceManagerDelegates::OnAudioDeviceCreated.AddUObject(this, &ThisClass::HandleAudioDeviceCreated);
	}
}

void UWDGameUserSettings::BeginDestroy()
{
	FAudioDeviceManagerDelegates::OnAudioDeviceCreated.Remove(AudioDeviceCreatedHandle);
	Super::BeginDestroy();
}

UWDGameUserSettings* UWDGameUserSettings::Get()
{
	return GEngine ? Cast<UWDGameUserSettings>(GEngine->GetGameUserSettings()) : nullptr;
}

void UWDGameUserSettings::SetToDefaults()
{
	Super::SetToDefaults();

	LookSensitivity = 1.f;
	AimSensitivity = 1.f;
	bInvertLook = false;
	FieldOfView = DefaultFieldOfView;
	MasterVolume = 1.f;
	CategoryVolumes.Reset();
	RenderScale = 0.f;
	EnemyColorIndex = 0;
}

namespace WDEnemyColors
{
	// Red, then two that stay apart from the teammates' blue for the common kinds of colour blindness
	const FLinearColor Colors[] = { FLinearColor(1.f, 0.4f, 0.3f), FLinearColor(1.f, 0.9f, 0.1f), FLinearColor(0.9f, 0.3f, 1.f) };
}

void UWDGameUserSettings::SetEnemyColorIndex(int32 Index)
{
	Index = FMath::Clamp(Index, 0, static_cast<int32>(UE_ARRAY_COUNT(WDEnemyColors::Colors)) - 1);
	if (Index != EnemyColorIndex)
	{
		EnemyColorIndex = Index;
		OnEnemyColorChanged.Broadcast();
	}
}

FLinearColor UWDGameUserSettings::GetEnemyColor() const
{
	return WDEnemyColors::Colors[FMath::Clamp(EnemyColorIndex, 0, static_cast<int32>(UE_ARRAY_COUNT(WDEnemyColors::Colors)) - 1)];
}

TArray<FText> UWDGameUserSettings::GetEnemyColorNames()
{
	return { NSLOCTEXT("WDSettings", "EnemyRed", "Red"), NSLOCTEXT("WDSettings", "EnemyYellow", "Yellow"), NSLOCTEXT("WDSettings", "EnemyPurple", "Purple") };
}

void UWDGameUserSettings::ApplyNonResolutionSettings()
{
	Super::ApplyNonResolutionSettings();

	ApplyVolumes();
}

void UWDGameUserSettings::SetOverallScalabilityLevel(int32 Value)
{
	Super::SetOverallScalabilityLevel(Value);
	if (RenderScale > 0.f)
	{
		SetResolutionScaleValueEx(RenderScale);
	}
}

int32 UWDGameUserSettings::GetGraphicsQuality() const
{
	// The engine's own overall level counts a changed render scale as mixed
	const Scalability::FQualityLevels& Levels = ScalabilityQuality;
	const int32 Level = Levels.ViewDistanceQuality;
	const bool bShared = Levels.AntiAliasingQuality == Level && Levels.ShadowQuality == Level && Levels.GlobalIlluminationQuality == Level
		&& Levels.ReflectionQuality == Level && Levels.PostProcessQuality == Level && Levels.TextureQuality == Level && Levels.EffectsQuality == Level
		&& Levels.FoliageQuality == Level && Levels.ShadingQuality == Level && Levels.LandscapeQuality == Level;
	return bShared ? Level : INDEX_NONE;
}

void UWDGameUserSettings::SetRenderScale(float Percent)
{
	RenderScale = FMath::Max(Percent, 0.f);
	if (RenderScale > 0.f)
	{
		SetResolutionScaleValueEx(RenderScale);
	}
	else if (const int32 Level = GetGraphicsQuality(); Level != INDEX_NONE)
	{
		// Back to the scale that comes with the level
		Super::SetOverallScalabilityLevel(Level);
	}
}

void UWDGameUserSettings::SetLookSensitivity(float Value)
{
	LookSensitivity = FMath::Clamp(Value, MinSensitivity, MaxSensitivity);
}

void UWDGameUserSettings::SetAimSensitivity(float Value)
{
	AimSensitivity = FMath::Clamp(Value, MinSensitivity, MaxSensitivity);
}

FVector2D UWDGameUserSettings::ScaleLookInput(const FVector2D& Input, bool bAiming) const
{
	const double Scale = LookSensitivity * (bAiming ? AimSensitivity : 1.f);
	return FVector2D(Input.X * Scale, Input.Y * Scale * (bInvertLook ? -1.0 : 1.0));
}

void UWDGameUserSettings::SetFieldOfView(float Degrees)
{
	FieldOfView = FMath::Clamp(Degrees, MinFieldOfView, MaxFieldOfView);
}

float UWDGameUserSettings::ScaleFieldOfView(float DesignFieldOfView) const
{
	// The view's width on a plane in front of it grows with the tangent of half the angle
	const double Widening = FMath::Tan(FMath::DegreesToRadians(FieldOfView * 0.5)) / FMath::Tan(FMath::DegreesToRadians(DefaultFieldOfView * 0.5));
	return FMath::RadiansToDegrees(2.0 * FMath::Atan(FMath::Tan(FMath::DegreesToRadians(DesignFieldOfView * 0.5)) * Widening));
}

void UWDGameUserSettings::SetMasterVolume(float Value)
{
	MasterVolume = FMath::Clamp(Value, 0.f, 1.f);
	ApplyVolumes();
}

float UWDGameUserSettings::GetCategoryVolume(FName Category) const
{
	const float* Volume = CategoryVolumes.Find(Category);
	return Volume ? *Volume : 1.f;
}

void UWDGameUserSettings::SetCategoryVolume(FName Category, float Value)
{
	CategoryVolumes.Add(Category, FMath::Clamp(Value, 0.f, 1.f));
	ApplyVolumes();
}

void UWDGameUserSettings::LoadVolumeAssets()
{
	if (bVolumeAssetsLoaded)
	{
		return;
	}
	bVolumeAssetsLoaded = true;

	const UWDAudioSettings* AudioSettings = GetDefault<UWDAudioSettings>();
	VolumeMix = AudioSettings->VolumeMix.LoadSynchronous();
	for (const FWDVolumeCategory& Category : AudioSettings->VolumeCategories)
	{
		if (USoundClass* SoundClass = Category.SoundClass.LoadSynchronous())
		{
			CategoryClasses.Add(Category.Name, SoundClass);
		}
	}
}

void UWDGameUserSettings::ApplyVolumes()
{
	if (FAudioDeviceManager* DeviceManager = GEngine ? GEngine->GetAudioDeviceManager() : nullptr)
	{
		DeviceManager->IterateOverAllDevices([this](Audio::FDeviceId DeviceId, FAudioDevice* Device)
		{
			bool bAlreadyMixed = false;
			MixedDevices.Add(DeviceId, &bAlreadyMixed);
			ApplyVolumes(*Device, !bAlreadyMixed);
		});
	}
}

void UWDGameUserSettings::ApplyVolumes(FAudioDevice& Device, bool bPushMix)
{
	Device.SetTransientPrimaryVolume(MasterVolume);

	LoadVolumeAssets();
	if (!VolumeMix)
	{
		return;
	}
	for (const TPair<FName, TObjectPtr<USoundClass>>& Category : CategoryClasses)
	{
		Device.SetSoundMixClassOverride(VolumeMix, Category.Value, GetCategoryVolume(Category.Key), 1.f, 0.f, true);
	}
	// Pushed once and never popped; a retrigger takes in the changed overrides without counting another push
	Device.PushSoundMixModifier(VolumeMix, false, !bPushMix);
}

void UWDGameUserSettings::HandleAudioDeviceCreated(Audio::FDeviceId DeviceId)
{
	FAudioDeviceManager* DeviceManager = GEngine ? GEngine->GetAudioDeviceManager() : nullptr;
	if (FAudioDevice* Device = DeviceManager ? DeviceManager->GetAudioDeviceRaw(DeviceId) : nullptr)
	{
		MixedDevices.Add(DeviceId);
		ApplyVolumes(*Device, true);
	}
}
