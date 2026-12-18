// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Game/WDEconomyTypes.h"
#include "UI/WDHUDElementWidget.h"
#include "WDHUDPlayerElements.generated.h"

class AWDMenuStage;
class AWDPlayerController;
class AWDDeviceWeapon;
class AWDWeapon;
class UAbilitySystemComponent;
class UBorder;
class UHorizontalBox;
class UImage;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UProgressBar;
class UTextBlock;
class UVerticalBox;
class UWDFlashEffectComponent;
struct FOnAttributeChangeData;

/** 생명력과 방어구 바, 잔액, 방금 들어온 보상. 좌하단. */
UCLASS(meta = (DisableNativeTick))
class MULTIFPS_API UWDVitalsWidget : public UWDHUDElementWidget
{
	GENERATED_BODY()

protected:
	virtual void BuildDefaultLayout(UCanvasPanel& Root) override;
	virtual void BindController(AWDPlayerController& Controller) override;
	virtual void UnbindController(AWDPlayerController& Controller) override;
	virtual void OnPlayerStateChanged(AWDPlayerState* OldPlayerState, AWDPlayerState* NewPlayerState) override;
	virtual void OnCharacterChanged(AWDCharacter* OldCharacter, AWDCharacter* NewCharacter) override { RefreshVitals(); }

	/** 보상이 잔액 위에 머무는 초. 그동안 같은 종류가 또 들어오면 합쳐진다. */
	UPROPERTY(EditDefaultsOnly, Category = "HUD", meta = (ClampMin = "0", Units = "s"))
	float RewardLifetime = 2.5f;

	UPROPERTY(BlueprintReadOnly, Category = "HUD", meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> HealthText;

	/** 방어구가 없으면 숨긴다. */
	UPROPERTY(BlueprintReadOnly, Category = "HUD", meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> ArmorText;

	UPROPERTY(BlueprintReadOnly, Category = "HUD", meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> MoneyText;

	/** 최근 보상마다 한 줄, 최신이 아래. */
	UPROPERTY(BlueprintReadOnly, Category = "HUD", meta = (BindWidgetOptional))
	TObjectPtr<UVerticalBox> RewardBox;

private:
	struct FReward
	{
		EWDRewardReason Reason = EWDRewardReason::Kill;
		int32 Amount = 0;
		int32 Experience = 0;
		double Time = 0.0;
		TWeakObjectPtr<UTextBlock> Text;
	};

	void HandleAttributeChanged(const FOnAttributeChangeData& Data);
	void HandleMoneyChanged(AWDPlayerState* ChangedPlayerState);
	void HandleRewardReceived(EWDRewardReason Reason, int32 Amount, int32 Experience);
	/** 같은 방식으로 페이드되는 보상 줄을 추가한다. */
	UTextBlock* AddLine(const FLinearColor& Color);
	/** RewardTimer로 보상을 페이드하고 지운다. */
	void UpdateRewards();

	void RefreshVitals();
	void RefreshMoney();
	/** 체력 · 방어구를 보일 플레이어: 평소엔 나, 죽어서 팀원을 관전하는 동안은 그 팀원. */
	AWDPlayerState* GetVitalsPlayer() const;
	/** GetVitalsPlayer가 바뀌었으면 체력 · 방어구 변경 이벤트를 그 플레이어에 다시 건다. */
	void RebindVitals();
	TWeakObjectPtr<AWDPlayerState> VitalsPlayer;
	static FText DescribeReward(const FReward& Reward);

	TArray<FReward> Rewards;
	TWeakObjectPtr<UAbilitySystemComponent> BoundAbilitySystem;
	TArray<FDelegateHandle> AttributeHandles;
	FTimerHandle RewardTimer;
	int32 ShownHealth = INDEX_NONE;
	int32 ShownArmor = INDEX_NONE;
	int32 ShownMoney = INDEX_NONE;
};

/** 로컬 플레이어가 걸어서 무기를 든 동안 무기 이름, 탄창, 예비 탄, 재장전 상태. 우하단. */
UCLASS(meta = (DisableNativeTick))
class MULTIFPS_API UWDWeaponInfoWidget : public UWDHUDElementWidget
{
	GENERATED_BODY()

protected:
	virtual void BuildDefaultLayout(UCanvasPanel& Root) override;
	virtual void OnCharacterChanged(AWDCharacter* OldCharacter, AWDCharacter* NewCharacter) override;
	virtual void NativeDestruct() override;

	UPROPERTY(BlueprintReadOnly, Category = "HUD", meta = (BindWidgetOptional))
	TObjectPtr<UWidget> WeaponPanel;

	UPROPERTY(BlueprintReadOnly, Category = "HUD", meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> WeaponNameText;

	UPROPERTY(BlueprintReadOnly, Category = "HUD", meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> AmmoText;

	/** `" / reserve"` 형식이며 재장전 중에는 "RELOADING". */
	UPROPERTY(BlueprintReadOnly, Category = "HUD", meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> ReserveText;

private:
	void BindWeapon(AWDWeapon* NewWeapon);
	void HandleWeaponChanged(AWDWeapon* NewWeapon, AWDWeapon* OldWeapon);
	void HandleAmmoChanged(AWDWeapon* Weapon);
	void HandleReloadStarted(AWDWeapon* Weapon);
	void HandleCharacterStateChanged(AWDCharacter* ChangedCharacter);
	void HandleReloadFinished();

	void Refresh();

	TWeakObjectPtr<AWDWeapon> BoundWeapon;
	FTimerHandle ReloadTimer;
	bool bReloading = false;
};

/**
 * 요원 능력 칸, 들고 있으면 폭탄: 병사가 능력/폭탄 슬롯에 가진 것마다 슬롯 순서로 아이콘 칸을 둔다. 하단 중앙.
 * 칸은 SlotMaterial(원형 쿨다운)에 무기 Icon을 넣어 그리고, 아래에 키와 충전 점을 둔다. 충전이 돌아오는 동안
 * 원형으로 차오르며 남은 초를 보이고, 궁극기는 점이 포인트이고 원형이 포인트 진행도다. 든 것과 충전된 궁극기는
 * ActiveMaterial 테두리로 강조한다. 충전이 돌아오는 중일 때만 타이머로 다시 그린다.
 */
UCLASS(meta = (DisableNativeTick))
class MULTIFPS_API UWDAbilitiesWidget : public UWDHUDElementWidget
{
	GENERATED_BODY()

protected:
	virtual void NativeOnInitialized() override;
	virtual void BuildDefaultLayout(UCanvasPanel& Root) override;
	virtual void OnCharacterChanged(AWDCharacter* OldCharacter, AWDCharacter* NewCharacter) override;
	virtual void OnPlayerStateChanged(AWDPlayerState* OldPlayerState, AWDPlayerState* NewPlayerState) override;
	virtual void NativeDestruct() override;

	/** 든 능력과 폭탄마다 카드를 만든다. */
	UPROPERTY(BlueprintReadOnly, Category = "HUD", meta = (BindWidgetOptional))
	TObjectPtr<UHorizontalBox> CardRow;

	/** 장치 시전(AWDCharacter::BeginCast) 동안만 보인다: 장치 이름과 진행 막대. */
	UPROPERTY(BlueprintReadOnly, Category = "HUD", meta = (BindWidgetOptional))
	TObjectPtr<UWidget> CastPanel;

	UPROPERTY(BlueprintReadOnly, Category = "HUD", meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> CastText;

	UPROPERTY(BlueprintReadOnly, Category = "HUD", meta = (BindWidgetOptional))
	TObjectPtr<UProgressBar> CastBar;

	/** 조준 아래: 든 장치의 조준 대상(AWDDeviceWeapon::GetShownAimTarget)이 있을 때만 "장치 → 이름 · 정보". */
	UPROPERTY(BlueprintReadOnly, Category = "HUD", meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> AimTargetText;

	/** 칸 바탕 · 아이콘 · 원형 쿨다운. 텍스처 파라미터 IconParameter, 스칼라 파라미터 CooldownParameter(남은 비율 0~1). */
	UPROPERTY(EditDefaultsOnly, Category = "HUD")
	TSoftObjectPtr<UMaterialInterface> SlotMaterial = TSoftObjectPtr<UMaterialInterface>(FSoftObjectPath(TEXT("/Game/Assets/Art/UI/Material/MI/M_SkillSlotMaster_Inst.M_SkillSlotMaster_Inst")));

	/** 든 능력과 충전된 궁극기 위에 겹치는 테두리. */
	UPROPERTY(EditDefaultsOnly, Category = "HUD")
	TSoftObjectPtr<UMaterialInterface> ActiveMaterial = TSoftObjectPtr<UMaterialInterface>(FSoftObjectPath(TEXT("/Game/Assets/Art/UI/Material/MI/MI_SkillSlotActiveOrbit.MI_SkillSlotActiveOrbit")));

	UPROPERTY(EditDefaultsOnly, Category = "HUD")
	FName IconParameter = TEXT("SkillIcon");

	UPROPERTY(EditDefaultsOnly, Category = "HUD")
	FName CooldownParameter = TEXT("CoolDownRemainingPercent");

	UPROPERTY(EditDefaultsOnly, Category = "HUD", meta = (ClampMin = "16"))
	float SlotSize = 80.f;

	/** 충전이 돌아오는 동안 다시 그리는 주기. 원형이 끊겨 보이지 않을 만큼. */
	UPROPERTY(EditDefaultsOnly, Category = "HUD", meta = (ClampMin = "0.01", Units = "s"))
	float RechargeRedrawInterval = 0.05f;

private:
	struct FCard
	{
		TWeakObjectPtr<AWDWeapon> Weapon;
		TWeakObjectPtr<UImage> Icon;
		TWeakObjectPtr<UMaterialInstanceDynamic> IconMaterial;
		TWeakObjectPtr<UImage> Active;
		TWeakObjectPtr<UTextBlock> NameText;
		TWeakObjectPtr<UTextBlock> KeyText;
		TWeakObjectPtr<UTextBlock> RechargeText;
		TWeakObjectPtr<UHorizontalBox> PipRow;
		TArray<TWeakObjectPtr<UBorder>> Pips;
	};

	/** 칸 하나를 만들어 CardRow에 넣는다. */
	FCard MakeCard(AWDWeapon& Weapon, UMaterialInterface* SlotFill, UMaterialInterface* ActiveFrame);
	/** Card의 점을 Count개로 맞추고 앞의 Filled개를 채운다. */
	void SetPips(FCard& Card, int32 Count, int32 Filled);

	void HandleWeaponsChanged();
	void HandleWeaponChanged(AWDWeapon* NewWeapon, AWDWeapon* OldWeapon);
	void HandleAmmoChanged(AWDWeapon* Weapon);
	void HandleCharacterStateChanged(AWDCharacter* ChangedCharacter);
	void HandleUltimatePointsChanged(AWDPlayerState* PlayerState);
	void HandleCastChanged(AWDCharacter* ChangedCharacter);
	void HandleAimTargetChanged(AWDDeviceWeapon* Device);
	/** 든 장치의 조준 대상 알림을 받는다. 무기가 바뀔 때마다 다시 묶는다. */
	void BindAimDevice(AWDWeapon* Weapon);
	void RefreshCast();
	/** 무기 슬롯 밖에서 든 것마다 카드를 두고 충전 수를 따라간다. */
	void RebuildCards();
	void UnbindCards();
	void Refresh();

	TArray<FCard> Cards;
	FTimerHandle RechargeTimer;
	/** 시전 중에만 돈다. */
	FTimerHandle CastTimer;
	TWeakObjectPtr<AWDDeviceWeapon> AimDevice;
};

/**
 * 무기의 탄퍼짐에 따라 벌어지고 조준하면 사라지는 조준선. 퍼짐이 없는 무기는 점, 그리고 히트 마커. Paint에서 그린다.
 * 퍼짐과 조준은 변하는 동안만 타이머로 읽는다: 발사 후 블룸이 회복될 때까지와 조준이 움직이는 동안.
 */
UCLASS(meta = (DisableNativeTick))
class MULTIFPS_API UWDCrosshairWidget : public UWDHUDElementWidget
{
	GENERATED_BODY()

public:
	virtual bool HidesUnderMenu() const override { return true; }

protected:
	virtual void BindController(AWDPlayerController& Controller) override;
	virtual void UnbindController(AWDPlayerController& Controller) override;
	virtual void OnCharacterChanged(AWDCharacter* OldCharacter, AWDCharacter* NewCharacter) override;
	virtual void OnScoreboardShownChanged() override;
	virtual void NativeDestruct() override;
	virtual bool PaintsEveryFrame() const override { return true; }
	virtual int32 NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

	UPROPERTY(EditDefaultsOnly, Category = "HUD", meta = (ClampMin = "0", Units = "s"))
	float HitMarkerLifetime = 0.25f;

	/** 퍼짐이 변하는 동안 읽는 주기. */
	UPROPERTY(EditDefaultsOnly, Category = "HUD", meta = (ClampMin = "0.005", Units = "s"))
	float SpreadUpdateInterval = 1.f / 60.f;

	/** 퍼짐이 멈춰 있을 때 읽는 주기. 이동 · 점프는 이벤트가 없어 이 주기로 알아챈다. */
	UPROPERTY(EditDefaultsOnly, Category = "HUD", meta = (ClampMin = "0.005", Units = "s"))
	float SpreadIdleInterval = 0.1f;

private:
	void BindWeapon(AWDWeapon* NewWeapon);
	void HandleWeaponChanged(AWDWeapon* NewWeapon, AWDWeapon* OldWeapon);
	void HandleCharacterStateChanged(AWDCharacter* ChangedCharacter);
	void HandleSpreadMayChange();
	void HandleShotFired(AWDWeapon* Weapon);
	void HandleHitConfirmed(bool bKilled, bool bHeadshot);

	/** 퍼짐, 시야각, 조준을 읽는다. 퍼짐이 변하는 동안은 빠르게, 멈추면 느리게 다시 읽는다. */
	void UpdateSpread();
	void SetSpreadTimer(float Interval);

	TWeakObjectPtr<AWDWeapon> BoundWeapon;
	FDelegateHandle AimMovingHandle;
	FTimerHandle SpreadTimer;
	float SpreadTimerInterval = 0.f;

	bool bShowCrosshair = false;
	bool bDot = false;
	float SpreadAngle = 0.f;
	float HalfFOV = 45.f;
	float Opacity = 1.f;

	double LastHitTime = -1.0;
	bool bLastHitKilled = false;
	bool bLastHitHeadshot = false;
};

/**
 * 스코프 무기를 들면 화면을 덮는 스코프: 렌즈 밖은 검게, 안에는 조준선과 눈금. Paint에서 그린다.
 * 1인칭 애니메이션의 스코프 상태가 바뀔 때만 켜고 끄며, 켤 때 검은 화면에서 짧게 밝아진다.
 * MVP 하이라이트를 1인칭으로 보는 동안엔 내 병사 대신 주인공 모형의 스코프 상태를 따른다.
 */
UCLASS(meta = (DisableNativeTick))
class MULTIFPS_API UWDScopeWidget : public UWDHUDElementWidget
{
	GENERATED_BODY()

protected:
	virtual void NativeOnInitialized() override;
	virtual void OnCharacterChanged(AWDCharacter* OldCharacter, AWDCharacter* NewCharacter) override;
	virtual void OnGameStateChanged(AWDGameState* OldGameState, AWDGameState* NewGameState) override;
	virtual bool PaintsEveryFrame() const override { return true; }
	virtual int32 NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

	/** 화면 높이 대비 렌즈 지름. */
	UPROPERTY(EditDefaultsOnly, Category = "HUD", meta = (ClampMin = "0.1", ClampMax = "1"))
	float LensDiameter = 0.95f;

	UPROPERTY(EditDefaultsOnly, Category = "HUD", meta = (ClampMin = "0", Units = "s"))
	float FadeInTime = 0.15f;

private:
	void HandleScopedChanged();
	void HandlePhaseChanged(AWDGameState* ChangedGameState);
	/** 결과 화면 무대에 붙어 하이라이트 시작 · 끝을 받는다. */
	void RefreshStage();
	void HandleHighlightChanged();
	void SetHighlightSubject(AWDCharacter* Subject);

	TWeakObjectPtr<AWDMenuStage> BoundStage;
	/** 1인칭 하이라이트의 주인공 모형. 있으면 내 병사 대신 이 스코프 상태를 보인다. */
	TWeakObjectPtr<AWDCharacter> HighlightSubject;
	double ScopedTime = -1.0;
};

/**
 * 시야 좁힘(아틀라스 Q): 걸린 동안 화면 가장자리부터 짙게 어두워져 가운데만 보인다. 끝나기 전 FadeOutTime 동안 걷힌다.
 * 걸리거나 늘 때(OnNearsighted) 켜고, 끝 시각에 타이머로 끈다.
 */
UCLASS(meta = (DisableNativeTick))
class MULTIFPS_API UWDNearsightWidget : public UWDHUDElementWidget
{
	GENERATED_BODY()

protected:
	virtual void NativeOnInitialized() override;
	virtual void OnCharacterChanged(AWDCharacter* OldCharacter, AWDCharacter* NewCharacter) override;
	virtual bool PaintsEveryFrame() const override { return true; }
	virtual int32 NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

	/** 화면 높이 대비 맑게 보이는 가운데 지름. */
	UPROPERTY(EditDefaultsOnly, Category = "HUD", meta = (ClampMin = "0.05", ClampMax = "1"))
	float ClearDiameter = 0.35f;

	UPROPERTY(EditDefaultsOnly, Category = "HUD", meta = (ClampMin = "0", Units = "s"))
	float FadeOutTime = 0.6f;

private:
	void HandleNearsighted(AWDCharacter* Character);
	/** 서버 시계로 남은 시간. */
	float GetTimeLeft() const;

	FTimerHandle HideTimer;
};

/**
 * 시간에 걸쳐 회복받는 동안 화면 가장자리가 초록으로 은은하게 맥동한다(몸 둘레 알갱이는 본인에게 안 보여서).
 * 캐릭터 HealCue의 OnHealingChanged로 켜고, 끝나면 FadeOutTime 뒤 타이머로 끈다. Paint에서 그린다.
 */
UCLASS(meta = (DisableNativeTick))
class MULTIFPS_API UWDHealScreenWidget : public UWDHUDElementWidget
{
	GENERATED_BODY()

protected:
	virtual void NativeOnInitialized() override;
	virtual void NativeDestruct() override;
	virtual void OnCharacterChanged(AWDCharacter* OldCharacter, AWDCharacter* NewCharacter) override;
	virtual bool PaintsEveryFrame() const override { return true; }
	virtual int32 NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

	UPROPERTY(EditDefaultsOnly, Category = "HUD")
	FLinearColor Color = FLinearColor(0.15f, 1.f, 0.35f, 0.22f);

	/** 화면 대각선 절반 대비, 빛이 시작되는 안쪽 반지름. */
	UPROPERTY(EditDefaultsOnly, Category = "HUD", meta = (ClampMin = "0", ClampMax = "1"))
	float InnerRadius = 0.4f;

	/** 초당 맥동 횟수. */
	UPROPERTY(EditDefaultsOnly, Category = "HUD", meta = (ClampMin = "0"))
	float PulseRate = 0.9f;

	UPROPERTY(EditDefaultsOnly, Category = "HUD", meta = (ClampMin = "0", Units = "s"))
	float FadeInTime = 0.25f;

	UPROPERTY(EditDefaultsOnly, Category = "HUD", meta = (ClampMin = "0", Units = "s"))
	float FadeOutTime = 0.5f;

private:
	void HandleHealingChanged();
	void Bind(AWDCharacter* Character);
	void Unbind(AWDCharacter* Character);

	TWeakObjectPtr<AWDCharacter> BoundCharacter;
	FTimerHandle HideTimer;
	bool bHealing = false;
	/** 마지막으로 켜지거나 꺼진 월드 시각. */
	double ChangedTime = 0.0;
};

/**
 * 아드레날린(전류 폭주) 중 본인 화면: 가장자리가 빠른 맥박으로 주황빛이 돌고, 달리는 속도만큼 가장자리에서 바깥으로 속도선이 흐른다.
 * 시작 때 한 번 번쩍이고 끝나기 전 FadeOutTime 동안 걷힌다. 캐릭터 OnSurgeChanged · OnDied로 켜고 끝 시각에 타이머로 끈다.
 */
UCLASS(meta = (DisableNativeTick))
class MULTIFPS_API UWDSurgeScreenWidget : public UWDHUDElementWidget
{
	GENERATED_BODY()

protected:
	virtual void NativeOnInitialized() override;
	virtual void NativeDestruct() override;
	virtual void OnCharacterChanged(AWDCharacter* OldCharacter, AWDCharacter* NewCharacter) override;
	virtual bool PaintsEveryFrame() const override { return true; }
	virtual int32 NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

	UPROPERTY(EditDefaultsOnly, Category = "HUD")
	FLinearColor Color = FLinearColor(1.f, 0.45f, 0.08f, 0.16f);

	/** 분당 맥박. */
	UPROPERTY(EditDefaultsOnly, Category = "HUD", meta = (ClampMin = "1"))
	float HeartRate = 120.f;

	/** 속도선 개수. */
	UPROPERTY(EditDefaultsOnly, Category = "HUD", meta = (ClampMin = "0"))
	int32 StreakCount = 36;

	/** 이 속도(cm/s)에서 속도선이 가장 진하다. 멈춰 있으면 안 보인다. */
	UPROPERTY(EditDefaultsOnly, Category = "HUD", meta = (ClampMin = "1", Units = "cm/s"))
	float FullStreakSpeed = 600.f;

	UPROPERTY(EditDefaultsOnly, Category = "HUD", meta = (ClampMin = "0", Units = "s"))
	float FadeOutTime = 1.f;

private:
	void HandleSurgeChanged(AWDCharacter* Character);

	TWeakObjectPtr<AWDCharacter> BoundCharacter;
	FTimerHandle HideTimer;
	/** 마지막으로 시작되거나 늘어난 월드 시각(번쩍임). */
	double StartTime = -1.0;
};

/**
 * 섬광에 맞은 본인 화면(UWDFlashEffectComponent의 값을 매 프레임 읽어 그림): 흰 막, 그 위에 터진 순간의 멈춘 장면(잔상),
 * 섬광이 있던 화면 자리의 노르스름한 눈부신 자국. 컨트롤러 OnFlashed로 켜고, 다 걷히면 타이머로 끈다.
 */
UCLASS(meta = (DisableNativeTick))
class MULTIFPS_API UWDFlashScreenWidget : public UWDHUDElementWidget
{
	GENERATED_BODY()

protected:
	virtual void NativeOnInitialized() override;
	virtual void NativeDestruct() override;
	virtual void BindController(AWDPlayerController& Controller) override;
	virtual void UnbindController(AWDPlayerController& Controller) override;
	virtual bool PaintsEveryFrame() const override { return true; }
	virtual int32 NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

	/** 흰 막 색(알파는 무시). 순백보다 살짝 따뜻하게. */
	UPROPERTY(EditDefaultsOnly, Category = "HUD")
	FLinearColor VeilColor = FLinearColor(1.f, 0.99f, 0.96f);

	/** 잔상에 곱하는 색. 밝게 바래 보이도록 1 근처. */
	UPROPERTY(EditDefaultsOnly, Category = "HUD")
	FLinearColor AfterimageTint = FLinearColor(1.f, 0.97f, 0.9f);

	UPROPERTY(EditDefaultsOnly, Category = "HUD")
	FLinearColor BurnCoreColor = FLinearColor(1.f, 0.85f, 0.35f);

	/** 자국 둘레 번짐 색(보색 잔상 느낌). */
	UPROPERTY(EditDefaultsOnly, Category = "HUD")
	FLinearColor BurnHaloColor = FLinearColor(0.55f, 0.35f, 0.9f);

	/** 화면 높이 대비 자국 반지름. */
	UPROPERTY(EditDefaultsOnly, Category = "HUD", meta = (ClampMin = "0", ClampMax = "1"))
	float BurnRadius = 0.06f;

private:
	void HandleFlashed();
	const UWDFlashEffectComponent* GetFlash() const;

	FTimerHandle HideTimer;
	/** NativePaint가 const라 매 프레임 리소스만 바꿔 끼운다. */
	mutable FSlateBrush AfterimageBrush;
};

/**
 * 피해 화면:조준선 둘레에서 피해가 온 방향을 가리키는 쐐기(시야에 따라 돎), 맞는 순간 화면 가장자리 붉은 번쩍임(피해량만큼),
 * 체력이 LowHealthFraction 아래면 가장자리가 심장 박동처럼 붉게 뛴다. 피해 · 체력 이벤트로 켜고, Paint에서 그린다.
 */
UCLASS(meta = (DisableNativeTick))
class MULTIFPS_API UWDDamageIndicatorWidget : public UWDHUDElementWidget
{
	GENERATED_BODY()

protected:
	virtual void NativeOnInitialized() override;
	virtual void BindController(AWDPlayerController& Controller) override;
	virtual void UnbindController(AWDPlayerController& Controller) override;
	virtual void OnPlayerStateChanged(AWDPlayerState* OldPlayerState, AWDPlayerState* NewPlayerState) override;
	virtual void NativeDestruct() override;
	virtual bool PaintsEveryFrame() const override { return true; }
	virtual int32 NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

	UPROPERTY(EditDefaultsOnly, Category = "HUD", meta = (ClampMin = "0", Units = "s"))
	float IndicatorLifetime = 1.5f;

	/** 이만큼의 피해(한 발 또는 100cm 안 연타 합)에 방향 쐐기가 가장 진하다. */
	UPROPERTY(EditDefaultsOnly, Category = "HUD", meta = (ClampMin = "1"))
	float FullDamage = 40.f;

	/** 맞는 순간 가장자리 빛. A는 FullDamage 이상 맞았을 때의 진하기. */
	UPROPERTY(EditDefaultsOnly, Category = "HUD")
	FLinearColor HitFlashColor = FLinearColor(0.7f, 0.02f, 0.f, 0.45f);

	UPROPERTY(EditDefaultsOnly, Category = "HUD", meta = (ClampMin = "0.01", Units = "s"))
	float HitFlashTime = 0.45f;

	/** 체력 비율이 이 아래면 가장자리가 뛴다(0이면 끔). */
	UPROPERTY(EditDefaultsOnly, Category = "HUD", meta = (ClampMin = "0", ClampMax = "1"))
	float LowHealthFraction = 0.3f;

	/** A는 체력이 거의 없을 때의 진하기. */
	UPROPERTY(EditDefaultsOnly, Category = "HUD")
	FLinearColor LowHealthColor = FLinearColor(0.45f, 0.f, 0.f, 0.5f);

	/** 분당 심장 박동. */
	UPROPERTY(EditDefaultsOnly, Category = "HUD", meta = (ClampMin = "1"))
	float HeartRate = 75.f;

private:
	struct FIndicator
	{
		FVector SourceLocation = FVector::ZeroVector;
		double Time = 0.0;
		float Damage = 0.f;
	};

	void HandleDamageTaken(const FVector& SourceLocation, float Damage);
	void HandleHealthChanged(const FOnAttributeChangeData& Data);
	void RefreshLowHealth();
	/** 만료된 표시 · 번쩍임을 지우고, 그릴 것이 없으면 위젯을 숨긴다. */
	void PruneIndicators();
	bool IsFlashing(double Now) const;

	TArray<FIndicator> Indicators;
	FTimerHandle PruneTimer;
	double HitTime = -1.0;
	float HitStrength = 0.f;
	/** 0이면 체력 충분, 1이면 거의 없음. */
	float LowHealthStrength = 0.f;
	TWeakObjectPtr<UAbilitySystemComponent> BoundAbilitySystem;
	FDelegateHandle HealthHandle;
};
