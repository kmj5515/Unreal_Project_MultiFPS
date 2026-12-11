// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "TimerManager.h"
#include "WDHUDElementWidget.generated.h"

class AWDCharacter;
class AWDGameState;
class AWDPlayerController;
class AWDPlayerState;
class UCanvasPanel;
class UCanvasPanelSlot;
class UProgressBar;
class UTextBlock;

/**
 * 로컬 플레이어 HUD의 한 부분(예: 생명력, 킬피드). UWDPlayerHUDWidget이 화면 전체에 올리고 로컬
 * 플레이어의 컨텍스트가 도착하거나 바뀔 때 넘겨준다: 게임 상태, PlayerState, 플레이어가 걸어서 조종하는 캐릭터(탑승
 * 중이거나 스폰 전이면 null).
 *
 * 요소는 Tick하지 않는다. On...Changed 훅에서 컨텍스트의 이벤트에 바인딩하고(이전 것은 해제) 그 이벤트로
 * 갱신한다. 카운트다운, 페이드처럼 시간에 따라 도는 것은 타이머로 처리하며, 세거나 페이드할 것이 있을 때만 돈다.
 *
 * 디자이너 레이아웃이 없으면 요소가 코드로 기본 레이아웃을 만든다. 블루프린트 서브클래스가 자체 레이아웃을 쓰고
 * BindWidgetOptional 위젯을 이름으로 바인딩할 수 있다.
 */
UCLASS(Abstract, meta = (DisableNativeTick))
class MULTIFPS_API UWDHUDElementWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	/** UWDPlayerHUDWidget이 호출한다. null이면 해제. 바뀔 때마다 이전 객체에서 해제하고 새 객체에 바인딩한다. */
	void SetGameState(AWDGameState* NewGameState);
	void SetPlayerState(AWDPlayerState* NewPlayerState);
	void SetCharacter(AWDCharacter* NewCharacter);
	void SetScoreboardShown(bool bShown);
	/** PlayerState는 그대로인 채 로컬 플레이어의 팀이 바뀌었다. */
	void NotifyLocalTeamChanged() { OnLocalTeamChanged(); }

	/** 화면 가운데를 덮는 메뉴(상점 · 지도 · 게임 메뉴)가 열린 동안 HUD가 이 요소를 접는다. 반투명 메뉴 뒤로 비쳐 겹치는 가운데 요소용. */
	virtual bool HidesUnderMenu() const { return false; }

protected:
	virtual void NativeOnInitialized() override;
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;

	/** 화면 전체 Root를 이 요소의 기본 레이아웃으로 채운다. */
	virtual void BuildDefaultLayout(UCanvasPanel& Root) {}

	/**
	 * NativePaint로 직접 그리고 그 내용이 알림 없이 매 프레임 바뀌면 true.
	 * Slate 전역 무효화(DefaultEngine.ini)는 바뀌었다고 알린 위젯만 다시 그리므로, true면 이 위젯만 매 프레임 다시 그린다(volatile).
	 */
	virtual bool PaintsEveryFrame() const { return false; }

	/** 소유 컨트롤러의 이벤트. 요소가 화면에 있는 동안 바인딩된다. */
	virtual void BindController(AWDPlayerController& Controller) {}
	virtual void UnbindController(AWDPlayerController& Controller) {}

	virtual void OnGameStateChanged(AWDGameState* OldGameState, AWDGameState* NewGameState) {}
	virtual void OnPlayerStateChanged(AWDPlayerState* OldPlayerState, AWDPlayerState* NewPlayerState) {}
	virtual void OnCharacterChanged(AWDCharacter* OldCharacter, AWDCharacter* NewCharacter) {}
	virtual void OnScoreboardShownChanged() {}
	virtual void OnLocalTeamChanged() {}

	AWDGameState* GetWDGameState() const { return CurrentGameState.Get(); }
	AWDPlayerState* GetWDPlayerState() const { return CurrentPlayerState.Get(); }
	AWDCharacter* GetCharacter() const { return CurrentCharacter.Get(); }
	AWDPlayerController* GetWDController() const;
	bool IsScoreboardShown() const { return bScoreboardShown; }

	/** 로컬 플레이어의 팀. 없으면 INDEX_NONE. */
	int32 GetLocalTeam() const;
	double GetWorldTime() const;

	/** Handle이 이미 돌고 있지 않으면 StopTimer까지 Interval초마다 Method를 실행한다. */
	template <typename UserClass>
	void StartTimer(FTimerHandle& Handle, UserClass* Object, void (UserClass::*Method)(), float Interval)
	{
		UWorld* World = GetWorld();
		if (World && !World->GetTimerManager().IsTimerActive(Handle))
		{
			World->GetTimerManager().SetTimer(Handle, Object, Method, Interval, true);
		}
	}
	void StopTimer(FTimerHandle& Handle);

	// 기본 레이아웃을 만드는 헬퍼
	UTextBlock* MakeText(int32 FontSize, const FLinearColor& Color);
	UProgressBar* MakeBar(const FLinearColor& Color);
	/** Content를 Anchor 위치의 Root에 추가한다. Alignment 지점이 Offset만큼 떨어지고 크기는 내용에 맞춘다. */
	static UCanvasPanelSlot* AddToCanvas(UCanvasPanel& Root, UWidget* Content, const FVector2D& Anchor, const FVector2D& Alignment, const FVector2D& Offset);

	/** Text가 표시된 글과 다를 때만 바꿔서, 그대로인 표시는 레이아웃 작업을 하지 않게 한다. */
	static void SetTextIfChanged(UTextBlock* TextBlock, const FText& NewText);
	static void SetVisible(UWidget* Widget, bool bVisible);

private:
	void ClearContext();

	TWeakObjectPtr<AWDGameState> CurrentGameState;
	TWeakObjectPtr<AWDPlayerState> CurrentPlayerState;
	TWeakObjectPtr<AWDCharacter> CurrentCharacter;
	TWeakObjectPtr<AWDPlayerController> BoundController;
	bool bScoreboardShown = false;
};
