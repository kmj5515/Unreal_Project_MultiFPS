// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Character/WDBombAction.h"
#include "GameFramework/Actor.h"
#include "Weapon/WDFirstPersonMotion.h"
#include "Weapon/WDShotEffects.h"
#include "WDWeapon.generated.h"

class AWDCharacter;
class UAnimSequence;
class UGameplayAbility;
class UParticleSystem;
class USkeletalMeshComponent;
class USoundBase;
class UStaticMesh;
class UStaticMeshComponent;
class UTexture2D;
class UWDThirdPersonAnimSet;

/** 탄 트레이스 채널. DefaultEngine.ini에서 "Weapon"으로 정의되며 기본은 Block. */
#define WD_TRACE_CHANNEL_WEAPON ECC_GameTraceChannel1

UENUM(BlueprintType)
enum class EWDFireMode : uint8
{
	/** 방아쇠를 누르는 동안 발사. */
	Automatic,
	/** 방아쇠를 누를 때마다 한 발. */
	SemiAutomatic,
};

/**
 * 무기를 지니는 고정 슬롯. 1~3키는 무장, 4는 폭탄, C · Q · E · X는 요원 능력(UWDAgentDefinition)이며 이 순서다.
 */
UENUM(BlueprintType)
enum class EWDWeaponSlot : uint8
{
	Primary,
	Secondary,
	Melee,
	/** 라운드의 폭탄. 공격 측 한 명이 든다(AWDBombWeapon). */
	Bomb,
	Ability1,
	Ability2,
	/** 매 라운드 무료로 돌아오는 능력. */
	Signature,
	Ultimate,
	MAX UMETA(Hidden),
};

namespace WDWeaponSlots
{
	/** 총과 칼. 휠이 이들을 순환하고, 투척이나 폭탄 뒤에는 손이 이 중 하나로 돌아간다. */
	inline bool IsArmament(EWDWeaponSlot Slot) { return Slot <= EWDWeaponSlot::Melee; }
	inline bool IsAbility(EWDWeaponSlot Slot) { return Slot >= EWDWeaponSlot::Ability1 && Slot < EWDWeaponSlot::MAX; }
}

/**
 * 1인칭 손 자세. bOpenHands가 아니면 오른손(bTwoHandedHold면 양손)이 무기 메시의 그립을 쥔다.
 * 펴는 손은 팔 메시 공간에 둔다: 팔은 1인칭 리그에 달려 있어 스웨이 · 꺼내기 동작을 무기와 똑같이 따른다.
 */
USTRUCT(BlueprintType)
struct FWDFirstPersonHandPose
{
	GENERATED_BODY()

	/** 무기를 쥐지 않고 손을 RightHand 자리에 편다(능력 준비 자세 등). 무기 메시는 그대로 보이므로 필요하면 숨긴다. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Hands")
	bool bOpenHands = false;

	/**
	 * 오른손 그립 소켓(팔 메시의 Weapon 소켓)이 놓일 곳. 팔 메시 공간: +X 몸 왼쪽, +Y 앞, +Z 위.
	 * 팔 메시 원점은 눈에서 약 168cm 아래(BP_Character)라 가슴 높이가 Z 155 안팎이다.
	 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Hands", meta = (EditCondition = "bOpenHands", Units = "cm"))
	FVector RightHandLocation = FVector(-16.f, 48.f, 157.f);

	/**
	 * 그 소켓의 방향. 0이면 앞을 향한 무기를 쥘 때와 같은 손 방향(손가락 앞, 손바닥 몸 안쪽).
	 * 손가락 위 · 손바닥 앞(벽 미는 자세)은 (P -11, Y 87, R -87).
	 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Hands", meta = (EditCondition = "bOpenHands"))
	FRotator RightHandRotation = FRotator::ZeroRotator;

	/** 왼손을 오른손과 좌우 대칭으로 든다. 아니면 늘어뜨린다. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Hands", meta = (EditCondition = "bOpenHands"))
	bool bMirrorLeftHand = true;

	/** 손가락 마디마다 굽히는 각도. 쥘 때는 45 정도. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Hands", meta = (EditCondition = "bOpenHands", Units = "deg"))
	float FingerCurl = 8.f;

	/**
	 * 손을 펴지 않고 그립을 쥘 때 오른손 마디마다 굽히는 각도. 총 손잡이는 45(검지가 방아쇠 자리에 남음),
	 * 투척물 · 통처럼 손바닥에 감싸 쥐는 것은 더 크게.
	 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Hands", meta = (EditCondition = "!bOpenHands", ClampMin = "0", ClampMax = "90", Units = "deg"))
	float GripFingerCurl = 45.f;

	/** 그립을 쥘 때 오른손 엄지 둘째 · 셋째 마디를 굽히는 각도. 총은 0(엄지가 슬라이드를 따라 뻗음), 통을 감싸 쥐면 크게. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Hands", meta = (EditCondition = "!bOpenHands", ClampMin = "0", ClampMax = "90", Units = "deg"))
	float GripThumbCurl = 0.f;
};

/** 우클릭 공격(EWDAttack::Alt)의 스탯. 주 공격 스탯에 곱한다. AltFireAbility가 UWDGameplayAbility_FireWeaponAlt일 때 쓴다. */
USTRUCT(BlueprintType)
struct FWDAltAttack
{
	GENERATED_BODY()

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Alt Attack", meta = (ClampMin = "0"))
	float DamageScale = 1.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Alt Attack", meta = (ClampMin = "0"))
	float RangeScale = 1.f;

	/** 이 공격 뒤 다음 공격(좌 · 우클릭 모두)까지. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Alt Attack", meta = (ClampMin = "0.05", Units = "s"))
	float Recovery = 1.f;
};

DECLARE_MULTICAST_DELEGATE_OneParam(FWDOnAmmoChanged, AWDWeapon*);
DECLARE_MULTICAST_DELEGATE_OneParam(FWDOnReloadStarted, AWDWeapon*);

/**
 * 캐릭터가 지닌 무기. 고정 슬롯 하나에 들어간다. 탄은 서버가 소유하고, 소유 클라이언트도
 * 자기 사격을 세어 서버 값이 오기 전에 탄창이 맞게 보이게 한다.
 *
 * 발사 입력은 이 클래스의 스탯을 읽는 FireAbility를 활성화한다. 기본은 사격(UWDGameplayAbility_FireWeapon:
 * 발사 즉시 추적하는 히트스캔 탄, 근접은 짧은 스윕 추적)이고 투사체(UWDGameplayAbility_LaunchProjectile:
 * 수류탄, 발사기)도 있다. 재장전은 UWDGameplayAbility_Reload.
 * 각 무기는 스탯 · 메시 · 소리 · 이펙트를 정하는 블루프린트 하위 클래스(Content/Blueprints/Weapons)다.
 */
UCLASS(Abstract)
class MULTIFPS_API AWDWeapon : public AActor
{
	GENERATED_BODY()

public:
	AWDWeapon();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void BeginPlay() override;

	/** Character의 1인칭 리그와 몸에 메시를 배치한다. 모든 머신에서 실행. */
	void AttachToCharacter(AWDCharacter* Character);
	virtual void SetEquipped(bool bEquipped);
	/** 장착과 별개로 메시를 숨긴다(폭탄 해체 중 두 손이 폭탄에 있을 때). 장착이 바뀌어도 유지된다. 모든 머신. */
	void SetHiddenForAction(bool bHide);
	/** 소지자의 폭탄 설치 · 해체가 바뀌었다(AWDCharacter::SetBombAction). 기본은 해체 중에만 숨는다. 모든 머신. */
	virtual void HandleBombActionChanged(EWDBombAction Action);

	/**
	 * 메시 틱을 지금 상태에 맞춘다: 넣어 둔 무기는 둘 다 끄고, 1인칭은 이 머신의 플레이어가 들 때만.
	 * 소지자의 조종자가 바뀌면(빙의 · 클라이언트에 늦게 온 소유자) 다시 부른다.
	 */
	void RefreshMeshTicks();
	/** 무기 전시처럼 조종자 없이 1인칭을 보여 줄 때. */
	void SetAlwaysTickFirstPerson(bool bAlways) { bAlwaysTickFirstPerson = bAlways; RefreshMeshTicks(); }

	/**
	 * 소유 클라이언트: 우클릭(조준 입력)을 이 무기가 쓰면 true. 기본은 AltFireAbility가 있으면 그것을 활성화한다.
	 * false면 캐릭터가 조준한다.
	 */
	virtual bool HandleAltInput(AWDCharacter& User);
	USkeletalMeshComponent* GetFirstPersonMesh() const { return FirstPersonMesh; }
	USkeletalMeshComponent* GetThirdPersonMesh() const { return ThirdPersonMesh; }
	/**
	 * Mesh(1인칭 또는 3인칭 메시)를 든 왼손 자리 · 방향, 그립 공간. 메시의 LeftHandGrip 소켓이 그 자리이고,
	 * 소켓 회전이 0이면 왼손은 오른손이 그 자리를 쥔 모양의 거울상이다. 소켓이 없으면 LeftHandGripLocation.
	 * 애님이 매 프레임 읽으므로 PIE 중 소켓을 고치면 바로 보인다.
	 */
	FTransform GetLeftHandGrip(const USkeletalMeshComponent& Mesh) const;

	/** 지난 공격의 간격이 지났고 탄이 장전돼 있으면 true. 서버는 네트워크 지터로 뭉쳐 도착한 사격을 허용한다. */
	bool CanFire(double Now, bool bServerCheck) const;
	/** 발사 간격(우클릭 공격은 AltAttack.Recovery)을 시작하고 탄 하나를 소모한다. */
	void RecordShot(double Now, EWDAttack Attack = EWDAttack::Primary);
	bool CanReload() const { return bUsesAmmo && Ammo < MagazineSize && ReserveAmmo > 0; }
	int32 GetMagazineSize() const { return MagazineSize; }
	/** 탄을 쓰는 무기에 어디에도 탄이 없으면 false. 그런 무기는 선택할 수 없다. */
	bool HasAnyAmmo() const { return !bUsesAmmo || Ammo > 0 || ReserveAmmo > 0; }
	/** 예비 탄을 탄창으로 옮긴다. */
	void Reload();
	/** 서버: 탄창의 탄을 MagazineSize까지로 정한다. 능력 충전도 이렇게 센다. */
	void SetAmmo(int32 NewAmmo);
	/** 서버: 예비 탄을 정한다. 바닥에서 주운 무기가 자기 탄을 유지하기 위함. */
	void SetReserveAmmo(int32 NewReserveAmmo);

	/**
	 * 서버: 요원 능력은 소모한 충전을 Time 뒤에 되돌려 주며, UpTo보다 적은 동안 계속된다
	 * (FWDAgentAbility::RechargeTime). Time이 0이면 되돌려 주지 않는다.
	 */
	void SetRecharge(float Time, int32 UpTo);
	/** 다음 충전이 돌아오는 서버 월드 시간. 오고 있는 게 없으면 0. 소유자만 본다. */
	double GetRechargeEndTime() const { return RechargeEndTime; }

	/** 이 머신의 총구 화염, 소리, 무기 애니메이션, 탄피. 데디케이티드 서버에서는 없다. */
	void PlayFireEffects(EWDAttack Attack = EWDAttack::Primary);
	void PlayReloadEffects();

	/** 탄이 맞은 곳의 착탄 파티클과 소리(이 머신). 데디케이티드 서버에서는 없다. */
	void PlayImpactEffects(const FHitResult& Hit) const;

	/**
	 * 사수 머신을 제외한 모든 머신에서 사격을 재생한다. 사수는 이미 재생했다. 발사 이펙트와
	 * 예광 · 착탄을 위해 다시 추적한 탄. 투척은 Shot에 탄이 없다.
	 */
	UFUNCTION(NetMulticast, Unreliable)
	void MulticastFired(const FWDShot& Shot);

	/** 예광을 위해, 이 머신이 보는 메시에서 사격이 나가는 위치. */
	FVector GetMuzzleLocation() const;

	UFUNCTION(NetMulticast, Unreliable)
	void MulticastReloaded();

	float GetFireInterval() const { return 60.f / RoundsPerMinute; }
	int32 GetAmmo() const { return Ammo; }
	int32 GetReserveAmmo() const { return ReserveAmmo; }

	/** 지금 탄이 퍼지는 반각. 연사로 커지고 조준하면 줄어든다. */
	float GetCurrentSpreadAngle() const;
	/** Now 시점의 최근 사격으로 인한 추가 산포. 마지막 사격 이후 회복된다. */
	float GetSpreadBloom(double Now) const;
	/** 이 머신에서 마지막으로 쏜 월드 시간. 첫 발 전에는 -1. */
	double GetLastFireTime() const { return LastFireTime; }
	/** 마지막 사격이 현재 연사의 몇 번째 발인지(0부터). */
	int32 GetSprayShotIndex() const { return SprayShotIndex; }
	/** 이 머신에서 마지막으로 쏘거나 재생한 공격의 종류. */
	EWDAttack GetLastAttack() const { return LastAttack; }
	float GetMaxRange(EWDAttack Attack) const { return Attack == EWDAttack::Alt ? MaxRange * AltAttack.RangeScale : MaxRange; }
	/** 연사의 ShotIndex번째 발이 조준을 돌리는 양, (위, 오른쪽) deg. */
	FVector2D GetSprayKick(int32 ShotIndex) const;
	/** 이 머신에서 발사와 재장전 이펙트가 마지막으로 재생된 월드 시간. 첫 재생 전에는 -1. 몸 애니메이션이 이를 쓴다. */
	double GetLastFireEffectTime() const { return LastFireEffectTime; }
	double GetLastReloadEffectTime() const { return LastReloadEffectTime; }
	/** 지금 재장전하면 걸리는 시간: ReloadTime에 든 사람의 배율(전류 폭주)을 곱한 것. */
	float GetReloadTime() const;

	bool HasBoltAction() const { return BoltCycleTime > 0.f; }
	/**
	 * 쏜 뒤 노리쇠를 당기는 중(쏜 순간부터 BoltStartDelay + BoltCycleTime까지). 이 동안은 조준이 풀리고 재장전할 수 없다.
	 * 탄창이 비면 노리쇠 대신 재장전하므로 false. LastFireTime 기준이라 서버 · 사수 머신에서만 맞다.
	 */
	bool IsCyclingBolt(double Now) const;
	/** 1인칭 오른손이 손잡이 대신 노리쇠에 가 있는 정도 0~1(이 머신의 발사 이펙트 시각 기준). */
	float GetBoltHandAlpha(double Now) const;
	/**
	 * 재장전 중 왼손이 탄창을 받치는 정도 0~1과 그 자리(Mesh의 그립 공간). 탄창이 보이면 그 뼈를, 숨었으면
	 * 탄창 자리 아래(새 탄창을 가지러 간 손)를 준다. MagazineBone이 없거나 재장전 중이 아니면 0.
	 */
	float GetReloadHandTarget(const USkeletalMeshComponent& Mesh, double Now, FVector& OutGripLocation) const;
	/** 마지막 재장전 이펙트가 시작될 때의 GetReloadTime. 진행 중인 재장전의 길이. */
	float GetLastReloadDuration() const { return LastReloadDuration; }
	/** 이 머신에서 이 무기를 마지막으로 꺼낸 월드 시간. 처음 전에는 -1. */
	double GetLastEquipTime() const { return LastEquipTime; }
	/** 사수에서 Distance 떨어진 곳에 맞은 탄의 피해. 부위 배율 적용 전. */
	float GetDamageAtRange(float Distance) const;

	FWDOnAmmoChanged OnAmmoChanged;

	/**
	 * 서버: 이번 구매 단계에 Price를 주고, Replaced 클래스의 무기 대신 샀다(슬롯이 비었으면 없음).
	 * 되팔면 그 무기를 돌려준다. Price가 0이면 더는 되팔 수 없다.
	 */
	void SetPurchase(int32 Price, TSubclassOf<AWDWeapon> Replaced);
	/** 되팔면 돌려받는 금액. 되팔 수 없으면 0. 소유자가 안다. */
	int32 GetRefundPrice() const { return RefundPrice; }
	/** 서버: 되팔면 돌려주는 무기. 없으면 슬롯을 비운다. */
	TSubclassOf<AWDWeapon> GetReplacedClass() const { return ReplacedClass; }

	/** 재장전이 시작됐다. ReloadTime이 걸린다. 재장전 이펙트가 재생되는 모든 곳에서 발생. */
	FWDOnReloadStarted OnReloadStarted;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon")
	FText DisplayName;

	/** 능력: 쓰는 법과 효과. F1을 누르는 동안 보이는 도움말(UWDAbilityHelpWidget)에 쓴다. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon", meta = (MultiLine = true))
	FText Description;

	/** 능력 · 폭탄은 HUD 칸에 쓰는 정사각형 그림(없으면 이름을 글자로), 총은 구매 메뉴에 쓰는 옆모습 흰 실루엣(가로 2.5:1). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon")
	TSoftObjectPtr<UTexture2D> Icon;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon")
	EWDWeaponSlot Slot = EWDWeaponSlot::Primary;

	/** 이 무기를 들고 있는 동안 발사 입력으로 활성화된다. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon")
	TSubclassOf<UGameplayAbility> FireAbility;

	/** 들고 있는 동안 우클릭으로 활성화된다(능력의 보조 사용: 가볍게 던지기, 자기 치유, 칼 강공격). 있으면 조준하지 않는다. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon")
	TSubclassOf<UGameplayAbility> AltFireAbility;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon")
	FWDAltAttack AltAttack;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon")
	EWDFireMode FireMode = EWDFireMode::Automatic;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon", meta = (ClampMin = "1"))
	float RoundsPerMinute = 600.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon", meta = (ClampMin = "0"))
	float Damage = 25.f;

	/** 머리를 맞은 탄의 피해 배율(AWDCharacter::HeadBone). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon", meta = (ClampMin = "0"))
	float HeadshotMultiplier = 3.f;

	/** 사수에서 이 거리를 넘으면 피해가 줄기 시작해 DamageFalloffEnd에서 MinRangeDamageScale이 된다. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Range", meta = (ClampMin = "0", Units = "cm"))
	float DamageFalloffStart = 5000.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Range", meta = (ClampMin = "0", Units = "cm"))
	float DamageFalloffEnd = 5000.f;

	/** DamageFalloffEnd 이상에서의 피해 배율. 1이면 어느 거리에서나 전체 피해. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Range", meta = (ClampMin = "0", ClampMax = "1"))
	float MinRangeDamageScale = 1.f;

	/** 한 번에 나가는 탄 수. 샷건은 여러 발. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon", meta = (ClampMin = "1"))
	int32 BulletsPerShot = 1;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon", meta = (ClampMin = "0", Units = "cm"))
	float MaxRange = 20000.f;

	/** 탄이 퍼지는 원뿔의 반각. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon", meta = (ClampMin = "0", Units = "deg"))
	float SpreadAngle = 1.5f;

	/** 발마다 더해지는 산포. 사격을 멈추면 SpreadRecoveryRate로 회복된다. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon", meta = (ClampMin = "0", Units = "deg"))
	float SpreadPerShot = 0.f;

	/** 연사가 SpreadAngle에 더할 수 있는 최대 산포. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon", meta = (ClampMin = "0", Units = "deg"))
	float MaxSpreadBloom = 0.f;

	/** 추가 산포가 줄어드는 속도(deg/s). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon", meta = (ClampMin = "0"))
	float SpreadRecoveryRate = 4.f;

	/** 들고 있을 때 최고 속도 배율. 달리기 · 걷기(Shift) · 앉기 모두에 곱한다. 무거운 무기일수록 낮게. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Movement", meta = (ClampMin = "0.1", ClampMax = "2"))
	float HeldMoveSpeedScale = 1.f;

	/** 이보다 느리게 움직이면 정확도 손실이 없고, 걷기(Shift)는 조금이라, 탄이 조준 근처에 모인다. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Movement Spread", meta = (ClampMin = "0", Units = "cm/s"))
	float AccurateMoveSpeed = 200.f;

	/** AccurateMoveSpeed부터 늘어나, 최고 속도로 달릴 때 더해지는 산포. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Movement Spread", meta = (ClampMin = "0", Units = "deg"))
	float MovingSpreadAngle = 2.5f;

	/** 공중에 있을 때 더해지는 산포. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Movement Spread", meta = (ClampMin = "0", Units = "deg"))
	float AirSpreadAngle = 6.f;

	/** 바닥에서 앉았을 때의 산포 배율. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Movement Spread", meta = (ClampMin = "0"))
	float CrouchSpreadMultiplier = 0.8f;

	/** 탄이 쓸고 가는 구의 반경. 0이면 선. 근접 무기는 짧은 거리를 구로 쓴다. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon", meta = (ClampMin = "0", Units = "cm"))
	float TraceRadius = 0.f;

	/**
	 * 탄이 통과하는 벽의 양(경로의 모든 벽 합계, WDPenetration::MeasureWalls). 0이면 첫 벽에서 멈춘다.
	 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Penetration", meta = (ClampMin = "0", Units = "cm"))
	float PenetrationDepth = 0.f;

	/** PenetrationDepth만큼 벽을 통과한 뒤의 피해 배율. 벽이 얇을수록 비례해서 덜 깎인다. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Penetration", meta = (ClampMin = "0", ClampMax = "1"))
	float PenetratedDamageScale = 0.5f;

	/** Thickness만큼 벽을 통과한 뒤의 피해 배율. PenetrationDepth보다 두꺼우면 0. */
	float GetPenetrationDamageScale(float Thickness) const;

	/** TracerMesh 줄기가 총구에서 명중점까지 나는 속도. 연출일 뿐 탄은 즉시 맞는다. 0이면 표시 안 함. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Effects", meta = (ClampMin = "0", Units = "cm/s"))
	float TracerSpeed = 90000.f;

	/** 봇이 사격 소리를 듣는 거리. 0이면 소리가 없다. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon", meta = (ClampMin = "0", Units = "cm"))
	float NoiseRange = 10000.f;

	/** 근접 무기는 탄이 떨어지지 않고 재장전도 없다. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Ammo")
	bool bUsesAmmo = true;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Ammo", meta = (ClampMin = "1"))
	int32 MagazineSize = 30;

	/** 스폰 때 지닌 예비 탄. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Ammo", meta = (ClampMin = "0"))
	int32 StartingReserveAmmo = 90;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Ammo", meta = (ClampMin = "0", Units = "s"))
	float ReloadTime = 2.f;

	/** 근접과 투척 무기는 조준기로 조준하지 않는다. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Aim")
	bool bCanAim = true;

	/** 1인칭 메시에 Sight 소켓(가늠자 구멍 · 가늠쇠 위 시선이 지나는 점)이 없을 때만 쓰는 조준 위치(1인칭 리그 기준). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Aim", meta = (Units = "cm"))
	FVector SightLocation = FVector(20.f, 12.f, -10.f);

	/** 완전 조준 시 눈에서 Sight 소켓까지 거리. 0이면 캐릭터 기본값. 뒤 가늠자 판이 커서 화면을 가리는 총은 늘린다. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Aim", meta = (ClampMin = "0", Units = "cm"))
	float AimEyeDistance = 0.f;

	float GetAimEyeDistance(float Default) const { return AimEyeDistance > 0.f ? AimEyeDistance : Default; }

	/** 조준하면 시점 축에 놓이는 점(1인칭 리그 기준, cm). 메시의 Sight 소켓을 따라가 모델 · 메시 위치를 바꿔도 맞는다. */
	FVector GetSightLocation() const;

	/** 조준기를 눈까지 올리는 시간. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Aim", meta = (ClampMin = "0.01", Units = "s"))
	float AimTime = 0.2f;

	/** 완전 조준 시 시야각. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Aim", meta = (ClampMin = "5", ClampMax = "170", Units = "deg"))
	float AimFOV = 75.f;

	/** 1보다 크면 조준 시 스코프 화면으로 바뀌고 AimFOV 대신 이 배율로 확대한다. 시점 감도도 같은 배율로 나눈다. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Aim", meta = (ClampMin = "0"))
	float ScopeZoom = 0.f;

	bool HasScope() const { return ScopeZoom > 1.f; }

	/** 완전 조준 시 시야각. 스코프는 BaseFieldOfView 기준으로 화면 중심 크기가 ScopeZoom배가 되는 값. */
	float GetAimFieldOfView(float BaseFieldOfView) const;

	/** 완전 조준 시 SpreadAngle에 곱한다. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Aim", meta = (ClampMin = "0", ClampMax = "1"))
	float AimSpreadMultiplier = 0.3f;

	/** 다른 플레이어가 보는 그립 위치(발 기준): 앞, 오른쪽, 위. 무기는 시점을 따라 pitch한다. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Third Person", meta = (Units = "cm"))
	FVector ThirdPersonHoldLocation = FVector(25.f, 20.f, 115.f);

	/** 왼손이 GetLeftHandGrip을 잡는다. 아니면 늘어뜨린다. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Third Person")
	bool bTwoHandedHold = false;

	/**
	 * 메시에 LeftHandGrip 소켓이 없을 때 왼손이 잡는 위치. 그립 공간(손잡이가 원점, +Y가 앞) 1인칭 · 3인칭 모두 Grip 기준.
	 * 소켓이 있으면 이 값은 쓰지 않는다.
	 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Third Person", meta = (EditCondition = "bTwoHandedHold", Units = "cm"))
	FVector LeftHandGripLocation = FVector::ZeroVector;

	/**
	 * 손목이 덜 꺾이게 왼손을 왼손 자리를 지나는 무기 앞 축 둘레로 굴리는 최대 각도(1인칭 · 3인칭).
	 * 총열 덮개처럼 원통을 감싸 쥐는 무기용. 오른손을 감싸는 권총처럼 원통을 쥐지 않으면 0.
	 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Third Person", meta = (EditCondition = "bTwoHandedHold", ClampMin = "0", ClampMax = "90", Units = "Degrees"))
	float LeftHandRollLimit = 60.f;

	/** 1인칭 손 자세. 기본은 그립을 쥔다. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|First Person")
	FWDFirstPersonHandPose FirstPersonHands;

	/**
	 * 손을 펴는 자세(FirstPersonHands.bOpenHands)에서 손에 든 메시(GetFirstPersonHeldMesh)를 두 손바닥 사이에 받쳐 든다.
	 * 구급상자 · 철조망 통처럼. 아니면 펴진 손은 빈손이라 숨긴다.
	 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|First Person")
	bool bShowHeldMeshInOpenHands = false;

	/**
	 * 받쳐 든 메시가 놓이는 곳: 두 손 그립 소켓의 가운데(팔 메시 공간, +X 몸 왼쪽 · +Y 앞 · +Z 위)에서 이만큼.
	 * 그동안 메시는 팔 메시에 붙어 손과 함께 흔들린다.
	 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|First Person", meta = (EditCondition = "bShowHeldMeshInOpenHands", Units = "cm"))
	FVector OpenHandsHeldOffset = FVector::ZeroVector;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|First Person", meta = (EditCondition = "bShowHeldMeshInOpenHands"))
	FRotator OpenHandsHeldRotation = FRotator::ZeroRotator;

	/** 받쳐 들 때 메시 배율(메시 원래 크기 기준). 무기 메시 아래 붙을 때의 배율과 따로다. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|First Person", meta = (EditCondition = "bShowHeldMeshInOpenHands", ClampMin = "0.01"))
	float OpenHandsHeldScale = 1.f;

	/** 꺼낼 때 1인칭 동작. 비면 시야 아래에서 곧게 올린다. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|First Person")
	FWDFirstPersonMotion DrawMotion;

	/** 공격마다 차례로 재생(여럿이면 번갈아, 잠시 쉬면 처음부터). 있으면 반동 킥 대신 이것만 움직인다. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|First Person")
	TArray<FWDFirstPersonMotion> FireMotions;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|First Person")
	FWDFirstPersonMotion AltFireMotion;

	/**
	 * 볼트 액션: 0보다 크면 쏠 때마다 사수가 노리쇠를 손으로 당겨 다음 탄을 넣는 시간(초). 노리쇠가 움직이는 모습 · 소리는
	 * FireAnimation(이 시간에 맞춰 만든 무기 애니메이션)이, 1인칭 오른손은 팔 애님이 BoltBone을 따라가게 한다.
	 * 값 · 애니메이션은 Tools/Weapons/set_sniper_bolt.py가 함께 만든다.
	 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Bolt Action", meta = (ClampMin = "0", Units = "s"))
	float BoltCycleTime = 0.f;

	/** 쏜 뒤 노리쇠에 손이 가기 시작할 때까지(반동이 가라앉는 동안). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Bolt Action", meta = (ClampMin = "0", Units = "s"))
	float BoltStartDelay = 0.2f;

	/** BoltCycleTime 중 처음 이만큼 동안 손이 손잡이에서 노리쇠로 가고, 끝 BoltReleaseFraction 동안 돌아온다. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Bolt Action", meta = (ClampMin = "0.01", ClampMax = "0.5"))
	float BoltReachFraction = 0.2f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Bolt Action", meta = (ClampMin = "0.01", ClampMax = "0.5"))
	float BoltReleaseFraction = 0.22f;

	/** 노리쇠 뼈(손잡이가 같이 움직이는 뼈). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Bolt Action")
	FName BoltBone = TEXT("Slide_Bone");

	/** 노리쇠를 쥔 오른손의 그립 프레임(손잡이를 쥘 때 Grip에 해당하는 것)을 BoltBone 공간으로. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Bolt Action")
	FTransform BoltHand = FTransform::Identity;

	/**
	 * 쏜 순간부터 재생하는 1인칭 동작(반동 킥과 같이). 노리쇠는 화면 오른쪽 아래 밖이라 총을 기울여 들어 올려 보이게 한다.
	 * 노리쇠를 안 당기는 마지막 탄(바로 재장전)에는 재생하지 않는다.
	 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Bolt Action")
	FWDFirstPersonMotion BoltMotion;

	/** 살펴보기 키. 비면 1인칭 컴포넌트의 기본(총을 옆으로 돌려 봄). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|First Person")
	FWDFirstPersonMotion InspectMotion;

	/**
	 * 오른손이 쥐는 곳 · 방향(무기 메시 공간, 그립 공간은 +Y가 앞). 원점이 손잡이고 +Y가 앞인 메시는 그대로 둔다.
	 * +X가 앞인 메시는 회전을 요 -90으로, 1인칭 컴포넌트 요는 0으로 둔다.
	 * 1인칭은 팔 애님이 손을 여기에 맞추고, 3인칭은 손 소켓에 이 점이 오게 메시를 붙인다(붙일 때 상대 변환이 초기화되므로).
	 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Mesh")
	FTransform Grip = FTransform::Identity;

	/**
	 * 1인칭만 다르게 쥘 때 켠다. 3인칭 손은 클립대로 놓이고(칼은 허리 옆에 늘어뜨림) 1인칭 손은 주먹을 앞으로 내밀어
	 * 손과 무기의 관계가 달라야 하는 무기용.
	 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Mesh")
	bool bSeparateFirstPersonGrip = false;

	/** 1인칭 팔이 쥐는 곳 · 방향(Grip과 같은 공간). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Mesh", meta = (EditCondition = "bSeparateFirstPersonGrip"))
	FTransform FirstPersonGrip = FTransform::Identity;

	const FTransform& GetFirstPersonGrip() const { return bSeparateFirstPersonGrip ? FirstPersonGrip : Grip; }

	/** 긴 무기를 왼손이 잡도록 상체를 오른쪽으로 이만큼 돌린다. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Third Person", meta = (Units = "deg"))
	float ThirdPersonTorsoYaw = 0.f;

	/**
	 * 이 무기를 들고 있을 때 몸의 움직임. 무기는 이 클립의 오른손을 따르고 시점 방향으로 돌며,
	 * bTwoHandedHold면 왼손이 LeftHandGripLocation을 잡는다. 세트가 없으면 ThirdPersonHoldLocation과
	 * ThirdPersonTorsoYaw로 그립 자세를 만든다.
	 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Third Person")
	TObjectPtr<UWDThirdPersonAnimSet> ThirdPersonAnims;

	/**
	 * 발마다 1인칭 킥. 무기 반동 스프링에 주는 속도다. 시각 효과만 있다.
	 * 음수는 앞으로 찌르고 아래로 휘두른다. 근접 휘두르기와 투척용.
	 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Recoil")
	float RecoilKickBack = 80.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Recoil")
	float RecoilPitch = 120.f;

	/** 무작위 옆 킥의 최댓값. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Recoil", meta = (ClampMin = "0"))
	float RecoilYaw = 30.f;

	/**
	 * 연사 상승 구간에서 발마다 조준이 올라가는 양. 사격을 멈추면 시점이 되돌아오되 플레이어가 끌어내린 만큼은 뺀다.
	 * 킥은 매번 같은 고정 분사 패턴을 따라 익힐 수 있다. GetSprayKick 참고.
	 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Recoil", meta = (ClampMin = "0", Units = "deg"))
	float RecoilAimPitch = 0.f;

	/** 상승 후 흔들림이 가장 클 때 발마다 조준이 옆으로 도는 양. 되돌아오지 않는다. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Recoil", meta = (ClampMin = "0", Units = "deg"))
	float RecoilAimYaw = 0.f;

	/** 조준이 옆으로 흔들리기 전에 곧게 올라가는 연사 발 수. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Recoil", meta = (ClampMin = "0"))
	int32 RecoilClimbShots = 6;

	/** 흔들림이 시작된 뒤 발마다 계속 더하는 RecoilAimPitch의 비율. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Recoil", meta = (ClampMin = "0"))
	float RecoilSwayPitchScale = 0.2f;

	/** 흔들림이 오른쪽으로 갔다가 왼쪽으로 가로질러 다시 돌아오는 데 걸리는 발 수. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Recoil", meta = (ClampMin = "1"))
	int32 RecoilSwayShots = 10;

	/** 연사의 발마다 킥 (위, 오른쪽) deg. 설정하면 상승과 흔들림을 대신한다. 마지막 값이 반복된다. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Recoil")
	TArray<FVector2D> RecoilPattern;

	/** 사격이 이보다 오래 멈추면 패턴의 첫 발부터 새 연사가 시작된다. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Recoil", meta = (ClampMin = "0", Units = "s"))
	float SprayResetTime = 0.3f;

	/** 무기 메시에서 재생. */
	UPROPERTY(EditDefaultsOnly, Category = "Weapon|Effects")
	TObjectPtr<UAnimSequence> FireAnimation;

	UPROPERTY(EditDefaultsOnly, Category = "Weapon|Effects")
	TObjectPtr<UAnimSequence> ReloadAnimation;

	/**
	 * ReloadAnimation이 움직이는 탄창 뼈. 손으로 빼고 넣는 걸 전제로 만든 애니메이션이라 탄창이 총에서 멀리(1m 넘게)
	 * 날아가므로, MagazineHideDistance보다 멀어진 동안은 숨기고 1인칭 왼손이 보이는 탄창을 따라간다. 비우면 안 함.
	 */
	UPROPERTY(EditDefaultsOnly, Category = "Weapon|Effects")
	FName MagazineBone;

	/** 탄창 뼈가 첫 프레임 자리에서 이만큼(cm) 멀어지면 숨긴다. */
	UPROPERTY(EditDefaultsOnly, Category = "Weapon|Effects", meta = (ClampMin = "1", Units = "cm"))
	float MagazineHideDistance = 25.f;

	/** 탄창을 받치는 왼손 자리를 탄창 뼈에서 옮기는 양(그립 공간 cm: 오른쪽, 앞, 위). 뼈는 보통 탄창 윗부분이다. */
	UPROPERTY(EditDefaultsOnly, Category = "Weapon|Effects")
	FVector MagazineHandOffset = FVector(0.f, 0.f, -8.f);

	/** 탄창이 숨은 동안 왼손이 내려가 있는 깊이(그립 공간 cm, 탄창 자리 아래). 화면 아래로 새 탄창을 가지러 간 모양. */
	UPROPERTY(EditDefaultsOnly, Category = "Weapon|Effects", meta = (ClampMin = "0", Units = "cm"))
	float MagazineFetchDrop = 25.f;

	UPROPERTY(EditDefaultsOnly, Category = "Weapon|Effects")
	TObjectPtr<USoundBase> FireSound;

	UPROPERTY(EditDefaultsOnly, Category = "Weapon|Effects")
	TObjectPtr<USoundBase> ReloadSound;

	/** 무기를 꺼낼 때 재생. */
	UPROPERTY(EditDefaultsOnly, Category = "Weapon|Effects")
	TObjectPtr<USoundBase> EquipSound;

	/** 빈 탄창으로 방아쇠를 당길 때(무장만, 든 사람에게만). */
	UPROPERTY(EditDefaultsOnly, Category = "Weapon|Effects")
	TObjectPtr<USoundBase> DryFireSound;

	/** 저절로 차는 능력(RechargeTime)이 하나 찼을 때 든 사람에게만 2D. 구매 시간에는 내지 않는다. */
	UPROPERTY(EditDefaultsOnly, Category = "Weapon|Effects")
	TObjectPtr<USoundBase> RechargeReadySound;

	/** 로컬 플레이어가 빈 탄창으로 쏘려 했다. */
	void PlayDryFire() const;

	UPROPERTY(EditDefaultsOnly, Category = "Weapon|Effects")
	TObjectPtr<USoundBase> ImpactSurfaceSound;

	UPROPERTY(EditDefaultsOnly, Category = "Weapon|Effects")
	TObjectPtr<USoundBase> ImpactPawnSound;

	/** MuzzleSocket에 붙인다. */
	UPROPERTY(EditDefaultsOnly, Category = "Weapon|Effects")
	TObjectPtr<UParticleSystem> MuzzleFlash;

	/** MuzzleFlash에서 꺼 둔 이미터: 시야를 가리는 연기 전부. */
	UPROPERTY(EditDefaultsOnly, Category = "Weapon|Effects")
	TArray<FName> HiddenMuzzleEmitters = { TEXT("Smoke Residual"), TEXT("Smoke"), TEXT("FlashCore Smoke"), TEXT("FlashCoreSmoke") };

	/** 총구에서 각 탄이 맞은 곳까지 날며 X축을 따라 눕는다(UWDShotEffects). 근접은 없음. */
	UPROPERTY(EditDefaultsOnly, Category = "Weapon|Effects")
	TObjectPtr<UStaticMesh> TracerMesh;

	/** 탄이 표면에 닿은 곳에 스폰. Z축이 표면 바깥을 향한다. */
	UPROPERTY(EditDefaultsOnly, Category = "Weapon|Effects")
	TObjectPtr<UParticleSystem> ImpactEffect;

	/** 탄이 캐릭터에 닿은 곳에 스폰. Z축이 몸 바깥을 향한다. */
	UPROPERTY(EditDefaultsOnly, Category = "Weapon|Effects")
	TObjectPtr<UParticleSystem> ImpactPawnEffect;

	/** 사격이 나가는 무기 메시의 소켓. 없으면 메시 원점. */
	UPROPERTY(EditDefaultsOnly, Category = "Weapon|Effects")
	FName MuzzleSocket = TEXT("MuzzleFlash");

	/** 발마다 ShellEjectSocket에서 던지는 탄피. Z축을 따라 눕는다. 탄피가 없는 무기는 없음. */
	UPROPERTY(EditDefaultsOnly, Category = "Weapon|Effects")
	TObjectPtr<UStaticMesh> ShellMesh;

	UPROPERTY(EditDefaultsOnly, Category = "Weapon|Effects")
	FName ShellEjectSocket = TEXT("AmmoEject");

	/** 탄피가 나가는 방향(무기 메시 공간): X는 총열 방향, Y는 오른쪽, Z는 위. */
	UPROPERTY(EditDefaultsOnly, Category = "Weapon|Effects")
	FVector ShellEjectDirection = FVector(-0.3f, 1.f, 0.6f);

	UPROPERTY(EditDefaultsOnly, Category = "Weapon|Effects", meta = (ClampMin = "0", Units = "cm/s"))
	float ShellEjectSpeed = 300.f;

	/** 이 머신의 플레이어가 들고 1인칭으로 본다. 멀티캐스트 이펙트는 이 머신을 건너뛴다. */
	bool IsHeldByLocalPlayer() const;

protected:
	virtual void OnRep_Owner() override;

	/** 1인칭에서 손에 드는 스태틱 메시(장치 · 수류탄). 무기 메시(FirstPersonMesh)에 붙어 있어야 한다. 없으면 nullptr. */
	virtual UStaticMeshComponent* GetFirstPersonHeldMesh() const { return nullptr; }

	UFUNCTION()
	void OnRep_Ammo();

	/** 소지자의 장비에 알려, 구매 메뉴가 되팔 수 있는 것을 보여 준다. */
	UFUNCTION()
	void OnRep_RefundPrice();

	/** 이 머신이 보는 메시: 로컬 플레이어는 1인칭, 나머지는 3인칭. */
	USkeletalMeshComponent* GetVisibleMesh() const;
	void EjectShell(USkeletalMeshComponent* Mesh) const;

	/** 소유자가 1인칭 리그에서 본다. 오른손은 Grip(기본은 컴포넌트 원점)을 쥔다. */
	UPROPERTY(VisibleAnywhere, Category = "Mesh")
	TObjectPtr<USkeletalMeshComponent> FirstPersonMesh;

	/** 다른 사람들이 몸에서 본다. */
	UPROPERTY(VisibleAnywhere, Category = "Mesh")
	TObjectPtr<USkeletalMeshComponent> ThirdPersonMesh;

	UPROPERTY(ReplicatedUsing = OnRep_Ammo)
	int32 Ammo = 0;

	UPROPERTY(ReplicatedUsing = OnRep_Ammo)
	int32 ReserveAmmo = 0;

	UPROPERTY(ReplicatedUsing = OnRep_Ammo)
	double RechargeEndTime = 0.0;

	float RechargeTime = 0.f;
	int32 RechargeUpTo = 0;
	FTimerHandle RechargeTimer;

	/** 서버: 충전이 부족하면 하나를 되돌리기 시작하고, 부족하지 않으면 멈춘다. */
	void UpdateRecharge();
	void FinishRecharge();
	/** 든 사람의 머신: 충전 하나가 찼다는 소리(RechargeReadySound). */
	void PlayRechargeReady() const;

	/** 소유 클라이언트: 직전 OnRep_Ammo 때의 값. 충전이 끝나 탄이 는 것을 구매 · 라운드 지급과 가른다. */
	int32 LastRepAmmo = 0;
	double LastRepRechargeEndTime = 0.0;

	UPROPERTY(ReplicatedUsing = OnRep_RefundPrice)
	int32 RefundPrice = 0;

	UPROPERTY(Transient)
	TSubclassOf<AWDWeapon> ReplacedClass;

private:
	/** 펴진 두 손 사이로 손에 든 메시를 옮기거나(장착) 무기 메시로 되돌린다. bShowHeldMeshInOpenHands일 때만. */
	void PlaceHeldMesh(bool bEquipped);

	/** 손에 든 메시의 원래 자리(무기 메시 기준). 받쳐 들었다 내려놓을 때 되돌린다. */
	FTransform HeldMeshRestTransform;

	double LastFireTime = -1.0;
	/** 지난 공격 뒤 다음 공격까지 기다릴 시간. */
	float LastShotInterval = 0.f;
	EWDAttack LastAttack = EWDAttack::Primary;
	int32 SprayShotIndex = 0;
	/** 마지막 사격 직후의 산포. GetSpreadBloom이 여기서부터 회복시킨다. */
	float SpreadBloomAtLastShot = 0.f;
	double LastFireEffectTime = -1.0;
	double LastReloadEffectTime = -1.0;
	float LastReloadDuration = 0.f;
	double LastEquipTime = -1.0;

	/** 재장전 이펙트를 재생한 메시에서 탄창을 숨기고 보이는 시각(애니메이션 초, 숨김 · 보임 번갈아). 처음 재생 때 잰다. */
	TArray<float> MagazineToggleTimes;
	bool bMagazineTimesMeasured = false;
	int32 NextMagazineToggle = 0;
	bool bMagazineHidden = false;
	TWeakObjectPtr<USkeletalMeshComponent> MagazineMesh;
	FTimerHandle MagazineToggleTimer;
	/** ReloadAnimation을 샘플링해 MagazineToggleTimes를 채운다. */
	void MeasureMagazineToggles();
	/** 지금 재장전 애니메이션 시각 기준 다음 숨김 · 보임을 예약한다. */
	void ScheduleMagazineToggle();
	void HandleMagazineToggle();
	void SetMagazineHidden(bool bHide);
	bool bAlwaysTickFirstPerson = false;
	/** 마지막 SetEquipped 값. 메시가 보이는지로 판단하면 부모(1인칭 리그)를 숨긴 경우에 틀린다. 처음엔 장착 전이라도 켜 둔다. */
	bool bMeshesEquipped = true;
	bool bHiddenForAction = false;
	/** 두 메시(와 붙은 것들)는 장착됐고 동작으로 숨기지 않았을 때 보인다. */
	void ApplyMeshVisibility();
};
