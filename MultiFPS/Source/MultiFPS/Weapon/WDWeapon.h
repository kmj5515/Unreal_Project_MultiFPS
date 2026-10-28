// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Weapon/WDShotEffects.h"
#include "WDWeapon.generated.h"

class AWDCharacter;
class UAnimSequence;
class UGameplayAbility;
class UParticleSystem;
class USkeletalMeshComponent;
class USoundBase;
class UStaticMesh;
class UWDThirdPersonAnimSet;

/** Trace channel for bullets. Defined as "Weapon" in DefaultEngine.ini, blocking by default. */
#define WD_TRACE_CHANNEL_WEAPON ECC_GameTraceChannel1

UENUM(BlueprintType)
enum class EWDFireMode : uint8
{
	/** Fires while the trigger is held. */
	Automatic,
	/** One shot per trigger press. */
	SemiAutomatic,
};

/**
 * The fixed slot a weapon is carried in. Keys 1 to 3 select the arms, 4 the bomb, and C, Q, E and X the agent's
 * abilities (UWDAgentDefinition), in this order.
 */
UENUM(BlueprintType)
enum class EWDWeaponSlot : uint8
{
	Primary,
	Secondary,
	Melee,
	/** The round's bomb, carried by one attacker (AWDBombWeapon). */
	Bomb,
	Ability1,
	Ability2,
	/** The ability that comes back free each round. */
	Signature,
	Ultimate,
	MAX UMETA(Hidden),
};

namespace WDWeaponSlots
{
	/** Guns and the knife: the wheel cycles through these, and the hands go back to one after a throw or the bomb. */
	inline bool IsArmament(EWDWeaponSlot Slot) { return Slot <= EWDWeaponSlot::Melee; }
	inline bool IsAbility(EWDWeaponSlot Slot) { return Slot >= EWDWeaponSlot::Ability1 && Slot < EWDWeaponSlot::MAX; }
}

DECLARE_MULTICAST_DELEGATE_OneParam(FWDOnAmmoChanged, AWDWeapon*);
DECLARE_MULTICAST_DELEGATE_OneParam(FWDOnReloadStarted, AWDWeapon*);

/**
 * A weapon owned by a character, carried in one fixed slot. The server owns ammo; the owning client also counts
 * its own shots so the magazine reads correctly before the server's value arrives.
 *
 * The fire input activates FireAbility, which reads the stats here: a shot by default
 * (UWDGameplayAbility_FireWeapon: hitscan bullets, traced the moment they are fired, or a short swept trace for
 * melee), or a projectile (UWDGameplayAbility_LaunchProjectile: grenades, launchers). Reloading is
 * UWDGameplayAbility_Reload.
 * Each weapon is a Blueprint subclass (Content/Blueprints/Weapons) that sets its stats, meshes, sounds and effects.
 */
UCLASS(Abstract)
class MULTIFPS_API AWDWeapon : public AActor
{
	GENERATED_BODY()

public:
	AWDWeapon();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void BeginPlay() override;

	/** Places the meshes on Character's first-person rig and body. Runs on every machine. */
	void AttachToCharacter(AWDCharacter* Character);
	void SetEquipped(bool bEquipped);
	USkeletalMeshComponent* GetFirstPersonMesh() const { return FirstPersonMesh; }
	USkeletalMeshComponent* GetThirdPersonMesh() const { return ThirdPersonMesh; }

	/** True once the fire interval has passed and a round is loaded. The server allows shots to arrive bunched by network jitter. */
	bool CanFire(double Now, bool bServerCheck) const;
	/** Starts the fire interval and spends a round. */
	void RecordShot(double Now);
	bool CanReload() const { return bUsesAmmo && Ammo < MagazineSize && ReserveAmmo > 0; }
	/** False once a weapon that uses ammo has none left anywhere; such a weapon cannot be selected. */
	bool HasAnyAmmo() const { return !bUsesAmmo || Ammo > 0 || ReserveAmmo > 0; }
	/** Moves rounds from the reserve into the magazine. */
	void Reload();
	/** Server: sets the rounds in the magazine, up to MagazineSize. Ability charges are counted this way. */
	void SetAmmo(int32 NewAmmo);
	/** Server: sets the rounds in reserve, as a weapon picked up from the ground keeps its own. */
	void SetReserveAmmo(int32 NewReserveAmmo);

	/**
	 * Server: an agent's ability brings a spent charge back Time after it is spent, while it has fewer than UpTo
	 * (FWDAgentAbility::RechargeTime). A Time of 0 brings none back.
	 */
	void SetRecharge(float Time, int32 UpTo);
	/** Server world time the next charge comes back at; 0 while none is on its way. Seen by the owner only. */
	double GetRechargeEndTime() const { return RechargeEndTime; }

	/** Muzzle flash, sound, weapon animation and casing on this machine. Nothing on a dedicated server. */
	void PlayFireEffects();
	void PlayReloadEffects();

	/** Where a bullet struck: impact particles and sound on this machine. Nothing on a dedicated server. */
	void PlayImpactEffects(const FHitResult& Hit) const;

	/**
	 * Plays a shot on every machine except the shooter's, which already played it: the fire effects, and the
	 * bullets traced again for tracers and impacts. Shot has no bullets for a throw.
	 */
	UFUNCTION(NetMulticast, Unreliable)
	void MulticastFired(const FWDShot& Shot);

	/** Where shots leave the mesh this machine sees, for tracers. */
	FVector GetMuzzleLocation() const;

	UFUNCTION(NetMulticast, Unreliable)
	void MulticastReloaded();

	float GetFireInterval() const { return 60.f / RoundsPerMinute; }
	int32 GetAmmo() const { return Ammo; }
	int32 GetReserveAmmo() const { return ReserveAmmo; }

	/** Half-angle bullets scatter in right now: grows with sustained fire, tightens as the holder aims. */
	float GetCurrentSpreadAngle() const;
	/** Extra spread from recent shots at time Now, recovering since the last one. */
	float GetSpreadBloom(double Now) const;
	/** World time of the last shot on this machine, -1 before the first. */
	double GetLastFireTime() const { return LastFireTime; }
	/** Which shot of the current spray the last one was, from 0. */
	int32 GetSprayShotIndex() const { return SprayShotIndex; }
	/** How far shot ShotIndex of a spray turns the aim, as (up, right) in degrees. */
	FVector2D GetSprayKick(int32 ShotIndex) const;
	/** World times the fire and reload effects last played on this machine, -1 before the first. Bodies animate from these. */
	double GetLastFireEffectTime() const { return LastFireEffectTime; }
	double GetLastReloadEffectTime() const { return LastReloadEffectTime; }
	/** World time this weapon was last brought out on this machine, -1 before the first. */
	double GetLastEquipTime() const { return LastEquipTime; }
	/** Damage of a bullet that hit Distance from the shooter, before the body part's multiplier. */
	float GetDamageAtRange(float Distance) const;

	FWDOnAmmoChanged OnAmmoChanged;

	/**
	 * Server: bought this buy phase for Price in place of a weapon of class Replaced (none when the slot was empty),
	 * which selling it gives back. A Price of 0 makes it no longer sellable.
	 */
	void SetPurchase(int32 Price, TSubclassOf<AWDWeapon> Replaced);
	/** What selling it gives back; 0 when it cannot be sold. Known to the owner. */
	int32 GetRefundPrice() const { return RefundPrice; }
	/** Server: the weapon selling it gives back; none to leave the slot empty. */
	TSubclassOf<AWDWeapon> GetReplacedClass() const { return ReplacedClass; }

	/** A reload began; it takes ReloadTime. Fires wherever the reload effects play. */
	FWDOnReloadStarted OnReloadStarted;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon")
	FText DisplayName;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon")
	EWDWeaponSlot Slot = EWDWeaponSlot::Primary;

	/** Activated by the fire input while this weapon is held. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon")
	TSubclassOf<UGameplayAbility> FireAbility;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon")
	EWDFireMode FireMode = EWDFireMode::Automatic;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon", meta = (ClampMin = "1"))
	float RoundsPerMinute = 600.f;

	/** Damage per bullet to the body. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon", meta = (ClampMin = "0"))
	float Damage = 25.f;

	/** Damage scale for a bullet to the head (AWDCharacter::HeadBone). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon", meta = (ClampMin = "0"))
	float HeadshotMultiplier = 3.f;

	/** Damage starts falling off beyond this distance from the shooter, reaching MinRangeDamageScale at DamageFalloffEnd. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Range", meta = (ClampMin = "0", Units = "cm"))
	float DamageFalloffStart = 5000.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Range", meta = (ClampMin = "0", Units = "cm"))
	float DamageFalloffEnd = 5000.f;

	/** Damage scale at DamageFalloffEnd and beyond. 1 keeps full damage at any range. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Range", meta = (ClampMin = "0", ClampMax = "1"))
	float MinRangeDamageScale = 1.f;

	/** Bullets per shot; more than one for shotguns. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon", meta = (ClampMin = "1"))
	int32 BulletsPerShot = 1;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon", meta = (ClampMin = "0", Units = "cm"))
	float MaxRange = 20000.f;

	/** Half-angle of the cone bullets scatter in. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon", meta = (ClampMin = "0", Units = "deg"))
	float SpreadAngle = 1.5f;

	/** Spread added by each shot, recovering at SpreadRecoveryRate once firing stops. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon", meta = (ClampMin = "0", Units = "deg"))
	float SpreadPerShot = 0.f;

	/** Most spread sustained fire can add on top of SpreadAngle. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon", meta = (ClampMin = "0", Units = "deg"))
	float MaxSpreadBloom = 0.f;

	/** Degrees per second the added spread shrinks by. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon", meta = (ClampMin = "0"))
	float SpreadRecoveryRate = 4.f;

	/** Moving slower than this costs no accuracy, and walking (Shift) little, so shots stay near the aim. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Movement Spread", meta = (ClampMin = "0", Units = "cm/s"))
	float AccurateMoveSpeed = 200.f;

	/** Spread added when running at full speed, growing from AccurateMoveSpeed. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Movement Spread", meta = (ClampMin = "0", Units = "deg"))
	float MovingSpreadAngle = 2.5f;

	/** Spread added while in the air. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Movement Spread", meta = (ClampMin = "0", Units = "deg"))
	float AirSpreadAngle = 6.f;

	/** Spread scale while crouched on the ground. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Movement Spread", meta = (ClampMin = "0"))
	float CrouchSpreadMultiplier = 0.8f;

	/** Radius of the sphere each bullet sweeps, 0 for a line. Melee weapons sweep a sphere a short way. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon", meta = (ClampMin = "0", Units = "cm"))
	float TraceRadius = 0.f;

	/**
	 * How much wall a bullet goes through, all walls on its way together (WDWeaponHits::MeasureWalls). 0 stops at the
	 * first wall.
	 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Penetration", meta = (ClampMin = "0", Units = "cm"))
	float PenetrationDepth = 0.f;

	/** Damage scale after going through PenetrationDepth of wall; less wall takes off proportionally less. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Penetration", meta = (ClampMin = "0", ClampMax = "1"))
	float PenetratedDamageScale = 0.5f;

	/** Damage scale after going through Thickness of wall; 0 when that is more than PenetrationDepth. */
	float GetPenetrationDamageScale(float Thickness) const;

	/** How fast a TracerMesh streak flies from the muzzle to where the bullet hit. Only a look; bullets hit at once. 0 shows none. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Effects", meta = (ClampMin = "0", Units = "cm/s"))
	float TracerSpeed = 90000.f;

	/** How far bots hear a shot. 0 makes no noise. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon", meta = (ClampMin = "0", Units = "cm"))
	float NoiseRange = 10000.f;

	/** Melee weapons never run out and do not reload. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Ammo")
	bool bUsesAmmo = true;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Ammo", meta = (ClampMin = "1"))
	int32 MagazineSize = 30;

	/** Spare rounds carried on spawn. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Ammo", meta = (ClampMin = "0"))
	int32 StartingReserveAmmo = 90;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Ammo", meta = (ClampMin = "0", Units = "s"))
	float ReloadTime = 2.f;

	/** Melee and thrown weapons are not aimed down a sight. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Aim")
	bool bCanAim = true;

	/** Where the line of sight crosses the weapon, relative to the first-person rig. Aiming brings this onto the view axis. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Aim", meta = (Units = "cm"))
	FVector SightLocation = FVector(20.f, 12.f, -10.f);

	/** Time to bring the sight up to the eye. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Aim", meta = (ClampMin = "0.01", Units = "s"))
	float AimTime = 0.2f;

	/** Field of view while fully aimed. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Aim", meta = (ClampMin = "5", ClampMax = "170", Units = "deg"))
	float AimFOV = 75.f;

	/** SpreadAngle is scaled by this while fully aimed. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Aim", meta = (ClampMin = "0", ClampMax = "1"))
	float AimSpreadMultiplier = 0.3f;

	/** Where other players see the grip, relative to the feet: forward, right, up. The weapon pitches with the view. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Third Person", meta = (Units = "cm"))
	FVector ThirdPersonHoldLocation = FVector(25.f, 20.f, 115.f);

	/** The left hand takes LeftHandGripLocation; otherwise it hangs free. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Third Person")
	bool bTwoHandedHold = false;

	/** Where the left hand grips, in weapon mesh space. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Third Person", meta = (EditCondition = "bTwoHandedHold", Units = "cm"))
	FVector LeftHandGripLocation = FVector::ZeroVector;

	/** The torso turns this far right so the left hand reaches along a long weapon. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Third Person", meta = (Units = "deg"))
	float ThirdPersonTorsoYaw = 0.f;

	/**
	 * How the body moves while holding this weapon. The weapon follows the right hand of these clips and is turned
	 * along the view, and the left hand takes LeftHandGripLocation when bTwoHandedHold. Without a set the grip is
	 * posed from ThirdPersonHoldLocation and ThirdPersonTorsoYaw.
	 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Third Person")
	TObjectPtr<UWDThirdPersonAnimSet> ThirdPersonAnims;

	/**
	 * First-person kick per shot, as speeds given to the weapon's recoil springs. Visual only.
	 * Negative values thrust forward and swing down, for melee swings and throws.
	 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Recoil")
	float RecoilKickBack = 80.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Recoil")
	float RecoilPitch = 120.f;

	/** Largest random sideways kick. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Recoil", meta = (ClampMin = "0"))
	float RecoilYaw = 30.f;

	/**
	 * How far each shot of the climb raises the aim. The view settles back once firing stops, less whatever the player
	 * pulled down. The kick follows a fixed spray pattern, the same every time, so it can be learned: see GetSprayKick.
	 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Recoil", meta = (ClampMin = "0", Units = "deg"))
	float RecoilAimPitch = 0.f;

	/** Sideways turn of the aim per shot at the widest of the sway after the climb. It does not settle back. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Recoil", meta = (ClampMin = "0", Units = "deg"))
	float RecoilAimYaw = 0.f;

	/** Shots of a spray that climb straight up before the aim starts swaying sideways. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Recoil", meta = (ClampMin = "0"))
	int32 RecoilClimbShots = 6;

	/** Share of RecoilAimPitch each shot keeps adding once the sway starts. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Recoil", meta = (ClampMin = "0"))
	float RecoilSwayPitchScale = 0.2f;

	/** Shots for the sway to go right, back across to the left and back again. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Recoil", meta = (ClampMin = "1"))
	int32 RecoilSwayShots = 10;

	/** Kick of each shot of a spray as (up, right), in degrees, replacing the climb and sway when set. The last repeats. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Recoil")
	TArray<FVector2D> RecoilPattern;

	/** A pause in firing longer than this starts a new spray at the first shot of the pattern. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Recoil", meta = (ClampMin = "0", Units = "s"))
	float SprayResetTime = 0.3f;

	/** Played on the weapon mesh. */
	UPROPERTY(EditDefaultsOnly, Category = "Weapon|Effects")
	TObjectPtr<UAnimSequence> FireAnimation;

	UPROPERTY(EditDefaultsOnly, Category = "Weapon|Effects")
	TObjectPtr<UAnimSequence> ReloadAnimation;

	UPROPERTY(EditDefaultsOnly, Category = "Weapon|Effects")
	TObjectPtr<USoundBase> FireSound;

	UPROPERTY(EditDefaultsOnly, Category = "Weapon|Effects")
	TObjectPtr<USoundBase> ReloadSound;

	/** Played when the weapon is drawn. */
	UPROPERTY(EditDefaultsOnly, Category = "Weapon|Effects")
	TObjectPtr<USoundBase> EquipSound;

	UPROPERTY(EditDefaultsOnly, Category = "Weapon|Effects")
	TObjectPtr<USoundBase> ImpactSurfaceSound;

	UPROPERTY(EditDefaultsOnly, Category = "Weapon|Effects")
	TObjectPtr<USoundBase> ImpactPawnSound;

	/** Attached to MuzzleSocket. */
	UPROPERTY(EditDefaultsOnly, Category = "Weapon|Effects")
	TObjectPtr<UParticleSystem> MuzzleFlash;

	/** Emitters of MuzzleFlash left off: all of its smoke, which hides the view. */
	UPROPERTY(EditDefaultsOnly, Category = "Weapon|Effects")
	TArray<FName> HiddenMuzzleEmitters = { TEXT("Smoke Residual"), TEXT("Smoke"), TEXT("FlashCore Smoke"), TEXT("FlashCoreSmoke") };

	/** Flies from the muzzle to where each bullet hit, lying along its X axis (UWDShotEffects). None for melee. */
	UPROPERTY(EditDefaultsOnly, Category = "Weapon|Effects")
	TObjectPtr<UStaticMesh> TracerMesh;

	/** Spawned where a bullet strikes a surface, its Z axis out of the surface. */
	UPROPERTY(EditDefaultsOnly, Category = "Weapon|Effects")
	TObjectPtr<UParticleSystem> ImpactEffect;

	/** Spawned where a bullet strikes a character, its Z axis out of the body. */
	UPROPERTY(EditDefaultsOnly, Category = "Weapon|Effects")
	TObjectPtr<UParticleSystem> ImpactPawnEffect;

	/** Socket on the weapon mesh where shots leave. The mesh's origin is used when it has none. */
	UPROPERTY(EditDefaultsOnly, Category = "Weapon|Effects")
	FName MuzzleSocket = TEXT("MuzzleFlash");

	/** Thrown out of ShellEjectSocket on each shot, lying along its Z axis. None for weapons without casings. */
	UPROPERTY(EditDefaultsOnly, Category = "Weapon|Effects")
	TObjectPtr<UStaticMesh> ShellMesh;

	UPROPERTY(EditDefaultsOnly, Category = "Weapon|Effects")
	FName ShellEjectSocket = TEXT("AmmoEject");

	/** Direction casings leave in, in the weapon mesh's space: X along the barrel, Y to the right, Z up. */
	UPROPERTY(EditDefaultsOnly, Category = "Weapon|Effects")
	FVector ShellEjectDirection = FVector(-0.3f, 1.f, 0.6f);

	UPROPERTY(EditDefaultsOnly, Category = "Weapon|Effects", meta = (ClampMin = "0", Units = "cm/s"))
	float ShellEjectSpeed = 300.f;

	/** A player on this machine holds it and sees it in first person; the multicast effects skip this machine. */
	bool IsHeldByLocalPlayer() const;

protected:
	UFUNCTION()
	void OnRep_Ammo();

	/** Tells the carrier's equipment, so the buy menu shows what can be sold back. */
	UFUNCTION()
	void OnRep_RefundPrice();

	/** The mesh this machine sees: first person for the local player, third person for everyone else. */
	USkeletalMeshComponent* GetVisibleMesh() const;
	void EjectShell(USkeletalMeshComponent* Mesh) const;

	/** Seen by the owner, on the first-person rig. The grip sits at the component's origin. */
	UPROPERTY(VisibleAnywhere, Category = "Mesh")
	TObjectPtr<USkeletalMeshComponent> FirstPersonMesh;

	/** Seen by everyone else, on the body. */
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

	/** Server: starts bringing a charge back when one is missing, or stops when none is. */
	void UpdateRecharge();
	void FinishRecharge();

	UPROPERTY(ReplicatedUsing = OnRep_RefundPrice)
	int32 RefundPrice = 0;

	UPROPERTY(Transient)
	TSubclassOf<AWDWeapon> ReplacedClass;

private:
	double LastFireTime = -1.0;
	int32 SprayShotIndex = 0;
	/** Bloom just after the last shot; GetSpreadBloom recovers it from there. */
	float SpreadBloomAtLastShot = 0.f;
	double LastFireEffectTime = -1.0;
	double LastReloadEffectTime = -1.0;
	double LastEquipTime = -1.0;
};
