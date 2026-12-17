// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Character/WDBombAction.h"
#include "Weapon/WDFirstPersonMotion.h"
#include "WDFirstPersonAnimComponent.generated.h"

class AWDCharacter;
class AWDWeapon;

/** Value를 0으로 끌어당기는 감쇠 스프링. 스스로 가라앉는 킥(반동, 착지)에 쓴다. */
struct FWDSpringVector
{
	FVector Value = FVector::ZeroVector;
	FVector Velocity = FVector::ZeroVector;

	void Update(float DeltaTime, float Stiffness, float Damping);
	void Reset() { Value = Velocity = FVector::ZeroVector; }
};

/**
 * 절차적 1인칭 모션. 매 프레임 1인칭 리그(팔과 든 무기)를 카메라 기준으로 배치하고 시야 FOV를 정한다.
 * 애니메이션 에셋은 쓰지 않는다.
 *
 * 합산하는 층: 호흡, 걷기 흔들림, 시점 스웨이, 점프 · 착지, 조준, 반동, 재장전, 무기 꺼내기,
 * 키 동작(무기의 꺼내기 · 공격 · 살펴보기, FWDFirstPersonMotion).
 * 로컬 제어 캐릭터에서만 돌며 복제되는 것은 없다. 조준 반동만 컨트롤 회전을 돌려 사격 방향에 영향을 주고,
 * 나머지는 모두 시각 효과다.
 */
UCLASS(ClassGroup = (MultiFPS), meta = (BlueprintSpawnableComponent))
class MULTIFPS_API UWDFirstPersonAnimComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UWDFirstPersonAnimComponent();

	virtual void BeginPlay() override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	/** 꺼지면 다시 틱하지 않으므로 스코프 화면도 여기서 푼다. */
	virtual void SetComponentTickEnabled(bool bEnabled) override;

	/** 0은 허리 사격, 1은 완전 조준. */
	float GetAimAlpha() const { return AimAlpha; }

	/** 정지 후 GetAimAlpha가 움직이기 시작했다. 0 또는 1에 닿을 때까지 움직인다. */
	FSimpleMulticastDelegate OnAimAlphaMoving;

	/** 스코프 무기를 거의 다 들어 스코프 화면을 보는 중. 이때 1인칭 리그는 숨는다. */
	bool IsScoped() const { return bScoped; }

	FSimpleMulticastDelegate OnScopedChanged;

	/** 근처 폭발로 시점을 흔든다. Strength 1은 바로 옆 폭발이며, 반복되는 흔들림은 그 값까지 합산된다. */
	void AddViewShake(float Strength);

	/** 살펴보기 키: 든 무기의 InspectMotion(없으면 DefaultInspectMotion). 조준 · 재장전 · 꺼내기 · 공격 동작 중엔 무시하고, 그것들이 시작되면 멈춘다. */
	void PlayInspect();

	/** 무기에 InspectMotion이 없을 때: 총을 왼쪽으로 돌려 옆면을, 다시 기울여 반대쪽을 본다. */
	UPROPERTY(EditDefaultsOnly, Category = "First Person|Motion")
	FWDFirstPersonMotion DefaultInspectMotion;

	/** 지난 공격 뒤 이 안에 다시 공격하면 FireMotions의 다음 동작, 아니면 처음부터. */
	UPROPERTY(EditDefaultsOnly, Category = "First Person|Motion", meta = (ClampMin = "0", Units = "s"))
	float FireMotionChainTime = 1.f;

	/** 동작이 끊기거나 바뀔 때 이전 자세에서 넘어가는 시간. */
	UPROPERTY(EditDefaultsOnly, Category = "First Person|Motion", meta = (ClampMin = "0.01", Units = "s"))
	float MotionBlendTime = 0.12f;

	/** 눈이 아니라 이 점을 중심으로 리그를 회전한다. 대략 무기를 쥔 위치. */
	UPROPERTY(EditDefaultsOnly, Category = "First Person", meta = (Units = "cm"))
	FVector RotationPivot = FVector(30.f, 12.f, -14.f);

	/** 완전 조준 시 눈 앞에서 무기 조준기까지의 거리. */
	UPROPERTY(EditDefaultsOnly, Category = "First Person|Aim", meta = (Units = "cm"))
	float AimSightDistance = 30.f;

	/** 조준 중 남는 흔들림 · 호흡 · 스웨이의 비율. */
	UPROPERTY(EditDefaultsOnly, Category = "First Person|Aim", meta = (ClampMin = "0", ClampMax = "1"))
	float AimMotionScale = 0.2f;

	UPROPERTY(EditDefaultsOnly, Category = "First Person|Aim", meta = (ClampMin = "0", ClampMax = "1"))
	float AimRecoilScale = 0.6f;

	/** 스코프 무기에서 이 조준 비율을 넘으면 스코프 화면으로 바뀐다. */
	UPROPERTY(EditDefaultsOnly, Category = "First Person|Aim", meta = (ClampMin = "0", ClampMax = "1"))
	float ScopeInAlpha = 0.85f;

	UPROPERTY(EditDefaultsOnly, Category = "First Person|Idle", meta = (Units = "cm"))
	float BreathAmplitude = 0.25f;

	UPROPERTY(EditDefaultsOnly, Category = "First Person|Idle", meta = (Units = "Hz"))
	float BreathFrequency = 0.3f;

	/** 걷는 속도에서의 좌우 흔들림. 속도에 따라 조금 커진다. */
	UPROPERTY(EditDefaultsOnly, Category = "First Person|Movement", meta = (Units = "cm"))
	float BobHorizontal = 0.6f;

	UPROPERTY(EditDefaultsOnly, Category = "First Person|Movement", meta = (Units = "cm"))
	float BobVertical = 0.4f;

	/** 걷는 속도에서의 초당 흔들림 사이클. 빠르면 더 빨리 흔들린다. */
	UPROPERTY(EditDefaultsOnly, Category = "First Person|Movement", meta = (Units = "Hz"))
	float BobFrequency = 1.8f;

	/** 시점 회전 속도 1 degree/s당 무기가 뒤처지는 degree. */
	UPROPERTY(EditDefaultsOnly, Category = "First Person|Sway")
	float LookSwayScale = 0.012f;

	UPROPERTY(EditDefaultsOnly, Category = "First Person|Sway", meta = (Units = "deg"))
	float MaxLookSway = 4.f;

	/** 공중에서 수직 속도 1 cm/s당 무기가 내려가는 양. */
	UPROPERTY(EditDefaultsOnly, Category = "First Person|Jump")
	float AirborneOffsetScale = 0.004f;

	/** 낙하 속도 1 cm/s당 착지 시 아래로 차는 속도. */
	UPROPERTY(EditDefaultsOnly, Category = "First Person|Jump")
	float LandingKickScale = 0.08f;

	UPROPERTY(EditDefaultsOnly, Category = "First Person|Reload", meta = (Units = "cm"))
	FVector ReloadOffset = FVector(-4.f, -6.f, -10.f);

	UPROPERTY(EditDefaultsOnly, Category = "First Person|Reload")
	FRotator ReloadRotation = FRotator(15.f, -10.f, -35.f);

	/** 재장전 길이 대비 비율로, 새 탄창이 덜컥 들어가는 시점. */
	UPROPERTY(EditDefaultsOnly, Category = "First Person|Reload", meta = (ClampMin = "0", ClampMax = "1"))
	float ReloadInsertTime = 0.6f;

	/** 새로 고른 무기를 시야 아래에서 올리는 시간. */
	UPROPERTY(EditDefaultsOnly, Category = "First Person|Equip", meta = (ClampMin = "0.01", Units = "s"))
	float EquipTime = 0.35f;

	UPROPERTY(EditDefaultsOnly, Category = "First Person|Equip", meta = (Units = "cm"))
	FVector LoweredOffset = FVector(0.f, 0.f, -25.f);

	UPROPERTY(EditDefaultsOnly, Category = "First Person|Equip")
	FRotator LoweredRotation = FRotator(-40.f, 0.f, 0.f);

	/** 폭탄 설치 · 해체 중 리그를 옮기는 양(리그 공간: 앞, 오른쪽, 위). 시점이 바닥으로 숙여지므로(BombViewMaxTilt)
	 *  든 폭탄이 화면 아래 끝(HUD 밑)에 묻히지 않게 화면 위쪽(바닥의 놓을 자리 쪽)으로 올린다. */
	UPROPERTY(EditDefaultsOnly, Category = "First Person|Bomb", meta = (Units = "cm"))
	FVector BombActionOffset = FVector(12.f, 0.f, 6.f);

	UPROPERTY(EditDefaultsOnly, Category = "First Person|Bomb")
	FRotator BombActionRotation = FRotator(-12.f, 0.f, 0.f);

	/** 설치 · 해체 중 시점을 폭탄 자리 쪽으로 숙이는 최대 각도. 이미 그보다 내려다보고 있으면 숙이지 않는다. */
	UPROPERTY(EditDefaultsOnly, Category = "First Person|Bomb", meta = (Units = "Degrees"))
	float BombViewMaxTilt = 45.f;

	/** 손이 누를 때마다 리그가 내려가는 깊이와 초당 횟수. */
	UPROPERTY(EditDefaultsOnly, Category = "First Person|Bomb", meta = (Units = "cm"))
	float BombActionTapDepth = 0.8f;

	UPROPERTY(EditDefaultsOnly, Category = "First Person|Bomb", meta = (Units = "Hz"))
	float BombActionTapRate = 1.6f;

	UPROPERTY(EditDefaultsOnly, Category = "First Person|Springs")
	float RecoilStiffness = 250.f;

	UPROPERTY(EditDefaultsOnly, Category = "First Person|Springs")
	float RecoilDamping = 22.f;

	UPROPERTY(EditDefaultsOnly, Category = "First Person|Springs")
	float LandingStiffness = 120.f;

	UPROPERTY(EditDefaultsOnly, Category = "First Person|Springs")
	float LandingDamping = 14.f;

	/** 발사마다 조준 킥이 적용되는 속도. 클수록 빠르다. */
	UPROPERTY(EditDefaultsOnly, Category = "First Person|Aim Recoil", meta = (ClampMin = "1"))
	float AimRecoilApplySpeed = 30.f;

	/** 마지막 발사 후 이 시간이 지나면 조준이 내려오기 시작한다. */
	UPROPERTY(EditDefaultsOnly, Category = "First Person|Aim Recoil", meta = (ClampMin = "0", Units = "s"))
	float AimRecoilRecoveryDelay = 0.15f;

	/** 올라간 조준이 내려오는 속도. 클수록 빠르다. */
	UPROPERTY(EditDefaultsOnly, Category = "First Person|Aim Recoil", meta = (ClampMin = "0"))
	float AimRecoilRecoverySpeed = 6.f;

	/** 최대 강도의 흔들림이 만드는 최대 시점 회전. */
	UPROPERTY(EditDefaultsOnly, Category = "First Person|View Shake", meta = (ClampMin = "0", Units = "deg"))
	float MaxViewShake = 6.f;

	UPROPERTY(EditDefaultsOnly, Category = "First Person|View Shake", meta = (ClampMin = "0", Units = "Hz"))
	float ViewShakeFrequency = 18.f;

	/** 초당 줄어드는 흔들림 강도. */
	UPROPERTY(EditDefaultsOnly, Category = "First Person|View Shake", meta = (ClampMin = "0"))
	float ViewShakeDecay = 0.8f;

private:
	/** 현재 무기의 교체 · 발사 · 재장전 진행을 추적한다. */
	void UpdateWeaponEvents(const AWDWeapon* Weapon, bool bReloading, float DeltaTime);
	double GetFireTime(const AWDWeapon& Weapon) const;
	/** 발사 조준 킥만큼 컨트롤 회전을 돌린 뒤 서서히 되돌린다. */
	void UpdateAimRecoil(float DeltaTime);
	void UpdateViewShake(float DeltaTime);
	void SetScoped(bool bNewScoped);
	/** 조준 시 조준기 쪽으로 보간한다. 보간된 비율을 반환하며 0은 허리, 1은 조준기. */
	float UpdateAim(const AWDCharacter& OwnerCharacter, const AWDWeapon* Weapon, bool bReloading, float DeltaTime);
	/** 호흡과 걷기 흔들림, Scale 비율. */
	void AddBreathingAndBob(const AWDCharacter& OwnerCharacter, float DeltaTime, float Scale, FVector& Location, FRotator& Rotation);
	/** 시점이 돌 때 무기가 뒤따르는 움직임, Scale 비율. */
	void AddLookSway(const AWDCharacter& OwnerCharacter, float DeltaTime, float Scale, FRotator& Rotation);
	/** 공중 수직 속도에 따른 무기 처짐과 착지 시 내려앉음, Scale 비율. */
	void AddJump(const AWDCharacter& OwnerCharacter, float DeltaTime, float Scale, FVector& Location, FRotator& Rotation);
	/** 폭탄 설치 · 해체 중 리그를 앞 아래로 내리고 숙인다. */
	void AddBombAction(const AWDCharacter& OwnerCharacter, float DeltaTime, FVector& Location, FRotator& Rotation);
	void SetBombViewTilt(float Pitch);
	/** 지금 자세에서 Motion으로 넘어간다. Motion이 비면 멈추기만 한다. */
	void PlayMotion(const FWDFirstPersonMotion& Motion, bool bInspect = false);
	/** 재생 중인 동작과, 끊긴 동작에서 넘어오는 자세. 손 회전은 Weapon에 바로 준다. */
	void AddMotion(const AWDWeapon* Weapon, float DeltaTime, FVector& Location, FRotator& Rotation);
	FWDMotionPose EvaluateMotion() const;
	/** 쥔 손을 중심으로 1인칭 무기 메시만 돌린다. 팔 IK가 무기를 따라가므로 손째 돈다. 다른 무기로 바뀌면 이전 무기는 제자리로. */
	void ApplyHandRotation(const AWDWeapon* Weapon, const FRotator& HandRotation);

	TWeakObjectPtr<AWDCharacter> Character;

	float BaseFieldOfView = 90.f;
	float Time = 0.f;
	float BobPhase = 0.f;
	/** 이동 속도에 따른 흔들림 강도. 서 있거나 공중이면 0. */
	float BobWeight = 0.f;
	float AimAlpha = 0.f;
	bool bAimAlphaMoving = false;
	bool bScoped = false;
	float ReloadWeight = 0.f;
	float EquipAlpha = 1.f;
	float BombActionWeight = 0.f;
	EWDBombAction LastBombAction = EWDBombAction::None;
	/** 동작이 끝나 시점이 돌아오는 동안에도 같은 곳을 기준으로 삼도록 남겨 둔다. */
	FVector BombViewTarget = FVector::ZeroVector;

	FRotator LastControlRotation = FRotator::ZeroRotator;
	FRotator LookSway = FRotator::ZeroRotator;
	float AirborneOffset = 0.f;
	bool bWasFalling = false;
	float LastVerticalSpeed = 0.f;

	/** 리그 공간에서 X 뒤, Y 옆, Z 위. */
	FWDSpringVector RecoilLocation;
	/** X 피치, Y 요, Z 롤. degree. */
	FWDSpringVector RecoilRotation;
	FWDSpringVector LandingKick;

	TWeakObjectPtr<const AWDWeapon> LastWeapon;
	double LastFireTime = -1.0;
	bool bWasReloading = false;
	/** 지금 무기가 DrawMotion 없이 시야 아래에서 곧게 올라온다. */
	bool bLoweredEquip = true;
	float ReloadElapsed = 0.f;

	/** 재생 중인 동작의 사본(무기가 사라져도 끝까지). 비면 재생 중이 아니다. */
	FWDFirstPersonMotion ActiveMotion;
	float MotionTime = 0.f;
	bool bInspecting = false;
	int32 FireMotionIndex = 0;
	/** 끊긴 동작의 마지막 자세. MotionFadeAlpha 1에서 0으로 사라진다. */
	FWDMotionPose MotionFade;
	float MotionFadeAlpha = 0.f;
	/** 손 회전으로 기본 자리에서 옮겨 둔 1인칭 무기 메시. */
	TWeakObjectPtr<USkeletalMeshComponent> HandRotatedMesh;
	bool bReloadInsertDone = false;

	/** 아직 컨트롤 회전에 반영하지 않은 발사 조준 킥. X 피치, Y 요. */
	FVector2D PendingAimRecoil = FVector2D::ZeroVector;
	/** 발사로 올라가 아직 내려오지 않았거나 플레이어가 내리지 않은 피치. */
	float RaisedAimPitch = 0.f;
	/** 이 컴포넌트가 마지막으로 돌린 뒤의 컨트롤 피치. 플레이어 자신의 시점 입력과 구분하는 데 쓴다. */
	float LastRecoilControlPitch = 0.f;
	float ViewShakeStrength = 0.f;
};
