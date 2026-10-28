// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameUserSettings.h"
#include "WDGameUserSettings.generated.h"

class FAudioDevice;
class USoundClass;
class USoundMix;
namespace Audio { using FDeviceId = uint32; }

/**
 * The player's own settings, saved to GameUserSettings.ini on this machine: the engine's video settings plus look
 * sensitivity, field of view, the volumes and the address last joined from the main menu. Key bindings are Enhanced Input's
 * user settings and the language is the engine's culture (WDLanguage), each saved by its own system. Set as the
 * engine's GameUserSettingsClassName.
 */
UCLASS(Config = GameUserSettings, ConfigDoNotCheckDefaults)
class MULTIFPS_API UWDGameUserSettings : public UGameUserSettings
{
	GENERATED_BODY()

public:
	UWDGameUserSettings();

	virtual void BeginDestroy() override;

	/** The engine's settings object, or null when the engine is set up with another class. */
	static UWDGameUserSettings* Get();

	virtual void SetToDefaults() override;
	virtual void ApplyNonResolutionSettings() override;
	/** Keeps a render scale the player chose; otherwise the level brings its own. */
	virtual void SetOverallScalabilityLevel(int32 Value) override;

	/** The quality level every group shares, whatever the render scale; INDEX_NONE when mixed by hand. */
	int32 GetGraphicsQuality() const;

	/** Percent of the screen resolution the scene is drawn at before it is upscaled, 0 to follow the graphics quality. */
	float GetRenderScale() const { return RenderScale; }
	void SetRenderScale(float Percent);

	/** Multiplies mouse look on foot and in vehicles. */
	float GetLookSensitivity() const { return LookSensitivity; }
	void SetLookSensitivity(float Value);

	/** Multiplies look sensitivity while aiming down sights. */
	float GetAimSensitivity() const { return AimSensitivity; }
	void SetAimSensitivity(float Value);

	bool IsLookInverted() const { return bInvertLook; }
	void SetLookInverted(bool bInverted) { bInvertLook = bInverted; }

	/** Look input scaled by the settings: sensitivity, the aiming factor when bAiming, and the inverted pitch. */
	FVector2D ScaleLookInput(const FVector2D& Input, bool bAiming) const;

	/** Horizontal field of view of the plain view, in degrees. */
	float GetFieldOfView() const { return FieldOfView; }
	void SetFieldOfView(float Degrees);

	/**
	 * DesignFieldOfView, made for the default field of view (cameras, weapon aim, spectating), turned into what the
	 * player's own field of view gives: the zoom it has compared to the default view is kept, so aiming still
	 * magnifies as much over the plain view.
	 */
	float ScaleFieldOfView(float DesignFieldOfView) const;

	float GetMasterVolume() const { return MasterVolume; }
	/** Takes effect at once, before the settings are applied. */
	void SetMasterVolume(float Value);

	/** Volume of one of UWDAudioSettings' categories, by its Name; full until the player sets it. */
	float GetCategoryVolume(FName Category) const;
	/** Takes effect at once, before the settings are applied. */
	void SetCategoryVolume(FName Category, float Value);

	/** The frame rate and timing overlay (UWDDebugStatsWidget), toggled with its key. */
	bool IsDebugStatsShown() const { return bShowDebugStats; }
	void SetDebugStatsShown(bool bShown) { bShowDebugStats = bShown; }

	/**
	 * The colour enemies are marked in, on their bodies and on the HUD, for colour-blind players: an index into
	 * GetEnemyColorNames. 0 is red.
	 */
	int32 GetEnemyColorIndex() const { return EnemyColorIndex; }
	void SetEnemyColorIndex(int32 Index);
	FLinearColor GetEnemyColor() const;
	static TArray<FText> GetEnemyColorNames();

	/** The enemy colour changed. */
	FSimpleMulticastDelegate OnEnemyColorChanged;

	/** What the main menu's join box starts with. */
	const FString& GetLastJoinAddress() const { return LastJoinAddress; }
	void SetLastJoinAddress(const FString& Address) { LastJoinAddress = Address; }

	static constexpr float MinSensitivity = 0.1f;
	static constexpr float MaxSensitivity = 3.f;

	static constexpr float DefaultFieldOfView = 90.f;
	static constexpr float MinFieldOfView = 70.f;
	static constexpr float MaxFieldOfView = 110.f;

private:
	/** Sets the volumes on every audio device, PIE instances included. */
	void ApplyVolumes();
	/** bPushMix the first time for a device; afterwards the mix is only brought up to date. */
	void ApplyVolumes(FAudioDevice& Device, bool bPushMix);
	/** A new device (a PIE instance, or the game's own at start) gets the volumes too. */
	void HandleAudioDeviceCreated(Audio::FDeviceId DeviceId);
	/** The volume mix and the categories' classes from UWDAudioSettings, loaded the first time. */
	void LoadVolumeAssets();

	UPROPERTY(Config)
	float LookSensitivity;

	UPROPERTY(Config)
	float AimSensitivity;

	UPROPERTY(Config)
	bool bInvertLook;

	UPROPERTY(Config)
	float FieldOfView;

	UPROPERTY(Config)
	float MasterVolume;

	/** By category Name; a category missing here is at full volume. */
	UPROPERTY(Config)
	TMap<FName, float> CategoryVolumes;

	UPROPERTY(Transient)
	TObjectPtr<USoundMix> VolumeMix;

	UPROPERTY(Transient)
	TMap<FName, TObjectPtr<USoundClass>> CategoryClasses;

	bool bVolumeAssetsLoaded = false;
	/** Devices the mix has been pushed on. */
	TSet<Audio::FDeviceId> MixedDevices;
	FDelegateHandle AudioDeviceCreatedHandle;

	UPROPERTY(Config)
	FString LastJoinAddress;

	UPROPERTY(Config)
	bool bShowDebugStats = false;

	UPROPERTY(Config)
	int32 EnemyColorIndex = 0;

	UPROPERTY(Config)
	float RenderScale = 0.f;
};
