// Copyright Epic Games, Inc. All Rights Reserved.

#include "Settings/WDGameUserSettings.h"
#include "Audio/WDAudioSettings.h"
#include "AudioDevice.h"
#include "AudioDeviceManager.h"
#include "Engine/Engine.h"
#include "HAL/IConsoleManager.h"
#include "MultiFPS.h"
#include "Sound/SoundClass.h"
#include "Sound/SoundMix.h"

UWDGameUserSettings::UWDGameUserSettings()
{
	// 설정 값이 있으면 이 값 위에 덮어 불러온다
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
	Crosshair = FWDCrosshairStyle();
	AntiAliasing = static_cast<uint8>(DefaultAntiAliasing);
	bMotionBlur = false;
}

void UWDGameUserSettings::LoadSettings(bool bForceReload)
{
	Super::LoadSettings(bForceReload);
	// ini를 손으로 고쳤어도 그릴 수 있는 값으로
	Crosshair.Sanitize();
}

void UWDGameUserSettings::SetCrosshair(const FWDCrosshairStyle& Style)
{
	FWDCrosshairStyle Sanitized = Style;
	Sanitized.Sanitize();
	Crosshair = Sanitized;
	OnCrosshairChanged.Broadcast();
}

namespace WDEnemyColors
{
	// 빨강, 그리고 흔한 색각 이상에서도 아군의 파랑과 구분되는 두 색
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

	// 게임 설정 우선순위로 덮어 품질 단계(스케일러빌리티)가 바뀌어도 유지된다
	static const int32 EngineAntiAliasing[] = { 0, 1, 2, 4 };
	if (IConsoleVariable* Method = IConsoleManager::Get().FindConsoleVariable(TEXT("r.AntiAliasingMethod")))
	{
		Method->Set(EngineAntiAliasing[FMath::Min<int32>(AntiAliasing, UE_ARRAY_COUNT(EngineAntiAliasing) - 1)], ECVF_SetByGameSetting);
	}
	// -1은 후처리 볼륨 값(엔진 기본 0.5)을 따름
	if (IConsoleVariable* Blur = IConsoleManager::Get().FindConsoleVariable(TEXT("r.MotionBlur.Amount")))
	{
		Blur->Set(bMotionBlur ? -1.f : 0.f, ECVF_SetByGameSetting);
	}

	ApplyVolumes();
}

int32 UWDGameUserSettings::RunAutoDetect()
{
	RunHardwareBenchmark();
	ApplyHardwareBenchmarkResults();
	if (RenderScale > 0.f)
	{
		SetResolutionScaleValueEx(RenderScale);
		ApplySettings(false);
	}
	AutoDetectedVersion = AutoDetectVersion;
	SaveSettings();
	UE_LOGF(LogMultiFPS, Log, "Auto-detected graphics quality %d (CPU index %.0f, GPU index %.0f)", GetGraphicsQuality(), GetLastCPUBenchmarkResult(), GetLastGPUBenchmarkResult());
	return GetGraphicsQuality();
}

void UWDGameUserSettings::RunAutoDetectIfNeeded()
{
	if (AutoDetectedVersion != AutoDetectVersion)
	{
		RunAutoDetect();
	}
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
	// 엔진의 전체 레벨은 렌더 스케일이 바뀐 것을 혼합으로 센다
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
		// 레벨에 딸린 스케일로 되돌린다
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
	// 앞 평면에서 시야의 너비는 반각의 탄젠트에 비례한다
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
	// 한 번 push하고 pop하지 않는다. 다시 트리거하면 push를 더 세지 않고 바뀐 오버라이드를 반영한다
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
