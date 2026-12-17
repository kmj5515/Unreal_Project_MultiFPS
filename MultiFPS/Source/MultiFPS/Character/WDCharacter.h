// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "AbilitySystemInterface.h"
#include "ActiveGameplayEffectHandle.h"
#include "GenericTeamAgentInterface.h"
#include "Perception/AISightTargetInterface.h"
#include "WDPingTarget.h"
#include "Character/WDBombAction.h"
#include "WDCharacter.generated.h"

class UAbilitySystemComponent;
class UAnimSequence;
class USoundBase;
class AWDDeviceWeapon;
class AWDGameState;
class AWDPlayerState;
struct FGameplayEffectContextHandle;
class UGameplayAbility;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UMeshComponent;
class UCameraComponent;
class USpringArmComponent;
class UStaticMeshComponent;
class UWDAttributeSet;
class UWDCharacterInputConfig;
class UWDCharacterMovementComponent;
class UWDEquipmentComponent;
class UWDFirstPersonAnimComponent;
class UWDFootstepComponent;
class UWDHealCueComponent;
class UWDSurgeCueComponent;
class UWDFirstPersonCameraComponent;
struct FInputActionValue;

/** 서버: 이 병사에게 피해를 준 플레이어 한 명과 그 합(방어구 몫 포함). 어시스트 판정용. */
struct FWDAttackerDamage
{
	TWeakObjectPtr<AWDPlayerState> Player;
	float Damage = 0.f;
};

/** 복제되어 모든 머신에서 같은 방향으로 쓰러지는 래그돌이 된다. */
USTRUCT()
struct FWDDeathState
{
	GENERATED_BODY()

	UPROPERTY()
	bool bIsDead = false;

	/** 킬러에서 멀어지는 수평 방향으로 몸을 민다. */
	UPROPERTY()
	FVector_NetQuantizeNormal FallDirection = FVector::ZeroVector;
};

/** 전류 폭주(AWDCharacter::StartSurge). 끝 시각은 서버 시계. */
USTRUCT()
struct FWDSurgeState
{
	GENERATED_BODY()

	UPROPERTY()
	double EndTime = 0.0;

	UPROPERTY()
	float MoveSpeedScale = 1.f;

	UPROPERTY()
	float ReloadTimeScale = 1.f;

	UPROPERTY()
	float KillExtension = 0.f;
};

/** 연막 잠행(AWDCharacter::StartSmokeStealth). 끝 시각은 서버 시계. */
USTRUCT()
struct FWDSmokeStealthState
{
	GENERATED_BODY()

	UPROPERTY()
	double EndTime = 0.0;

	UPROPERTY()
	float MoveSpeedScale = 1.f;
};

DECLARE_MULTICAST_DELEGATE_OneParam(FWDOnCharacterStateChanged, AWDCharacter* /*Character*/);

/**
 * 기본 플레이어 캐릭터. AbilitySystemComponent는 AWDPlayerState에 있고, 이 폰은 그 아바타다.
 *
 * 시점: 소유자는 FirstPersonCamera로 FirstPersonMesh를 보고, 다른 사람은 몸 메시를 본다.
 * 팔과 든 무기는 FirstPersonRig에 달리며, UWDFirstPersonAnimComponent가 절차적으로 움직인다.
 */
UCLASS()
class MULTIFPS_API AWDCharacter : public ACharacter, public IAbilitySystemInterface, public IGenericTeamAgentInterface,
	public IAISightTargetInterface, public IWDPingTarget
{
	GENERATED_BODY()

public:
	AWDCharacter(const FObjectInitializer& ObjectInitializer);

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void PossessedBy(AController* NewController) override;
	virtual void OnRep_PlayerState() override;
	virtual void NotifyControllerChanged() override;
	virtual void SetupPlayerInputComponent(UInputComponent* PlayerInputComponent) override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	virtual UAbilitySystemComponent* GetAbilitySystemComponent() const override;

	virtual FGenericTeamId GetGenericTeamId() const override;

	// IWDPingTarget: 살아 있는 다른 팀 병사만 적 핑. 죽으면 마커를 숨기고 핑도 못 찍는다
	virtual EWDPingKind GetPingKind(FGenericTeamId PingerTeam) const override;
	virtual bool IsPingMarkable() const override { return !IsDead(); }

	// IAISightTargetInterface: 기본 시야 판정과 같지만 사이의 연막이 봇에게서 이 캐릭터를 가린다
	virtual UAISense_Sight::EVisibilityResult CanBeSeenFrom(const FCanBeSeenFromContext& Context, FVector& OutSeenLocation,
		int32& OutNumberOfLoSChecksPerformed, int32& OutNumberOfAsyncLosCheckRequested, float& OutSightStrength,
		int32* UserData = nullptr, const FOnPendingVisibilityQueryProcessedDelegate* Delegate = nullptr) override;

	/**
	 * 서버: Duration 동안 섬광에 실명. 봇은 그동안 목표를 고르지 않고, 플레이어 화면은 하얘진다.
	 * Strength(0~1)는 섬광을 얼마나 정면으로 봤는지(화면 연출 세기), Origin은 터진 자리.
	 */
	void Blind(float Duration, float Strength, const FVector& Origin);

	/** 섬광에 실명 상태인지. 서버와 소유 클라이언트에서 유효하다. */
	bool IsBlinded() const;

	class AWDPlayerState* GetWDPlayerState() const;

	UWDCharacterMovementComponent* GetWDMovement() const;
	UWDEquipmentComponent* GetEquipment() const { return Equipment; }
	UCameraComponent* GetFirstPersonCamera() const;

	/** 3인칭 이동 클립. UWDCharacterAnimInstance가 재생한다. */
	const UAnimSequence* GetIdleClip() const { return IdleClip; }
	const UAnimSequence* GetWalkClip() const { return WalkClip; }
	const UAnimSequence* GetRunClip() const { return RunClip; }
	const UAnimSequence* GetFallClip() const { return FallClip; }
	/** 3인칭 몸을 Agent의 외형으로 조립한다. 보통은 플레이어 요원을 따라 저절로 불리고, 플레이어 없는 몸(진열대)은 직접 부른다. */
	void ApplyAppearance(const class UWDAgentDefinition* Agent);

	/** 1인칭 팔과 든 무기의 부모. */
	USceneComponent* GetFirstPersonRig() const { return FirstPersonRig; }
	USkeletalMeshComponent* GetFirstPersonMesh() const { return FirstPersonMesh; }
	UWDFirstPersonAnimComponent* GetFirstPersonAnim() const { return FirstPersonAnim; }
	UWDHealCueComponent* GetHealCue() const { return HealCue; }

	/** 캐릭터가 죽었다. 모든 머신에서 발생한다. */
	FWDOnCharacterStateChanged OnDied;

	/** 살아 있고, 제자리에 묶이지 않았고, 구매 시간이 끝났다. */
	UFUNCTION(BlueprintPure, Category = "Combat")
	bool CanUseWeapons() const;

	/** 폭탄 설치 · 해체 중에는 무기를 내리고 가만히 있는다. */
	bool IsHeldInPlace() const;

	/** 폭탄이 ActionCharacter가 바뀔 때 모든 머신에서 부른다. 해체 중엔 무기를 숨기고(손이 폭탄에), 몸 · 1인칭 동작이 이걸 본다. */
	void SetBombAction(EWDBombAction Action);
	EWDBombAction GetBombAction() const { return BombAction; }
	/** 지금 설치 · 해체를 시작한 뒤의 로컬 월드 시간(초). 하고 있지 않으면 0. */
	float GetBombActionElapsed() const;
	/** 손이 가는 곳(월드): 해체는 놓인 폭탄, 설치는 폭탄이 놓일 몸 앞(AWDBomb::PlantForward) 바닥. */
	FVector GetBombActionTarget() const;

	/** 로컬 플레이어가 든 장치(조준 치유 · 부활)의 대상으로 표시한다: 몸에 AbilityTargetColor 윤곽. 로컬 전용. */
	void SetAbilityTargeted(bool bTargeted);

	/**
	 * 장치 시전(AWDDeviceWeapon::CastTime). 그동안 무기를 바꾸거나 쏘지 못하고 MoveSpeedScale로 느려진다.
	 * 시전하는 어빌리티가 소유 클라이언트와 서버에서 각각 부른다.
	 */
	void BeginCast(float Duration, float MoveSpeedScale);
	void EndCast();
	bool IsCasting() const { return CastDuration > 0.f; }
	/** 지금 시전의 진행 0~1. 시전 중이 아니면 0. */
	float GetCastProgress() const;

	/** 시전이 시작되거나 끝났다. 소유 클라이언트와 서버에서만. */
	FWDOnCharacterStateChanged OnCastChanged;

	/** 방아쇠를 당긴다: 발사하거나 빈 탄창이면 재장전한다. 자동 무기는 StopFiring까지 계속 쏜다. */
	void StartFiring();
	void StopFiring();

	void Reload();

	/** 꺼내지 않고 bUseAtOnce 장치를 쓴다. 로컬 제어 전용이며 지금 쓸 수 없으면 false. */
	bool UseDeviceAtOnce(const AWDDeviceWeapon& Device);

	/** 이 캐릭터가 라운드의 폭탄을 손에 들고 있다. */
	bool IsHoldingBomb() const;

	/** 이 캐릭터가 버린 물건이 떨어질 지면: 조금 앞(bInFront), 벽 앞까지, 또는 발밑. */
	FVector FindDropSpot(bool bInFront) const;

	/** 사격 방향: 플레이어는 1인칭 카메라 전방, 시점이 없는 봇은 컨트롤 회전. */
	FVector GetAimDirection() const;

	UFUNCTION(BlueprintPure, Category = "Health")
	bool IsDead() const { return DeathState.bIsDead; }
	/** 죽을 때 몸이 넘어간 수평 방향(킬러 반대쪽). */
	FVector GetDeathFallDirection() const { return DeathState.FallDirection; }

	/**
	 * 이 화면에만 보이는 모형(결과 무대 · 하이라이트): 복제 안 하고, AI · 이동 · 충돌 · 1인칭 없이 Transform(캡슐 가운데)에 세운다.
	 * 외형(ApplyAppearance) · 무기는 부른 쪽이 입힌다.
	 */
	static AWDCharacter* SpawnPuppet(UWorld& World, TSubclassOf<AWDCharacter> PuppetClass, const FTransform& Transform);
	/** 모형을 FallDirection으로 쓰러뜨린다(래그돌). */
	void KillPuppet(const FVector& FallDirection);
	/**
	 * 모형을 뷰 타깃으로 1인칭으로 볼 때(하이라이트): 팔 · 1인칭 무기를 보이고 무기 연출을 1인칭 메시에서 낸다.
	 * 몸 · 3인칭 무기는 뷰 타깃 주인이라 "주인은 안 보기"로 숨는다. 무기를 주기 전에 부를 것(켜면 리그 아래가 모두 보임).
	 */
	void SetPuppetFirstPerson(bool bFirstPerson);
	bool IsPuppetFirstPerson() const { return bPuppetFirstPerson; }
	/** 모형의 조준 · 재장전 상태(하이라이트 표본). 모형은 능력 시스템이 없어 재장전을 태그 대신 이 값으로 둔다. 재장전이 켜질 때 무기 재장전 연출을 낸다. */
	void SetPuppetActions(bool bAiming, bool bReloading);
	bool IsPuppetReloading() const { return bPuppetReloading; }

	/** 서버: 막 되살아난 병사의 연출(전기 불꽃 · 짧은 치유 빛)을 지금 보이는 모든 머신에서 재생한다. */
	UFUNCTION(NetMulticast, Reliable)
	void MulticastRevived();

	/** 서버: 스캔처럼 Duration초 동안 적 미니맵에 병사를 표시한다. */
	void Reveal(float Duration);
	/** 지금 스캔으로 적에게 병사가 보이는지. */
	bool IsRevealed() const;

	/** 서버: Duration초 동안 시야가 좁아진다(아틀라스 Q 최루탄). 늘리기만 한다. 플레이어는 화면 가장자리가 어두워지고 봇은 가까운 적만 고른다. */
	void Nearsight(float Duration);
	/** 시야가 좁아진 상태인지(모든 머신). */
	bool IsNearsighted() const;
	/** 시야가 좁아지는 끝 서버 시각. */
	double GetNearsightedUntil() const { return NearsightedUntil; }
	/** 시야 좁힘이 걸리거나 늘었다. */
	FWDOnCharacterStateChanged OnNearsighted;

	/**
	 * 전류 폭주: Duration 동안 최고 속도 ×MoveSpeedScale, 재장전 시간 ×ReloadTimeScale. 소유 클라이언트(예측)와 서버가 각각 부르고,
	 * 서버 값이 복제되어 덮는다. 이동 컴포넌트가 서버 시계로 물어 예측과 서버가 같게 빨라진다.
	 */
	void StartSurge(float Duration, float MoveSpeedScale, float ReloadTimeScale, float KillExtension);
	/** 서버: 폭주 중 적을 처치하면 KillExtension만큼 늘린다. */
	void ExtendSurgeOnKill();
	bool IsSurging() const;
	float GetSurgeMoveSpeedScale() const { return IsSurging() ? Surge.MoveSpeedScale : 1.f; }
	float GetReloadTimeScale() const { return IsSurging() ? Surge.ReloadTimeScale : 1.f; }
	/** 폭주 남은 초. 아니면 0. */
	float GetSurgeTimeLeft() const;
	/** 폭주가 시작되거나 늘었다(모든 머신, 소유 클라이언트는 예측 때도). 끝은 남은 시간으로 각자 타이머를 건다. */
	FWDOnCharacterStateChanged OnSurgeChanged;

	/**
	 * 연막 잠행: Duration 동안 자기 연막 안에 있으면 최고 속도 ×MoveSpeedScale, 발소리 없음. 소유 클라이언트(예측)와 서버가 각각 부른다.
	 * 연막 판정은 복제된 구름 시작 시각으로 하므로 머신마다 같다.
	 */
	void StartSmokeStealth(float Duration, float MoveSpeedScale);
	/** 잠행 중이고 지금 자기 연막 안이다(모든 머신). */
	bool IsSmokeStealthed() const;
	float GetSmokeStealthMoveSpeedScale() const { return IsSmokeStealthed() ? SmokeStealth.MoveSpeedScale : 1.f; }

	/** 서버: 어시스트용으로, 이 병사를 해친 플레이어(자기 자신 제외)와 준 피해 합. 처음 해친 순서. */
	const TArray<FWDAttackerDamage>& GetAttackers() const { return Attackers; }

	/** 조준 입력이 눌려 있고 조준을 막는 것(사망, 폭탄, 노리쇠 당기는 중)이 없다. */
	UFUNCTION(BlueprintPure, Category = "Combat")
	bool IsAiming() const;

	/**
	 * 몸의 Bone에 맞은 피해 배율: 머리 또는 그 아래면 HeadshotMultiplier, 아니면 해당 본이나 가장 가까운
	 * 상위 본의 BoneDamageMultipliers, 없으면 1.
	 */
	float GetBoneDamageMultiplier(FName Bone, float HeadshotMultiplier) const;
	/** Bone에 맞은 것이 헤드샷인지: HeadBone 또는 그 아래. */
	bool IsHeadBone(FName Bone) const;
	FName GetHeadBone() const { return HeadBone; }

	/** 서버: 병사를 해친 마지막 피격이 헤드샷이었는지. 킬피드용. */
	bool WasLastHitHeadshot() const { return bLastHitHeadshot; }

	/**
	 * 탄에 맞은 몸이 움찔한다(연출만, 복제 없음). 각 머신이 피 효과를 내는 AWDWeapon::PlayImpactEffects에서 부르고
	 * 3인칭 애니메이션(UWDCharacterAnimInstance)이 읽는다. ShotDirection은 월드 방향.
	 */
	void PlayHitReact(const FVector& ShotDirection, FName Bone);
	/** 마지막 움찔임: 탄이 날아간 월드 방향, 머리였는지, 이 머신 월드 시간(없으면 음수). */
	const FVector& GetHitReactDirection() const { return HitReactDirection; }
	bool WasHitReactHead() const { return bHitReactHead; }
	double GetHitReactTime() const { return HitReactTime; }

	virtual void PostInitializeComponents() override;
	virtual void OnStartCrouch(float HalfHeightAdjust, float ScaledHalfHeightAdjust) override;
	virtual void OnEndCrouch(float HalfHeightAdjust, float ScaledHalfHeightAdjust) override;
	virtual void Landed(const FHitResult& Hit) override;

	/** 로컬 제어 캐릭터가 설정한 입력 설정. 그 전에는 null. */
	const UWDCharacterInputConfig* GetInputConfig() const { return LoadedInputConfig; }

	/** 소유 클라이언트가 설정해 서버에 알리고, 서버가 다른 모두에게 전달한다. */
	void SetAiming(bool bNewAiming);

protected:
	/** 이 폰을 PlayerState의 AbilitySystemComponent 아바타로 묶는다. 서버와 소유 클라이언트에서 실행된다. */
	void InitAbilitySystem();

	/** 서버: PlayerState의 어빌리티 시스템에 아직 없는 DefaultAbilities를 준다. */
	void GrantDefaultAbilities();

	/** 발사 어빌리티를 활성화한다. 무기 발사 간격이 지나기 전에는 조용히 실패한다. */
	void TryFire();

	/** 서버: 이 폰이 아바타인 동안 PlayerState의 체력이 0이 되는 것을 감시한다. */
	void BindHealthSet(UWDAttributeSet* HealthSet);
	void UnbindHealthSet();
	void HandleOutOfHealth(AActor* DamageInstigator, AActor* DamageCauser);
	/** 서버: 피해자에게 피해 방향을, 공격자에게 명중을 알린다. */
	void HandleDamaged(AActor* DamageInstigator, AActor* DamageCauser, float Damage);
	/** 서버: 헤드샷 여부를 기록한다. */
	void HandleDamageReceived(const FGameplayEffectContextHandle& Context, float Damage);

	UFUNCTION()
	void OnRep_DeathState();

	/** 캐릭터를 멈추고 몸을 래그돌로 바꾼다. 모든 머신에서 실행된다. */
	void ApplyDeath();

	/** 서버: 캐릭터를 완전히 죽이고 게임 모드에 알린다. */
	void Die(AActor* DamageInstigator, AActor* DamageCauser);

	UFUNCTION(Server, Reliable)
	void ServerSetAiming(bool bNewAiming);

	/** 카메라를 두며 웅크림 높이 변화를 부드럽게 한다. 모든 머신에서 실행된다. */
	void UpdateCameraOffset(float DeltaSeconds);

	/** 웅크림으로 캡슐이 움직여도 눈 위치를 유지한다. UpdateCameraOffset이 새 높이로 서서히 옮긴다. */
	void AbsorbCrouchStep(float CapsuleStep);

	/** 처음 쓸 때 입력 설정을 불러온다. 설정이 없으면 null. */
	UWDCharacterInputConfig* LoadInputConfig();

	void Input_Move(const FInputActionValue& Value);
	void Input_Look(const FInputActionValue& Value);
	void Input_Jump();
	void Input_StopJumping();
	/** 키를 누르는 동안 느리고 조용하게 걷는다. */
	void Input_StartWalk();
	void Input_StopWalk();
	/** 걷기 키를 누르고 있거나 스코프로 보는 동안 느리게 걷는다. */
	void UpdateSlowWalk();
	/** 키를 누르는 동안 웅크린다. */
	void Input_StartCrouch();
	void Input_StopCrouch();
	void Input_StartFire();
	void Input_StopFire();
	void Input_Reload();
	void Input_Inspect();
	void Input_CycleWeapon(const FInputActionValue& Value);
	void Input_StartAim();
	void Input_StopAim();

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Camera")
	TObjectPtr<UWDFirstPersonCameraComponent> FirstPersonCamera;

	UPROPERTY(VisibleAnywhere, Category = "Mesh")
	TObjectPtr<USceneComponent> FirstPersonRig;

	UPROPERTY(VisibleAnywhere, Category = "Animation")
	TObjectPtr<UWDFirstPersonAnimComponent> FirstPersonAnim;

	UPROPERTY(VisibleAnywhere, Category = "Audio")
	TObjectPtr<UWDFootstepComponent> Footsteps;

	UPROPERTY(VisibleAnywhere, Category = "Audio")
	TObjectPtr<UWDHealCueComponent> HealCue;

	UPROPERTY(VisibleAnywhere, Category = "Effects")
	TObjectPtr<UWDSurgeCueComponent> SurgeCue;

	UPROPERTY(EditDefaultsOnly, Category = "Animation|Third Person")
	TObjectPtr<UAnimSequence> IdleClip;

	/** 루트 모션이 있는 전방 걷기. 속도가 사이클 길이를 정한다. */
	UPROPERTY(EditDefaultsOnly, Category = "Animation|Third Person")
	TObjectPtr<UAnimSequence> WalkClip;

	/** 루트 모션이 있는 전방 달리기. */
	UPROPERTY(EditDefaultsOnly, Category = "Animation|Third Person")
	TObjectPtr<UAnimSequence> RunClip;

	UPROPERTY(EditDefaultsOnly, Category = "Animation|Third Person")
	TObjectPtr<UAnimSequence> FallClip;

	/**
	 * 로컬 플레이어의 살아 있는 적 몸 위에 덧그려 아군과 구분되게 한다. Color 파라미터에 설정의 적 색을
	 * 넣으며, 첫 번째 색이면 머티리얼 자체 색을 쓴다.
	 */
	UPROPERTY(EditDefaultsOnly, Category = "Team")
	TObjectPtr<UMaterialInterface> EnemyHighlightMaterial;

	/** 다른 색의 EnemyHighlightMaterial. 처음 필요할 때 만든다. */
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> EnemyHighlightInstance;

	/** 로컬 플레이어가 든 장치의 조준 대상일 때 몸에 덧그리는 색(EnemyHighlightMaterial의 Color). */
	UPROPERTY(EditDefaultsOnly, Category = "Team")
	FLinearColor AbilityTargetColor = FLinearColor(0.2f, 1.f, 0.45f);

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> AbilityTargetInstance;

	/**
	 * 요원 외형으로 조립한 부위(몸 메시 포즈를 따라감)와 모자. 비어 있으면 몸 메시를 그대로 그린다.
	 * 조립 중엔 몸 메시는 그리지 않고 애님 · 피격 판정 · 래그돌만 맡는다.
	 */
	UPROPERTY(Transient)
	TArray<TObjectPtr<UMeshComponent>> AppearanceParts;

	/** 지금 몸에 적용한 요원. 바뀌었을 때만 다시 조립한다. */
	UPROPERTY(Transient)
	TObjectPtr<const class UWDAgentDefinition> AppliedAppearanceAgent;

	/** 웅크리거나 일어선 뒤 눈이 새 높이로 움직이는 속도. */
	UPROPERTY(EditDefaultsOnly, Category = "Camera", meta = (ClampMin = "0"))
	float CrouchCameraSpeed = 12.f;

	/** 사망 후 리스폰까지의 몸 3인칭 시점. */
	UPROPERTY(VisibleAnywhere, Category = "Camera")
	TObjectPtr<USpringArmComponent> DeathCameraArm;

	UPROPERTY(VisibleAnywhere, Category = "Camera")
	TObjectPtr<UCameraComponent> DeathCamera;

	/** 킬러에게서 래그돌을 밀어내는 속도. */
	UPROPERTY(EditDefaultsOnly, Category = "Health")
	float DeathImpulse = 300.f;

	/** 래그돌이 시작할 때 바닥 · 벽에 묻힌 몸을 빼내는 최대 속도(cm/s). */
	UPROPERTY(EditDefaultsOnly, Category = "Health", meta = (ClampMin = "0", Units = "CentimetersPerSecond"))
	float RagdollMaxDepenetration = 150.f;

	/** 쓰러지는 몸 · 장비 소리. 그 자리에서 모두에게(감쇠는 에셋). 사망 대사는 따로(UWDVoiceComponent::HandleDied). */
	UPROPERTY(EditDefaultsOnly, Category = "Health")
	TObjectPtr<USoundBase> DeathSound;

	/** 조준을 시작할 때 자기 귀에만(옷 · 장비 스침). */
	UPROPERTY(EditDefaultsOnly, Category = "Weapon")
	TObjectPtr<USoundBase> AimSound;

	/** 사망 카메라가 킬러 쪽을 내려다보는 각도. */
	UPROPERTY(EditDefaultsOnly, Category = "Health", meta = (ClampMin = "0", ClampMax = "80", Units = "deg"))
	float DeathViewPitch = 20.f;

	/** 죽으면 사망 카메라 팔이 따라갈 래그돌 뼈. 없으면 캡슐에 남는다. */
	UPROPERTY(EditDefaultsOnly, Category = "Health")
	FName DeathCameraBone = TEXT("pelvis");

	/** 이보다 빠르게 착지하면 피해: 초과한 cm/s당 FallDamagePerSpeed. 기본값은 약 6 m 낙하부터. */
	UPROPERTY(EditDefaultsOnly, Category = "Health|Fall", meta = (ClampMin = "0", Units = "cm/s"))
	float FallDamageMinSpeed = 1100.f;

	/** 기본값은 약 19 m 낙하에서 풀 체력을 죽인다. */
	UPROPERTY(EditDefaultsOnly, Category = "Health|Fall", meta = (ClampMin = "0"))
	float FallDamagePerSpeed = 0.12f;

	/** 이 본과 그 아래에 맞으면 헤드샷이며 무기의 AWDWeapon::HeadshotMultiplier가 곱해진다. */
	UPROPERTY(EditDefaultsOnly, Category = "Health")
	FName HeadBone = TEXT("head");

	/** 머리 아래 몸 부위별 총알 · 근접 피해 배율. 목록에 없는 본은 가장 가까운 상위 본 값을 쓴다. */
	UPROPERTY(EditDefaultsOnly, Category = "Health")
	TMap<FName, float> BoneDamageMultipliers;

	/** 소유자에게만 보이는 팔뚝과 손. 애님 인스턴스가 손을 든 무기에 붙인다. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Mesh")
	TObjectPtr<USkeletalMeshComponent> FirstPersonMesh;

	/** FirstPersonMesh로 포즈를 잡는 1인칭 위팔 위의 셔츠 소매. */
	UPROPERTY(VisibleAnywhere, Category = "Mesh")
	TObjectPtr<USkeletalMeshComponent> FirstPersonSleeves;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Equipment")
	TObjectPtr<UWDEquipmentComponent> Equipment;

	/** 첫 빙의 때 주는 어빌리티. PlayerState에 있으며 아바타인 캐릭터에 작용한다. */
	UPROPERTY(EditDefaultsOnly, Category = "Abilities")
	TArray<TSubclassOf<UGameplayAbility>> DefaultAbilities;

	/** 설정하면 프로젝트 캐릭터 입력(UWDInputSettings::CharacterInput)을 덮어쓴다. */
	UPROPERTY(EditDefaultsOnly, Category = "Input")
	TSoftObjectPtr<UWDCharacterInputConfig> InputConfig;

	/** 로컬 제어 캐릭터가 불러온 InputConfig. */
	UPROPERTY(Transient)
	TObjectPtr<UWDCharacterInputConfig> LoadedInputConfig;

	UPROPERTY(ReplicatedUsing = OnRep_DeathState)
	FWDDeathState DeathState;

	UPROPERTY(Replicated)
	bool bWantsToAim = false;

	bool bWalkHeld = false;

	/** 서버: 이 병사를 해친 플레이어(자기 자신 제외)와 피해 합. */
	TArray<FWDAttackerDamage> Attackers;

	bool bLastHitHeadshot = false;

	bool bPuppetFirstPerson = false;
	bool bPuppetReloading = false;

	FVector HitReactDirection = FVector::ForwardVector;
	bool bHitReactHead = false;
	double HitReactTime = -1.0;

	/** 스캔이 병사를 보여 주는 서버 월드 시간(AGameStateBase::GetServerWorldTimeSeconds). */
	UPROPERTY(Replicated)
	double RevealedUntil = 0.0;

	UPROPERTY(ReplicatedUsing = OnRep_NearsightedUntil)
	double NearsightedUntil = 0.0;

	UFUNCTION()
	void OnRep_NearsightedUntil() { OnNearsighted.Broadcast(this); }

	UPROPERTY(ReplicatedUsing = OnRep_Surge)
	FWDSurgeState Surge;

	UFUNCTION()
	void OnRep_Surge() { OnSurgeChanged.Broadcast(this); }

	UPROPERTY(Replicated)
	FWDSmokeStealthState SmokeStealth;

private:
	/** 로컬 플레이어가 적을 볼 때 몸에 EnemyHighlightMaterial을 씌우고, 아니면 뗀다. */
	void UpdateTeamHighlight();
	void HandleTeamsChanged(AWDGameState* GameState);
	/** 플레이어 요원의 외형(FWDAgentAppearance)으로 3인칭 몸을 다시 조립한다. 데디케이티드 서버는 그리지 않아 건너뛴다. */
	void UpdateAgentAppearance();
	void HandleAgentsChanged(AWDGameState* GameState);
	/** 보이는 3인칭 몸(조립 중이면 부위들, 아니면 몸 메시)에 덧그림 재질을 씌운다. */
	void SetBodyOverlayMaterial(UMaterialInterface* Material);

	TWeakObjectPtr<UWDAttributeSet> BoundHealthSet;
	bool bWantsToFire = false;
	/** 폭탄을 든 채 방아쇠를 눌러 설치를 시작했고 아직 떼지 않았다. */
	bool bPlantingFromTrigger = false;
	EWDBombAction BombAction = EWDBombAction::None;
	double BombActionStartTime = 0.0;
	FVector CameraBaseLocation = FVector::ZeroVector;
	/** 웅크림으로 캡슐이 움직인 뒤 카메라가 제자리에서 벗어난 높이. 0으로 서서히 줄어든다. */
	float CrouchCameraOffset = 0.f;
	bool bAbilityTargeted = false;
	/** 월드 시간(초). */
	double CastStartTime = 0.0;
	float CastDuration = 0.f;
};
