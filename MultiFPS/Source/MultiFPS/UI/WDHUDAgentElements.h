// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Audio/WDVoiceLine.h"
#include "UI/WDHUDElementWidget.h"
#include "WDHUDAgentElements.generated.h"

class UVerticalBox;

/** 요원 대사 자막(UWDVoiceComponent). "이름(요원): 말" 한 줄씩, 최신이 아래. 아래 가운데 능력 바 위. */
UCLASS(meta = (DisableNativeTick))
class MULTIFPS_API UWDVoiceSubtitleWidget : public UWDHUDElementWidget
{
	GENERATED_BODY()

protected:
	virtual void BuildDefaultLayout(UCanvasPanel& Root) override;
	virtual void BindController(AWDPlayerController& Controller) override;
	virtual void UnbindController(AWDPlayerController& Controller) override;
	virtual void NativeDestruct() override;

	/** 목소리가 끝난 뒤 자막이 더 머무는 시간. */
	UPROPERTY(EditDefaultsOnly, Category = "HUD", meta = (ClampMin = "0", Units = "s"))
	float LingerTime = 1.5f;

	UPROPERTY(EditDefaultsOnly, Category = "HUD", meta = (ClampMin = "1"))
	int32 MaxLines = 3;

	UPROPERTY(BlueprintReadOnly, Category = "HUD", meta = (BindWidgetOptional))
	TObjectPtr<UVerticalBox> LineBox;

private:
	struct FLine
	{
		TWeakObjectPtr<UWidget> Row;
		double EndTime = 0.0;
	};

	void HandleSubtitle(const FWDVoiceSubtitle& Subtitle);
	/** 각 줄의 마지막 0.5초를 페이드하고 끝난 줄을 지운다. */
	void UpdateLines();

	TArray<FLine> Lines;
	FTimerHandle FadeTimer;
};

/**
 * 능력 도움말 키(F1)를 누르는 동안 내 요원의 역할 · 설명과 능력마다 키 · 이름 · 설명(AWDWeapon::Description)을
 * 화면 가운데에 보인다. 열 때마다 지금 요원으로 다시 만든다.
 */
UCLASS(meta = (DisableNativeTick))
class MULTIFPS_API UWDAbilityHelpWidget : public UWDHUDElementWidget
{
	GENERATED_BODY()

protected:
	virtual void BuildDefaultLayout(UCanvasPanel& Root) override;
	virtual void BindController(AWDPlayerController& Controller) override;
	virtual void UnbindController(AWDPlayerController& Controller) override;
	virtual void OnPlayerStateChanged(AWDPlayerState* OldPlayerState, AWDPlayerState* NewPlayerState) override;

	UPROPERTY(EditDefaultsOnly, Category = "HUD", meta = (ClampMin = "200"))
	float PanelWidth = 1040.f;

	/** 초상화 한 변. 초상화가 없는 요원은 역할 색으로 채운다. */
	UPROPERTY(EditDefaultsOnly, Category = "HUD", meta = (ClampMin = "0"))
	float PortraitSize = 168.f;

	UPROPERTY(BlueprintReadOnly, Category = "HUD", meta = (BindWidgetOptional))
	TObjectPtr<UWidget> HelpPanel;

	UPROPERTY(BlueprintReadOnly, Category = "HUD", meta = (BindWidgetOptional))
	TObjectPtr<UVerticalBox> HelpBox;

private:
	void HandleHelpRequested(bool bVisible);
	void Rebuild();

	bool bRequested = false;
};
