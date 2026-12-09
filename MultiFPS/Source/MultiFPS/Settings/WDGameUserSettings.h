// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameUserSettings.h"
#include "Settings/WDCrosshairStyle.h"
#include "WDGameUserSettings.generated.h"

class FAudioDevice;
class USoundClass;
class USoundMix;
namespace Audio { using FDeviceId = uint32; }

/** 플레이어가 고르는 안티에일리어싱. 값 순서는 설정 화면 선택지 순서. */
UENUM()
enum class EWDAntiAliasing : uint8
{
	Off,
	FXAA,
	/** 원래 해상도에서 가볍다. 렌더 해상도를 낮추면 흐려진다. */
	TAA,
	/** 업스케일 품질이 좋고 더 무겁다. */
	TSR,
};

/**
 * 플레이어 본인의 설정. 이 머신의 GameUserSettings.ini에 저장된다: 엔진 비디오 설정, 시점 감도,
 * 시야각, 볼륨, 메인 메뉴에서 마지막으로 접속한 주소. 키 바인딩은 Enhanced Input의
 * 유저 설정, 언어는 엔진의 culture(WDLanguage)이며 각자의 시스템이 저장한다.
 * 엔진의 GameUserSettingsClassName으로 지정한다.
 */
UCLASS(Config = GameUserSettings, ConfigDoNotCheckDefaults)
class MULTIFPS_API UWDGameUserSettings : public UGameUserSettings
{
	GENERATED_BODY()

public:
	UWDGameUserSettings();

	virtual void BeginDestroy() override;

	/** 엔진의 설정 객체. 엔진이 다른 클래스로 설정되어 있으면 null. */
	static UWDGameUserSettings* Get();

	virtual void SetToDefaults() override;
	virtual void LoadSettings(bool bForceReload = false) override;
	virtual void ApplyNonResolutionSettings() override;
	/** 플레이어가 고른 렌더 스케일을 유지한다. 아니면 레벨이 자기 값을 가져온다. */
	virtual void SetOverallScalabilityLevel(int32 Value) override;

	/** 렌더 스케일과 상관없이 모든 그룹이 공유하는 품질 레벨. 직접 섞었으면 INDEX_NONE. */
	int32 GetGraphicsQuality() const;

	/**
	 * 하드웨어 벤치마크(몇 초)로 품질을 골라 적용 · 저장하고 고른 레벨을 돌려준다(그룹이 갈리면 INDEX_NONE).
	 * 기준값은 DefaultScalability.ini PerfIndexThresholds — 이 프로젝트에서 잰 fps에 맞춰 둠.
	 */
	int32 RunAutoDetect();
	/** 이 PC에서 아직 자동 감지를 안 했거나 품질 단계가 바뀐 뒤 처음이면 한 번 돌린다. 게임 시작 때. */
	void RunAutoDetectIfNeeded();

	EWDAntiAliasing GetAntiAliasing() const { return static_cast<EWDAntiAliasing>(AntiAliasing); }
	void SetAntiAliasing(EWDAntiAliasing Method) { AntiAliasing = static_cast<uint8>(Method); }

	bool IsMotionBlurEnabled() const { return bMotionBlur; }
	void SetMotionBlurEnabled(bool bEnabled) { bMotionBlur = bEnabled; }

	static constexpr EWDAntiAliasing DefaultAntiAliasing = EWDAntiAliasing::TAA;

	/** 업스케일 전에 장면을 그리는 화면 해상도의 퍼센트. 0이면 그래픽 품질을 따른다. */
	float GetRenderScale() const { return RenderScale; }
	void SetRenderScale(float Percent);

	/** 마우스 시점 감도 배율. */
	float GetLookSensitivity() const { return LookSensitivity; }
	void SetLookSensitivity(float Value);

	/** 조준 중 시점 감도에 곱한다. */
	float GetAimSensitivity() const { return AimSensitivity; }
	void SetAimSensitivity(float Value);

	bool IsLookInverted() const { return bInvertLook; }
	void SetLookInverted(bool bInverted) { bInvertLook = bInverted; }

	/** 설정을 적용한 시점 입력: 감도, bAiming일 때의 조준 배율, 반전된 피치. */
	FVector2D ScaleLookInput(const FVector2D& Input, bool bAiming) const;

	/** 기본 시점의 수평 시야각(도). */
	float GetFieldOfView() const { return FieldOfView; }
	void SetFieldOfView(float Degrees);

	/**
	 * 기본 시야각 기준으로 만든 DesignFieldOfView(카메라, 무기 조준, 관전)를 플레이어의 시야각에 맞게 바꾼다.
	 * 기본 시점 대비 확대율은 유지되므로 조준 시 확대 정도는 같다.
	 */
	float ScaleFieldOfView(float DesignFieldOfView) const;

	float GetMasterVolume() const { return MasterVolume; }
	/** 설정을 적용하기 전에 즉시 반영된다. */
	void SetMasterVolume(float Value);

	/** UWDAudioSettings 카테고리 중 Name에 해당하는 볼륨. 플레이어가 정하기 전에는 최대. */
	float GetCategoryVolume(FName Category) const;
	/** 설정을 적용하기 전에 즉시 반영된다. */
	void SetCategoryVolume(FName Category, float Value);

	/** 프레임 속도와 타이밍 오버레이(UWDDebugStatsWidget). 해당 키로 켜고 끈다. */
	bool IsDebugStatsShown() const { return bShowDebugStats; }
	void SetDebugStatsShown(bool bShown) { bShowDebugStats = bShown; }

	/**
	 * 적을 몸과 HUD에 표시하는 색. 색각 이상 플레이어용이며 GetEnemyColorNames의 인덱스다.
	 * 0은 빨강.
	 */
	int32 GetEnemyColorIndex() const { return EnemyColorIndex; }
	void SetEnemyColorIndex(int32 Index);
	FLinearColor GetEnemyColor() const;
	static TArray<FText> GetEnemyColorNames();

	FSimpleMulticastDelegate OnEnemyColorChanged;

	const FWDCrosshairStyle& GetCrosshair() const { return Crosshair; }
	/** 범위를 맞춰 저장하고 바뀌었으면 알린다(설정 화면 미리보기). HUD 조준선은 매 프레임 그려서 바로 읽는다. */
	void SetCrosshair(const FWDCrosshairStyle& Style);

	FSimpleMulticastDelegate OnCrosshairChanged;

	/** 메인 메뉴 접속 입력란의 초기값. */
	const FString& GetLastJoinAddress() const { return LastJoinAddress; }
	void SetLastJoinAddress(const FString& Address) { LastJoinAddress = Address; }

	static constexpr float MinSensitivity = 0.1f;
	static constexpr float MaxSensitivity = 3.f;

	static constexpr float DefaultFieldOfView = 90.f;
	static constexpr float MinFieldOfView = 70.f;
	static constexpr float MaxFieldOfView = 110.f;

private:
	/** 모든 오디오 디바이스(PIE 인스턴스 포함)에 볼륨을 적용한다. */
	void ApplyVolumes();
	/** 디바이스에 처음에는 bPushMix, 이후에는 믹스만 갱신한다. */
	void ApplyVolumes(FAudioDevice& Device, bool bPushMix);
	/** 새 디바이스(PIE 인스턴스나 게임 자체의 시작)에도 볼륨을 적용한다. */
	void HandleAudioDeviceCreated(Audio::FDeviceId DeviceId);
	/** UWDAudioSettings의 볼륨 믹스와 카테고리 클래스. 처음에 불러온다. */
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

	/** 카테고리 Name별. 여기 없는 카테고리는 최대 볼륨. */
	UPROPERTY(Config)
	TMap<FName, float> CategoryVolumes;

	UPROPERTY(Transient)
	TObjectPtr<USoundMix> VolumeMix;

	UPROPERTY(Transient)
	TMap<FName, TObjectPtr<USoundClass>> CategoryClasses;

	bool bVolumeAssetsLoaded = false;
	/** 믹스를 적용한 디바이스들. */
	TSet<Audio::FDeviceId> MixedDevices;
	FDelegateHandle AudioDeviceCreatedHandle;

	UPROPERTY(Config)
	FString LastJoinAddress;

	UPROPERTY(Config)
	bool bShowDebugStats = false;

	UPROPERTY(Config)
	int32 EnemyColorIndex = 0;

	UPROPERTY(Config)
	FWDCrosshairStyle Crosshair;

	UPROPERTY(Config)
	float RenderScale = 0.f;

	/** EWDAntiAliasing. */
	UPROPERTY(Config)
	uint8 AntiAliasing = static_cast<uint8>(DefaultAntiAliasing);

	/** 경쟁 FPS 관례대로 기본 끔(움직일 때 적이 번져 보임). */
	UPROPERTY(Config)
	bool bMotionBlur = false;

	/** 마지막 자동 감지 때의 AutoDetectVersion. 다르면 다음 시작에 다시 감지. */
	UPROPERTY(Config)
	int32 AutoDetectedVersion = 0;

	/** 품질 단계나 감지 기준을 바꾸면 올린다 → 모든 PC가 한 번 다시 감지. */
	static constexpr int32 AutoDetectVersion = 2;
};
