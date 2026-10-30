// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Comms/WDChatTypes.h"
#include "Game/WDKillfeedEntry.h"
#include "UI/WDHUDElementWidget.h"
#include "WDHUDFeedElements.generated.h"

class AWDPlayerController;
class UVerticalBox;

/** 최근 킬, 최신이 아래. 일정 시간 뒤 사라진다. 우상단. */
UCLASS(meta = (DisableNativeTick))
class MULTIFPS_API UWDKillfeedWidget : public UWDHUDElementWidget
{
	GENERATED_BODY()

protected:
	virtual void BuildDefaultLayout(UCanvasPanel& Root) override;
	virtual void BindController(AWDPlayerController& Controller) override;
	virtual void UnbindController(AWDPlayerController& Controller) override;
	virtual void NativeDestruct() override;

	UPROPERTY(EditDefaultsOnly, Category = "HUD", meta = (ClampMin = "0", Units = "s"))
	float EntryLifetime = 6.f;

	UPROPERTY(EditDefaultsOnly, Category = "HUD", meta = (ClampMin = "1"))
	int32 MaxEntries = 5;

	UPROPERTY(BlueprintReadOnly, Category = "HUD", meta = (BindWidgetOptional))
	TObjectPtr<UVerticalBox> EntryBox;

private:
	struct FEntry
	{
		TWeakObjectPtr<UWidget> Row;
		double Time = 0.0;
	};

	void HandleKillfeedEntry(const FWDKillfeedEntry& Entry);
	/** 각 행의 마지막 1초를 페이드하고 만료된 행을 지운다. */
	void UpdateEntries();
	UWidget* MakeRow(const FWDKillfeedEntry& Entry);

	TArray<FEntry> Entries;
	FTimerHandle FadeTimer;
};

/**
 * 왼쪽 가장자리의 최근 채팅 메시지, 최신이 아래이며 각각 일정 시간 뒤 사라진다. 채팅 입력창(UWDChatWidget)이
 * 같은 자리에 메시지를 직접 보여주므로 열려 있는 동안은 숨긴다.
 */
UCLASS(meta = (DisableNativeTick))
class MULTIFPS_API UWDChatLogWidget : public UWDHUDElementWidget
{
	GENERATED_BODY()

protected:
	virtual void BuildDefaultLayout(UCanvasPanel& Root) override;
	virtual void BindController(AWDPlayerController& Controller) override;
	virtual void UnbindController(AWDPlayerController& Controller) override;
	virtual void NativeDestruct() override;

	UPROPERTY(EditDefaultsOnly, Category = "HUD", meta = (ClampMin = "0", Units = "s"))
	float LineLifetime = 10.f;

	UPROPERTY(EditDefaultsOnly, Category = "HUD", meta = (ClampMin = "1"))
	int32 MaxLines = 6;

	UPROPERTY(BlueprintReadOnly, Category = "HUD", meta = (BindWidgetOptional))
	TObjectPtr<UVerticalBox> LineBox;

private:
	struct FLine
	{
		TWeakObjectPtr<UWidget> Row;
		double Time = 0.0;
	};

	void HandleChatReceived(const FWDChatMessage& Message);
	void HandleInputOpenChanged(bool bOpen);
	/** 각 줄의 마지막 1초를 페이드하고 만료된 줄을 지운다. */
	void UpdateLines();

	TArray<FLine> Lines;
	FTimerHandle FadeTimer;
};

/**
 * 프레임 레이트, 프레임 시간, 게임·렌더·GPU 시간과 핑을 미니맵 옆에 보여준다. 플레이어가 켠 동안만 표시한다(디버그 통계
 * 키 F3, UWDGameUserSettings에 기억). 표시 중에만 타이머로 읽는다.
 */
UCLASS(meta = (DisableNativeTick))
class MULTIFPS_API UWDDebugStatsWidget : public UWDHUDElementWidget
{
	GENERATED_BODY()

protected:
	virtual void BuildDefaultLayout(UCanvasPanel& Root) override;
	virtual void BindController(AWDPlayerController& Controller) override;
	virtual void UnbindController(AWDPlayerController& Controller) override;
	virtual void NativeDestruct() override;

	/** 프레임 레이트를 평균 내는 구간이기도 하다. */
	UPROPERTY(EditDefaultsOnly, Category = "HUD", meta = (ClampMin = "0.05", Units = "s"))
	float UpdateInterval = 0.25f;

	UPROPERTY(BlueprintReadOnly, Category = "HUD", meta = (BindWidgetOptional))
	TObjectPtr<UWidget> StatsPanel;

	/** 프레임 레이트와 프레임 시간. */
	UPROPERTY(BlueprintReadOnly, Category = "HUD", meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> FrameText;

	/** 게임, 렌더, GPU 시간. */
	UPROPERTY(BlueprintReadOnly, Category = "HUD", meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> ThreadText;

	UPROPERTY(BlueprintReadOnly, Category = "HUD", meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> NetText;

private:
	/** 설정에 따라 오버레이를 보이거나 숨기고, 보이는 동안만 타이머를 돌린다. */
	void HandleDebugStatsToggled();
	void Refresh();

	uint64 LastFrameCounter = 0;
	double LastRefreshTime = 0.0;
	FTimerHandle UpdateTimer;
};

/** 플레이어에게 보내는 짧은 메시지(AWDPlayerController::ShowNotice). 최신 것을 NoticeDuration 동안 보여준다. 상단 중앙. */
UCLASS(meta = (DisableNativeTick))
class MULTIFPS_API UWDNoticeWidget : public UWDHUDElementWidget
{
	GENERATED_BODY()

protected:
	virtual void BuildDefaultLayout(UCanvasPanel& Root) override;
	virtual void BindController(AWDPlayerController& Controller) override;
	virtual void UnbindController(AWDPlayerController& Controller) override;
	virtual void NativeDestruct() override;

	UPROPERTY(EditDefaultsOnly, Category = "HUD", meta = (ClampMin = "0.5", Units = "s"))
	float NoticeDuration = 5.f;

	UPROPERTY(BlueprintReadOnly, Category = "HUD", meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> NoticeText;

private:
	void HandleNotice(const FText& Message);
	void HideNotice();

	FTimerHandle HideTimer;
};
