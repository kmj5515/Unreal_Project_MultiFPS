// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "InputCoreTypes.h"
#include "UI/WDMenuWidget.h"
#include "UserSettings/EnhancedInputUserSettings.h"
#include "WDSettingsWidget.generated.h"

class UButton;
class USlider;
class UPanelWidget;
class UTextBlock;
class UWidgetSwitcher;

DECLARE_DELEGATE_OneParam(FWDOnSettingChoiceChanged, int32 /*Index*/);
DECLARE_DELEGATE_OneParam(FWDOnSettingValueChanged, float /*Value*/);
DECLARE_DELEGATE_TwoParams(FWDOnKeySlotClicked, FName /*MappingName*/, EPlayerMappableKeySlot /*Slot*/);

/**
 * 짧은 목록에서 고르는 설정: 이름, 그리고 이전/다음 버튼으로 고르며 끝에서 순환한다.
 *
 * 디자이너 레이아웃이 없으면 위젯이 코드로 기본 레이아웃을 만든다. 블루프린트 서브클래스는 자체 레이아웃을 쓰고
 * BindWidgetOptional 위젯을 이름으로 바인딩할 수 있다.
 */
UCLASS(meta = (DisableNativeTick))
class MULTIFPS_API UWDSettingChoiceWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	/** Label이 비어 있으면 라벨 열을 뺀다. 좁은 행의 선택용. */
	void Setup(const FText& Label, const TArray<FText>& InOptions, int32 Selected);
	/** OnChanged를 부르지 않고 Index를 표시한다. */
	void SetSelected(int32 Index);
	int32 GetSelected() const { return Selected; }

	FWDOnSettingChoiceChanged OnChanged;

protected:
	virtual void NativeOnInitialized() override;

	UPROPERTY(BlueprintReadOnly, Category = "Settings", meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> LabelText;

	UPROPERTY(BlueprintReadOnly, Category = "Settings", meta = (BindWidgetOptional))
	TObjectPtr<UButton> PreviousButton;

	UPROPERTY(BlueprintReadOnly, Category = "Settings", meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> ValueText;

	UPROPERTY(BlueprintReadOnly, Category = "Settings", meta = (BindWidgetOptional))
	TObjectPtr<UButton> NextButton;

private:
	void BuildDefaultLayout();
	UFUNCTION()
	void HandlePrevious();
	UFUNCTION()
	void HandleNext();
	void Step(int32 Delta);

	TArray<FText> Options;
	int32 Selected = 0;
};

/**
 * 값 범위가 있는 설정: 이름, 슬라이더, 퍼센트나 배율로 표시한 값.
 *
 * 디자이너 레이아웃이 없으면 위젯이 코드로 기본 레이아웃을 만든다. 블루프린트 서브클래스는 자체 레이아웃을 쓰고
 * BindWidgetOptional 위젯을 이름으로 바인딩할 수 있다.
 */
/** 슬라이더가 값을 표시하는 방식. */
enum class EWDSettingValueFormat : uint8
{
	/** x1.00 */
	Multiplier,
	/** 0~1을 0%~100%로 */
	Percent,
	/** 정수 도 */
	Degrees,
	/** 정수 그대로(조준선 크기 등) */
	Integer,
};

UCLASS(meta = (DisableNativeTick))
class MULTIFPS_API UWDSettingSliderWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	void Setup(const FText& Label, float Min, float Max, float Step, EWDSettingValueFormat InFormat);
	/** OnChanged를 부르지 않고 Value를 표시한다. */
	void SetValue(float Value);

	FWDOnSettingValueChanged OnChanged;

protected:
	virtual void NativeOnInitialized() override;

	UPROPERTY(BlueprintReadOnly, Category = "Settings", meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> LabelText;

	UPROPERTY(BlueprintReadOnly, Category = "Settings", meta = (BindWidgetOptional))
	TObjectPtr<USlider> ValueSlider;

	UPROPERTY(BlueprintReadOnly, Category = "Settings", meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> ValueText;

private:
	void BuildDefaultLayout();
	UFUNCTION()
	void HandleSliderChanged(float Value);
	void ShowValue(float Value);

	EWDSettingValueFormat Format = EWDSettingValueFormat::Multiplier;
};

/**
 * 조작 하나: 이름과 키 슬롯 두 개의 버튼. 슬롯을 클릭하면 설정 화면이 새 키를 기다리게 한다.
 *
 * 디자이너 레이아웃이 없으면 위젯이 코드로 기본 레이아웃을 만든다. 블루프린트 서브클래스는 자체 레이아웃을 쓰고
 * BindWidgetOptional 위젯을 이름으로 바인딩할 수 있다.
 */
UCLASS(meta = (DisableNativeTick))
class MULTIFPS_API UWDKeyBindingWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	void Setup(FName InMappingName, const FText& Label);
	/** 첫째·둘째 슬롯의 키. 유효하지 않은 키는 미지정으로 표시한다. WaitingSlot은 키 입력 대기로 표시한다. */
	void SetKeys(const FKey& Primary, const FKey& Secondary, EPlayerMappableKeySlot WaitingSlot);

	FName GetMappingName() const { return MappingName; }

	FWDOnKeySlotClicked OnSlotClicked;

protected:
	virtual void NativeOnInitialized() override;

	UPROPERTY(BlueprintReadOnly, Category = "Settings", meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> LabelText;

	UPROPERTY(BlueprintReadOnly, Category = "Settings", meta = (BindWidgetOptional))
	TObjectPtr<UButton> PrimaryButton;

	UPROPERTY(BlueprintReadOnly, Category = "Settings", meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> PrimaryText;

	UPROPERTY(BlueprintReadOnly, Category = "Settings", meta = (BindWidgetOptional))
	TObjectPtr<UButton> SecondaryButton;

	UPROPERTY(BlueprintReadOnly, Category = "Settings", meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> SecondaryText;

private:
	void BuildDefaultLayout();
	UFUNCTION()
	void HandlePrimaryClicked();
	UFUNCTION()
	void HandleSecondaryClicked();

	FName MappingName;
};

/**
 * 설정 화면. 매치 중에는 게임 메뉴에서, 메인 메뉴에서는 직접 메뉴 레이어에 열린다. 페이지: 일반(언어), 조작(시점 감도와
 * 키 재설정), 조준선(미리보기와 모양), 비디오, 오디오.
 *
 * 변경은 즉시 적용되고 화면이 닫힐 때 저장된다: 비디오·시점·볼륨은 UWDGameUserSettings, 키는 Enhanced
 * Input 사용자 설정, 언어는 WDLanguage. 나열되는 키는 모든 프로젝트 입력 설정(UWDInputSettings)의
 * 재설정 가능한 것이며, 매핑 컨텍스트 순서대로 표시 카테고리별로 묶는다.
 *
 * 디자이너 레이아웃이 없으면 위젯이 코드로 기본 레이아웃을 만든다. 블루프린트 서브클래스는 자체 레이아웃을 쓰고
 * BindWidgetOptional 위젯을 이름으로 바인딩할 수 있다. 페이지별 행은 해당 패널에 들어간다.
 */
UCLASS(meta = (DisableNativeTick))
class MULTIFPS_API UWDSettingsWidget : public UWDMenuWidget
{
	GENERATED_BODY()

public:
	UWDSettingsWidget(const FObjectInitializer& ObjectInitializer);

protected:
	virtual void NativeOnInitialized() override;
	virtual void NativeOnActivated() override;
	virtual void NativeOnDeactivated() override;
	virtual UWidget* NativeGetDesiredFocusTarget() const override;
	virtual const UInputAction* GetToggleAction(const UWDPlayerInputConfig& Config) const override;
	/** 키를 기다리는 동안 다른 곳이 보기 전에 다음 키나 마우스 버튼을 가져간다. */
	virtual FReply NativeOnPreviewKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent) override;
	virtual FReply NativeOnPreviewMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;

	UPROPERTY(EditDefaultsOnly, Category = "Settings")
	TSubclassOf<UWDSettingChoiceWidget> ChoiceClass;

	UPROPERTY(EditDefaultsOnly, Category = "Settings")
	TSubclassOf<UWDSettingSliderWidget> SliderClass;

	UPROPERTY(EditDefaultsOnly, Category = "Settings")
	TSubclassOf<UWDKeyBindingWidget> KeyBindingClass;

	/** 제공하는 프레임 레이트 상한. 0은 제한 없음. */
	UPROPERTY(EditDefaultsOnly, Category = "Settings")
	TArray<int32> FrameRateLimits;

	/** 제공하는 렌더 스케일(퍼센트). 0은 그래픽 품질을 따름. */
	UPROPERTY(EditDefaultsOnly, Category = "Settings")
	TArray<float> RenderScales;

	/** 페이지마다 하나씩, 페이지 버튼 순서대로 보여준다. */
	UPROPERTY(BlueprintReadOnly, Category = "Settings", meta = (BindWidgetOptional))
	TObjectPtr<UWidgetSwitcher> PageSwitcher;

	UPROPERTY(BlueprintReadOnly, Category = "Settings", meta = (BindWidgetOptional))
	TObjectPtr<UPanelWidget> PageButtonList;

	UPROPERTY(BlueprintReadOnly, Category = "Settings", meta = (BindWidgetOptional))
	TObjectPtr<UPanelWidget> GeneralList;

	UPROPERTY(BlueprintReadOnly, Category = "Settings", meta = (BindWidgetOptional))
	TObjectPtr<UPanelWidget> ControlsList;

	UPROPERTY(BlueprintReadOnly, Category = "Settings", meta = (BindWidgetOptional))
	TObjectPtr<UPanelWidget> CrosshairList;

	UPROPERTY(BlueprintReadOnly, Category = "Settings", meta = (BindWidgetOptional))
	TObjectPtr<UPanelWidget> VideoList;

	UPROPERTY(BlueprintReadOnly, Category = "Settings", meta = (BindWidgetOptional))
	TObjectPtr<UPanelWidget> AudioList;

	/** 현재 페이지의 설정(조작 페이지는 모든 키)을 기본값으로 되돌린다. */
	UPROPERTY(BlueprintReadOnly, Category = "Settings", meta = (BindWidgetOptional))
	TObjectPtr<UButton> ResetButton;

	UPROPERTY(BlueprintReadOnly, Category = "Settings", meta = (BindWidgetOptional))
	TObjectPtr<UButton> BackButton;

	/** 키 변경 결과, 또는 키 입력을 기다리는 동안 누를 것. */
	UPROPERTY(BlueprintReadOnly, Category = "Settings", meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> MessageText;

private:
	enum class EPage : uint8 { General, Controls, Crosshair, Video, Audio };

	void BuildDefaultLayout();
	/** 처음 화면이 열릴 때 한 번 행을 만든다. */
	void BuildRows();
	void BuildKeyRows();
	void BuildCrosshairRows();
	void RefreshCrosshairRows();
	/** 모든 행에 저장된 값을 표시한다. */
	void RefreshRows();
	void RefreshKeyRows();
	void ShowPage(EPage Page);
	void ShowMessage(const FText& Message, const FLinearColor& Color);

	UWDSettingChoiceWidget* AddChoice(UPanelWidget* List, const FText& Label, const TArray<FText>& Options);
	UWDSettingSliderWidget* AddSlider(UPanelWidget* List, const FText& Label, float Min, float Max, float Step, EWDSettingValueFormat Format);
	void AddHeader(UPanelWidget* List, const FText& Label);
	/** 라벨 열 + 버튼 하나인 행. */
	UButton* AddButtonRow(UPanelWidget* List, const FText& Label, const FText& ButtonLabel);

	UFUNCTION()
	void HandleGeneralPageClicked() { ShowPage(EPage::General); }
	UFUNCTION()
	void HandleControlsPageClicked() { ShowPage(EPage::Controls); }
	UFUNCTION()
	void HandleCrosshairPageClicked() { ShowPage(EPage::Crosshair); }
	UFUNCTION()
	void HandleVideoPageClicked() { ShowPage(EPage::Video); }
	UFUNCTION()
	void HandleAudioPageClicked() { ShowPage(EPage::Audio); }
	UFUNCTION()
	void HandleResetClicked();
	UFUNCTION()
	void HandleBackClicked();
	void HandleKeySlotClicked(FName MappingName, EPlayerMappableKeySlot KeySlot);
	/** Key를 기다리는 슬롯에 매핑한다. 유효하지 않은 키는 해제. */
	void FinishKeyCapture(const FKey& Key);
	void CancelKeyCapture();

	void HandleLanguageChanged(int32 Index);
	void HandleQualityChanged(int32 Index);
	void HandleRenderScaleChanged(int32 Index);
	void HandleWindowModeChanged(int32 Index);
	void HandleResolutionChanged(int32 Index);
	void HandleVSyncChanged(int32 Index);
	void HandleFrameRateChanged(int32 Index);
	void HandleAntiAliasingChanged(int32 Index);
	void HandleMotionBlurChanged(int32 Index);
	/** Index가 먼저: 델리게이트 페이로드(Group)는 뒤에 붙는다. */
	void HandleDetailChanged(int32 Index, int32 Group);
	UFUNCTION()
	void HandleAutoDetectClicked();
	/** 변경 후 비디오 설정을 적용하고 저장한다. */
	void ApplyVideo();

	UEnhancedInputUserSettings* GetInputUserSettings() const;

	EPage CurrentPage = EPage::General;
	bool bRowsBuilt = false;

	TArray<FString> Languages;
	TArray<FIntPoint> Resolutions;

	UPROPERTY(Transient)
	TObjectPtr<UWDSettingChoiceWidget> LanguageChoice;
	UPROPERTY(Transient)
	TObjectPtr<UWDSettingChoiceWidget> EnemyColorChoice;
	UPROPERTY(Transient)
	TObjectPtr<UWDSettingSliderWidget> LookSlider;
	UPROPERTY(Transient)
	TObjectPtr<UWDSettingSliderWidget> AimSlider;
	UPROPERTY(Transient)
	TObjectPtr<UWDSettingChoiceWidget> InvertChoice;
	UPROPERTY(Transient)
	TObjectPtr<UWDSettingChoiceWidget> QualityChoice;
	UPROPERTY(Transient)
	TObjectPtr<UWDSettingChoiceWidget> RenderScaleChoice;
	UPROPERTY(Transient)
	TObjectPtr<UWDSettingChoiceWidget> WindowModeChoice;
	UPROPERTY(Transient)
	TObjectPtr<UWDSettingChoiceWidget> ResolutionChoice;
	UPROPERTY(Transient)
	TObjectPtr<UWDSettingChoiceWidget> VSyncChoice;
	UPROPERTY(Transient)
	TObjectPtr<UWDSettingChoiceWidget> FrameRateChoice;
	UPROPERTY(Transient)
	TObjectPtr<UWDSettingChoiceWidget> AntiAliasingChoice;
	UPROPERTY(Transient)
	TObjectPtr<UWDSettingChoiceWidget> MotionBlurChoice;
	/** 품질 그룹별 세부 행, WDSettingsStyle::QualityGroups 순서. */
	UPROPERTY(Transient)
	TArray<TObjectPtr<UWDSettingChoiceWidget>> DetailChoices;
	UPROPERTY(Transient)
	TObjectPtr<UWDSettingSliderWidget> VolumeSlider;
	/** UWDAudioSettings의 볼륨 카테고리마다 하나, Name 기준. */
	UPROPERTY(Transient)
	TMap<FName, TObjectPtr<UWDSettingSliderWidget>> CategoryVolumeSliders;

	/** 조준선 행. 끔/켬은 선택(0 = 끔), 크기는 슬라이더. */
	UPROPERTY(Transient)
	TObjectPtr<UWDSettingChoiceWidget> CrosshairColorChoice;
	UPROPERTY(Transient)
	TObjectPtr<UWDSettingSliderWidget> CrosshairOpacitySlider;
	UPROPERTY(Transient)
	TObjectPtr<UWDSettingChoiceWidget> CrosshairOutlineChoice;
	UPROPERTY(Transient)
	TObjectPtr<UWDSettingChoiceWidget> CrosshairDotChoice;
	UPROPERTY(Transient)
	TObjectPtr<UWDSettingSliderWidget> CrosshairDotSizeSlider;
	UPROPERTY(Transient)
	TObjectPtr<UWDSettingChoiceWidget> CrosshairLinesChoice;
	UPROPERTY(Transient)
	TObjectPtr<UWDSettingSliderWidget> CrosshairLengthSlider;
	UPROPERTY(Transient)
	TObjectPtr<UWDSettingSliderWidget> CrosshairThicknessSlider;
	UPROPERTY(Transient)
	TObjectPtr<UWDSettingSliderWidget> CrosshairGapSlider;
	UPROPERTY(Transient)
	TObjectPtr<UWDSettingChoiceWidget> CrosshairSpreadChoice;

	UPROPERTY(Transient)
	TObjectPtr<UWDSettingSliderWidget> FieldOfViewSlider;
	UPROPERTY(Transient)
	TArray<TObjectPtr<UWDKeyBindingWidget>> KeyRows;
	UPROPERTY(Transient)
	TArray<TObjectPtr<UButton>> PageButtons;

	/** 키를 기다리는 조작과 슬롯. 기다리지 않으면 None. */
	FName WaitingMapping;
	EPlayerMappableKeySlot WaitingSlot = EPlayerMappableKeySlot::Unspecified;
};
