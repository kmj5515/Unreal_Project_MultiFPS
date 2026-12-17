// Copyright Epic Games, Inc. All Rights Reserved.

#include "Character/WDCharacter.h"
#include "AISystem.h"
#include "AbilitySystem/WDAttributeSet.h"
#include "AbilitySystem/WDBlindedEffect.h"
#include "AbilitySystem/WDDamageEffect.h"
#include "AbilitySystem/WDGameplayTags.h"
#include "AbilitySystemComponent.h"
#include "AnimationRuntime.h"
#include "Camera/CameraComponent.h"
#include "Character/WDAgentDefinition.h"
#include "Character/WDCharacterAnimInstance.h"
#include "Character/WDCharacterMovementComponent.h"
#include "Character/WDFirstPersonAnimComponent.h"
#include "Character/WDFootstepComponent.h"
#include "Character/WDHealCueComponent.h"
#include "Character/WDSurgeCueComponent.h"
#include "Character/WDFirstPersonArmsAnimInstance.h"
#include "Character/WDFirstPersonCameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "EnhancedInputComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Game/WDGameMode.h"
#include "Game/WDBomb.h"
#include "Game/WDGameState.h"
#include "GameFramework/SpringArmComponent.h"
#include "Input/WDInputConfig.h"
#include "Input/WDInputHelpers.h"
#include "Input/WDInputSettings.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "InputAction.h"
#include "InputMappingContext.h"
#include "Net/UnrealNetwork.h"
#include "Perception/AISense_Damage.h"
#include "Player/WDPlayerController.h"
#include "Player/WDPlayerState.h"
#include "Kismet/GameplayStatics.h"
#include "Audio/WDVoiceComponent.h"
#include "Settings/WDGameUserSettings.h"
#include "MultiFPS.h"
#include "Weapon/WDDeviceWeapon.h"
#include "Weapon/WDEquipmentComponent.h"
#include "WDLagCompensation.h"
#include "Weapon/WDWeapon.h"
#include "Weapon/WDSmokeSubsystem.h"
#include "Weapon/WDWeaponAbilities.h"

AWDCharacter::AWDCharacter(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer.SetDefaultSubobjectClass<UWDCharacterMovementComponent>(ACharacter::CharacterMovementComponentName))
{
	PrimaryActorTick.bCanEverTick = true;

	// 이동과 트레이스 전용: 물리 시뮬레이션에서는 캡슐이 파편이 쌓이는 움직이지 않는 벽이 된다
	GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::QueryOnly);

	FirstPersonCamera = CreateDefaultSubobject<UWDFirstPersonCameraComponent>(TEXT("FirstPersonCamera"));
	FirstPersonCamera->SetupAttachment(GetCapsuleComponent());
	FirstPersonCamera->SetRelativeLocation(FVector(0.f, 0.f, BaseEyeHeight));
	FirstPersonCamera->bUsePawnControlRotation = true;

	DeathCameraArm = CreateDefaultSubobject<USpringArmComponent>(TEXT("DeathCameraArm"));
	DeathCameraArm->SetupAttachment(GetCapsuleComponent());
	DeathCameraArm->TargetArmLength = 300.f;
	DeathCameraArm->bUsePawnControlRotation = true;

	DeathCamera = CreateDefaultSubobject<UCameraComponent>(TEXT("DeathCamera"));
	DeathCamera->SetupAttachment(DeathCameraArm, USpringArmComponent::SocketName);
	DeathCamera->bAutoActivate = false;

	FirstPersonRig = CreateDefaultSubobject<USceneComponent>(TEXT("FirstPersonRig"));
	FirstPersonRig->SetupAttachment(FirstPersonCamera);

	FirstPersonMesh = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("FirstPersonMesh"));
	FirstPersonMesh->SetupAttachment(FirstPersonRig);
	FirstPersonMesh->SetOnlyOwnerSee(true);
	FirstPersonMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	FirstPersonMesh->CastShadow = false;
	// 팔은 소유자만 보므로 다른 사람에게는 포즈를 잡을 필요가 없다. 로컬 플레이어는 NotifyControllerChanged에서 바꾼다
	FirstPersonMesh->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::OnlyTickPoseWhenRendered;

	FirstPersonSleeves = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("FirstPersonSleeves"));
	FirstPersonSleeves->SetupAttachment(FirstPersonMesh);
	FirstPersonSleeves->SetOnlyOwnerSee(true);
	FirstPersonSleeves->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	FirstPersonSleeves->CastShadow = false;
	FirstPersonSleeves->SetLeaderPoseComponent(FirstPersonMesh);

	// 메시와 그 위치는 블루프린트 서브클래스가 정한다
	FirstPersonMesh->SetAnimInstanceClass(UWDFirstPersonArmsAnimInstance::StaticClass());

	GetMesh()->SetOwnerNoSee(true);
	GetMesh()->SetAnimInstanceClass(UWDCharacterAnimInstance::StaticClass());

	Equipment = CreateDefaultSubobject<UWDEquipmentComponent>(TEXT("Equipment"));
	FirstPersonAnim = CreateDefaultSubobject<UWDFirstPersonAnimComponent>(TEXT("FirstPersonAnim"));
	FirstPersonAnim->OnScopedChanged.AddUObject(this, &ThisClass::UpdateSlowWalk);
	Footsteps = CreateDefaultSubobject<UWDFootstepComponent>(TEXT("Footsteps"));
	HealCue = CreateDefaultSubobject<UWDHealCueComponent>(TEXT("HealCue"));
	SurgeCue = CreateDefaultSubobject<UWDSurgeCueComponent>(TEXT("SurgeCue"));

	DefaultAbilities = { UWDGameplayAbility_FireWeapon::StaticClass(), UWDGameplayAbility_FireWeaponAlt::StaticClass(), UWDGameplayAbility_LaunchProjectile::StaticClass(), UWDGameplayAbility_LaunchProjectileAlt::StaticClass(),
		UWDGameplayAbility_UseDevice::StaticClass(), UWDGameplayAbility_UseDeviceAlt::StaticClass(), UWDGameplayAbility_Reload::StaticClass() };

	// 캐릭터 피직스 에셋의 바디. 팔은 몸통으로 치고 다리는 조금 덜 받는다.
	BoneDamageMultipliers = {
		{ TEXT("thigh_l"), 0.85f }, { TEXT("thigh_r"), 0.85f },
	};
}

void AWDCharacter::PostInitializeComponents()
{
	Super::PostInitializeComponents();

	// 피직스 에셋이 있으면 총알이 캡슐을 통과해 몸 부위에 맞아 본별 피해를 준다
	USkeletalMeshComponent* Body = GetMesh();
	if (Body->GetSkeletalMeshAsset() && Body->GetPhysicsAsset())
	{
		GetCapsuleComponent()->SetCollisionResponseToChannel(WD_TRACE_CHANNEL_WEAPON, ECR_Ignore);
		Body->SetCollisionResponseToChannel(WD_TRACE_CHANNEL_WEAPON, ECR_Block);
	}
}

bool AWDCharacter::IsHeadBone(FName Bone) const
{
	const USkeletalMeshComponent* Body = GetMesh();
	for (; Bone != NAME_None; Bone = Body->GetParentBone(Bone))
	{
		if (Bone == HeadBone)
		{
			return true;
		}
	}
	return false;
}

void AWDCharacter::PlayHitReact(const FVector& ShotDirection, FName Bone)
{
	// 래그돌은 피직스가 포즈를 잡는다
	if (IsDead() || ShotDirection.IsNearlyZero())
	{
		return;
	}
	HitReactDirection = ShotDirection.GetSafeNormal();
	bHitReactHead = IsHeadBone(Bone);
	HitReactTime = GetWorld()->GetTimeSeconds();
}

float AWDCharacter::GetBoneDamageMultiplier(FName Bone, float HeadshotMultiplier) const
{
	const USkeletalMeshComponent* Body = GetMesh();
	while (Bone != NAME_None)
	{
		if (Bone == HeadBone)
		{
			return HeadshotMultiplier;
		}
		if (const float* Multiplier = BoneDamageMultipliers.Find(Bone))
		{
			return *Multiplier;
		}
		Bone = Body->GetParentBone(Bone);
	}
	return 1.f;
}

void AWDCharacter::BeginPlay()
{
	Super::BeginPlay();

	CameraBaseLocation = FirstPersonCamera->GetRelativeLocation();

	// 사격은 사수가 이 캐릭터를 본 위치 기준으로 판정한다
	UWDLagCompensation* LagCompensation = GetWorld()->GetSubsystem<UWDLagCompensation>();
	if (HasAuthority() && LagCompensation)
	{
		LagCompensation->Register(this);
	}

	// 누가 적인지는 로컬 플레이어와 이 캐릭터의 팀에 달렸고, 둘 다 바뀔 수 있다
	AWDGameState* WDGameState = GetWorld()->GetGameState<AWDGameState>();
	if (GetNetMode() != NM_DedicatedServer && WDGameState)
	{
		WDGameState->OnLocalTeamChanged.AddUObject(this, &ThisClass::HandleTeamsChanged);
		WDGameState->OnPlayersChanged.AddUObject(this, &ThisClass::HandleTeamsChanged);
		WDGameState->OnAgentsChanged.AddUObject(this, &ThisClass::HandleAgentsChanged);
	}
	UpdateAgentAppearance();
	if (UWDGameUserSettings* Settings = GetNetMode() != NM_DedicatedServer ? UWDGameUserSettings::Get() : nullptr)
	{
		Settings->OnEnemyColorChanged.AddUObject(this, &ThisClass::UpdateTeamHighlight);
	}
	UpdateTeamHighlight();
}

void AWDCharacter::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	if (IsDead())
	{
		return;
	}

	UpdateCameraOffset(DeltaSeconds);

	const AWDWeapon* Weapon = Equipment->GetCurrentWeapon();
	if (bWantsToFire && IsLocallyControlled() && Weapon && Weapon->FireMode == EWDFireMode::Automatic)
	{
		TryFire();
	}
}

void AWDCharacter::PossessedBy(AController* NewController)
{
	Super::PossessedBy(NewController);

	// 서버
	InitAbilitySystem();
	GrantDefaultAbilities();
	UpdateTeamHighlight();
	UpdateAgentAppearance();
}

void AWDCharacter::OnRep_PlayerState()
{
	Super::OnRep_PlayerState();

	// 소유 클라이언트와 시뮬레이션 프록시
	InitAbilitySystem();
	UpdateTeamHighlight();
	UpdateAgentAppearance();
}

void AWDCharacter::NotifyControllerChanged()
{
	// Super가 PreviousController를 덮어쓰므로 매핑 컨텍스트를 옮기려고 보관한다
	const AController* OldController = PreviousController;
	Super::NotifyControllerChanged();

	bWantsToFire = false;

	// 로컬 제어였던 캐릭터는 그때 설정을 불러왔으므로 컨텍스트를 이전 컨트롤러에서 뗄 수 있다
	const bool bLocalPlayer = IsLocallyControlled() && IsPlayerControlled();
	const UWDCharacterInputConfig* Config = bLocalPlayer ? LoadInputConfig() : LoadedInputConfig.Get();
	// 이 폰을 더는 갖지 않는 컨트롤러에 컨텍스트가 활성으로 남지 않게 이전 컨트롤러에서도 뗀다
	WDInput::MoveMappingContext(Config ? Config->MappingContext.Get() : nullptr, 0, OldController, Controller);

	// 1인칭 애니메이션은 이 카메라를 보는 플레이어만 본다
	FirstPersonAnim->SetComponentTickEnabled(bLocalPlayer);
	// 기준 포즈의 팔은 시야 아래라 그려질 때만 포즈를 잡으면 영영 화면에 못 들어온다
	FirstPersonMesh->VisibilityBasedAnimTickOption = bLocalPlayer
		? EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones
		: EVisibilityBasedAnimTickOption::OnlyTickPoseWhenRendered;
	// 무기의 1인칭 메시도 이 머신의 플레이어가 들 때만 돈다
	for (AWDWeapon* Weapon : Equipment->GetWeapons())
	{
		if (Weapon)
		{
			Weapon->RefreshMeshTicks();
		}
	}
}

void AWDCharacter::SetupPlayerInputComponent(UInputComponent* PlayerInputComponent)
{
	Super::SetupPlayerInputComponent(PlayerInputComponent);

	UEnhancedInputComponent* EnhancedInput = Cast<UEnhancedInputComponent>(PlayerInputComponent);
	if (!EnhancedInput)
	{
		UE_LOGF(LogMultiFPS, Error, "%ls needs an EnhancedInputComponent", *GetName());
		return;
	}

	const UWDCharacterInputConfig* Config = LoadInputConfig();
	if (!Config)
	{
		return;
	}

	EnhancedInput->BindAction(Config->MoveAction, ETriggerEvent::Triggered, this, &ThisClass::Input_Move);
	EnhancedInput->BindAction(Config->LookAction, ETriggerEvent::Triggered, this, &ThisClass::Input_Look);
	EnhancedInput->BindAction(Config->JumpAction, ETriggerEvent::Started, this, &ThisClass::Input_Jump);
	EnhancedInput->BindAction(Config->JumpAction, ETriggerEvent::Completed, this, &ThisClass::Input_StopJumping);
	EnhancedInput->BindAction(Config->WalkAction, ETriggerEvent::Started, this, &ThisClass::Input_StartWalk);
	EnhancedInput->BindAction(Config->WalkAction, ETriggerEvent::Completed, this, &ThisClass::Input_StopWalk);
	EnhancedInput->BindAction(Config->CrouchAction, ETriggerEvent::Started, this, &ThisClass::Input_StartCrouch);
	EnhancedInput->BindAction(Config->CrouchAction, ETriggerEvent::Completed, this, &ThisClass::Input_StopCrouch);
	EnhancedInput->BindAction(Config->FireAction, ETriggerEvent::Started, this, &ThisClass::Input_StartFire);
	EnhancedInput->BindAction(Config->FireAction, ETriggerEvent::Completed, this, &ThisClass::Input_StopFire);
	EnhancedInput->BindAction(Config->ReloadAction, ETriggerEvent::Started, this, &ThisClass::Input_Reload);
	if (Config->InspectAction)
	{
		EnhancedInput->BindAction(Config->InspectAction, ETriggerEvent::Started, this, &ThisClass::Input_Inspect);
	}
	EnhancedInput->BindAction(Config->CycleWeaponAction, ETriggerEvent::Started, this, &ThisClass::Input_CycleWeapon);
	EnhancedInput->BindAction(Config->AimAction, ETriggerEvent::Started, this, &ThisClass::Input_StartAim);
	EnhancedInput->BindAction(Config->AimAction, ETriggerEvent::Completed, this, &ThisClass::Input_StopAim);
}

void AWDCharacter::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (AWDGameState* WDGameState = GetWorld()->GetGameState<AWDGameState>())
	{
		WDGameState->OnLocalTeamChanged.RemoveAll(this);
		WDGameState->OnPlayersChanged.RemoveAll(this);
	}
	if (UWDGameUserSettings* Settings = UWDGameUserSettings::Get())
	{
		Settings->OnEnemyColorChanged.RemoveAll(this);
	}
	UnbindHealthSet();
	if (UWDLagCompensation* LagCompensation = GetWorld()->GetSubsystem<UWDLagCompensation>())
	{
		LagCompensation->Unregister(this);
	}

	Super::EndPlay(EndPlayReason);
}

void AWDCharacter::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(AWDCharacter, DeathState);
	DOREPLIFETIME_CONDITION(AWDCharacter, bWantsToAim, COND_SkipOwner);
	DOREPLIFETIME(AWDCharacter, RevealedUntil);
	DOREPLIFETIME(AWDCharacter, NearsightedUntil);
	DOREPLIFETIME(AWDCharacter, Surge);
	DOREPLIFETIME(AWDCharacter, SmokeStealth);
}

void AWDCharacter::MulticastRevived_Implementation()
{
	HealCue->PlayRevived();
}

void AWDCharacter::Reveal(float Duration)
{
	const AGameStateBase* GameState = GetWorld()->GetGameState();
	if (HasAuthority() && GameState && Duration > 0.f)
	{
		RevealedUntil = FMath::Max(RevealedUntil, GameState->GetServerWorldTimeSeconds() + Duration);
	}
}

bool AWDCharacter::IsRevealed() const
{
	const AGameStateBase* GameState = GetWorld()->GetGameState();
	return GameState && !IsDead() && GameState->GetServerWorldTimeSeconds() < RevealedUntil;
}

void AWDCharacter::Nearsight(float Duration)
{
	const AGameStateBase* GameState = GetWorld()->GetGameState();
	if (HasAuthority() && GameState && Duration > 0.f && !IsDead())
	{
		NearsightedUntil = FMath::Max(NearsightedUntil, GameState->GetServerWorldTimeSeconds() + Duration);
		OnRep_NearsightedUntil();
		UE_LOGF(LogMultiFPS, Verbose, "%ls nearsighted for %.1f s", *GetName(), Duration);
	}
}

bool AWDCharacter::IsNearsighted() const
{
	const AGameStateBase* GameState = GetWorld()->GetGameState();
	return GameState && !IsDead() && GameState->GetServerWorldTimeSeconds() < NearsightedUntil;
}

void AWDCharacter::StartSurge(float Duration, float MoveSpeedScale, float ReloadTimeScale, float KillExtension)
{
	const AGameStateBase* GameState = GetWorld()->GetGameState();
	if (!GameState || Duration <= 0.f)
	{
		return;
	}
	Surge.EndTime = GameState->GetServerWorldTimeSeconds() + Duration;
	Surge.MoveSpeedScale = MoveSpeedScale;
	Surge.ReloadTimeScale = ReloadTimeScale;
	Surge.KillExtension = KillExtension;
	OnRep_Surge();
}

void AWDCharacter::ExtendSurgeOnKill()
{
	if (HasAuthority() && IsSurging() && Surge.KillExtension > 0.f)
	{
		Surge.EndTime += Surge.KillExtension;
		OnRep_Surge();
		UE_LOGF(LogMultiFPS, Verbose, "%ls surge extended, %.1fs left", *GetName(), GetSurgeTimeLeft());
	}
}

bool AWDCharacter::IsSurging() const
{
	return GetSurgeTimeLeft() > 0.f;
}

float AWDCharacter::GetSurgeTimeLeft() const
{
	const AGameStateBase* GameState = GetWorld() ? GetWorld()->GetGameState() : nullptr;
	return GameState && !IsDead() ? FMath::Max(static_cast<float>(Surge.EndTime - GameState->GetServerWorldTimeSeconds()), 0.f) : 0.f;
}

void AWDCharacter::StartSmokeStealth(float Duration, float MoveSpeedScale)
{
	const AGameStateBase* GameState = GetWorld()->GetGameState();
	if (!GameState || Duration <= 0.f)
	{
		return;
	}
	SmokeStealth.EndTime = GameState->GetServerWorldTimeSeconds() + Duration;
	SmokeStealth.MoveSpeedScale = MoveSpeedScale;
}

bool AWDCharacter::IsSmokeStealthed() const
{
	const UWorld* World = GetWorld();
	const AGameStateBase* GameState = World ? World->GetGameState() : nullptr;
	// 끝 시각을 먼저 봐서 잠행 중이 아닐 때(대부분)는 연막을 찾지 않는다
	if (!GameState || IsDead() || GameState->GetServerWorldTimeSeconds() >= SmokeStealth.EndTime)
	{
		return false;
	}
	const UWDSmokeSubsystem* Smoke = World->GetSubsystem<UWDSmokeSubsystem>();
	return Smoke && GetPlayerState() && Smoke->FindCloud(GetActorLocation(), GetPlayerState()) != nullptr;
}

UAbilitySystemComponent* AWDCharacter::GetAbilitySystemComponent() const
{
	const AWDPlayerState* WDPlayerState = GetWDPlayerState();
	return WDPlayerState ? WDPlayerState->GetAbilitySystemComponent() : nullptr;
}

FGenericTeamId AWDCharacter::GetGenericTeamId() const
{
	const AWDPlayerState* WDPlayerState = GetWDPlayerState();
	return WDPlayerState ? WDPlayerState->GetGenericTeamId() : FGenericTeamId::NoTeam;
}

EWDPingKind AWDCharacter::GetPingKind(FGenericTeamId PingerTeam) const
{
	const FGenericTeamId Team = GetGenericTeamId();
	return IsDead() || Team == FGenericTeamId::NoTeam || Team == PingerTeam ? EWDPingKind::Location : EWDPingKind::Enemy;
}

AWDPlayerState* AWDCharacter::GetWDPlayerState() const
{
	return GetPlayerState<AWDPlayerState>();
}

UWDCharacterMovementComponent* AWDCharacter::GetWDMovement() const
{
	return CastChecked<UWDCharacterMovementComponent>(GetCharacterMovement());
}

UCameraComponent* AWDCharacter::GetFirstPersonCamera() const
{
	return FirstPersonCamera;
}

FVector AWDCharacter::GetAimDirection() const
{
	// 무언가 이 카메라로 보고 있을 때만 컨트롤 회전을 따라간다
	return IsPlayerControlled() ? FirstPersonCamera->GetForwardVector() : GetBaseAimRotation().Vector();
}

void AWDCharacter::UpdateTeamHighlight()
{
	if (GetNetMode() == NM_DedicatedServer)
	{
		return;
	}
	const AWDGameState* WDGameState = GetWorld()->GetGameState<AWDGameState>();
	const AWDPlayerState* WDPlayerState = GetPlayerState<AWDPlayerState>();
	const int32 LocalTeam = WDGameState ? WDGameState->GetLocalTeam() : INDEX_NONE;
	const int32 Team = WDPlayerState ? WDPlayerState->GetTeamIndex() : INDEX_NONE;
	const bool bEnemy = !IsDead() && LocalTeam != INDEX_NONE && Team != INDEX_NONE && Team != LocalTeam;
	// 장치 대상 표시가 적 윤곽보다 먼저(대상은 팀원이라 겹치지 않는다)
	if (bAbilityTargeted && EnemyHighlightMaterial)
	{
		if (!AbilityTargetInstance)
		{
			AbilityTargetInstance = UMaterialInstanceDynamic::Create(EnemyHighlightMaterial, this);
			AbilityTargetInstance->SetVectorParameterValue(TEXT("Color"), AbilityTargetColor);
		}
		SetBodyOverlayMaterial(AbilityTargetInstance);
		return;
	}
	UMaterialInterface* Highlight = EnemyHighlightMaterial;
	const UWDGameUserSettings* Settings = UWDGameUserSettings::Get();
	if (bEnemy && Highlight && Settings && Settings->GetEnemyColorIndex() != 0)
	{
		if (!EnemyHighlightInstance)
		{
			EnemyHighlightInstance = UMaterialInstanceDynamic::Create(EnemyHighlightMaterial, this);
		}
		EnemyHighlightInstance->SetVectorParameterValue(TEXT("Color"), Settings->GetEnemyColor());
		Highlight = EnemyHighlightInstance;
	}
	SetBodyOverlayMaterial(bEnemy ? Highlight : nullptr);
}

void AWDCharacter::SetBodyOverlayMaterial(UMaterialInterface* Material)
{
	if (AppearanceParts.IsEmpty())
	{
		GetMesh()->SetOverlayMaterial(Material);
		return;
	}
	for (UMeshComponent* Part : AppearanceParts)
	{
		Part->SetOverlayMaterial(Material);
	}
}

void AWDCharacter::HandleAgentsChanged(AWDGameState* GameState)
{
	UpdateAgentAppearance();
}

void AWDCharacter::UpdateAgentAppearance()
{
	const AWDPlayerState* WDPlayerState = GetPlayerState<AWDPlayerState>();
	// 플레이어 상태가 떨어져도(관전 · 연결 끊김) 마지막 모습을 유지한다
	if (const UWDAgentDefinition* Agent = WDPlayerState ? WDPlayerState->GetAgent() : nullptr)
	{
		ApplyAppearance(Agent);
	}
}

namespace WDAppearanceColors
{
	// Tools/Character/add_recolor_params.py가 머티리얼에 넣는 이름과 같아야 한다
	const FName SkinTone(TEXT("SkinTone"));
	const FName TopColor(TEXT("TopColor"));
	const FName BottomColor(TEXT("BottomColor"));
	const FName GearColor(TEXT("GearColor"));

	// 머티리얼마다 자기 부위 파라미터만 있어 네 색을 모두 넣어도 해당 부위만 바뀐다
	void Apply(UMeshComponent* Mesh, const FWDAgentAppearance& Appearance)
	{
		if (!Mesh)
		{
			return;
		}
		const bool bHasColors = Appearance.HasColors();
		for (int32 Index = 0; Index < Mesh->GetNumMaterials(); ++Index)
		{
			UMaterialInterface* Material = Mesh->GetMaterial(Index);
			UMaterialInstanceDynamic* Dynamic = Cast<UMaterialInstanceDynamic>(Material);
			// 색 없는 요원은 MID를 만들지 않는다. 이미 MID면(전에 색 있는 요원이었으면) 값을 되돌려야 하므로 넣는다
			if (!Dynamic)
			{
				if (!bHasColors || !Material)
				{
					continue;
				}
				Dynamic = Mesh->CreateDynamicMaterialInstance(Index, Material);
			}
			Dynamic->SetVectorParameterValue(SkinTone, Appearance.SkinTone);
			Dynamic->SetVectorParameterValue(TopColor, Appearance.TopColor);
			Dynamic->SetVectorParameterValue(BottomColor, Appearance.BottomColor);
			Dynamic->SetVectorParameterValue(GearColor, Appearance.GearColor);
		}
	}
}

void AWDCharacter::ApplyAppearance(const UWDAgentDefinition* Agent)
{
	if (GetNetMode() == NM_DedicatedServer || !Agent || Agent == AppliedAppearanceAgent)
	{
		return;
	}
	AppliedAppearanceAgent = Agent;

	for (UMeshComponent* Part : AppearanceParts)
	{
		Part->DestroyComponent();
	}
	AppearanceParts.Reset();

	USkeletalMeshComponent* Body = GetMesh();
	const FWDAgentAppearance& Appearance = Agent->Appearance;
	// 숨긴 몸은 그려지지 않아 기본값(AlwaysTickPose)으로는 뼈를 갱신하지 않고, 엔진은 부위가 그려져도 몸을 그려진 것으로 치지 않는다.
	// 그러면 부위가 기준 자세(팔 내린 자세)에 멈추므로 숨길 때는 뼈까지 항상 갱신한다
	Body->SetVisibility(Appearance.IsEmpty());
	Body->VisibilityBasedAnimTickOption = Appearance.IsEmpty()
		? GetClass()->GetDefaultObject<AWDCharacter>()->GetMesh()->VisibilityBasedAnimTickOption
		: EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
	// 1인칭 팔(피부) · 소매(셔츠)도 같은 색
	WDAppearanceColors::Apply(FirstPersonMesh, Appearance);
	WDAppearanceColors::Apply(FirstPersonSleeves, Appearance);
	if (Appearance.IsEmpty())
	{
		WDAppearanceColors::Apply(Body, Appearance);
		UpdateTeamHighlight();
		return;
	}

	const auto SetUpPart = [this, Body, &Appearance](UMeshComponent* Part)
	{
		Part->SetOwnerNoSee(Body->bOwnerNoSee);
		Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Part->RegisterComponent();
		WDAppearanceColors::Apply(Part, Appearance);
		AppearanceParts.Add(Part);
	};
	for (const TSoftObjectPtr<USkeletalMesh>& PartMesh : Appearance.BodyParts)
	{
		if (USkeletalMesh* PartAsset = PartMesh.LoadSynchronous())
		{
			USkeletalMeshComponent* Part = NewObject<USkeletalMeshComponent>(this);
			Part->SetupAttachment(Body);
			Part->SetSkeletalMeshAsset(PartAsset);
			Part->SetLeaderPoseComponent(Body);
			// 몸과 같은 포즈라 경계도 몸 것을 쓴다(부위마다 매 프레임 경계 계산을 안 함)
			Part->bUseAttachParentBound = true;
			SetUpPart(Part);
		}
	}

	const USkeletalMesh* BodyMesh = Body->GetSkeletalMeshAsset();
	// 헤드샷 판정 본(HeadBone)은 BP에서 바뀔 수 있어 모자는 머리 뼈 이름을 따로 쓴다
	static const FName HeadwearBone(TEXT("head"));
	const int32 HeadIndex = BodyMesh ? BodyMesh->GetRefSkeleton().FindBoneIndex(HeadwearBone) : INDEX_NONE;
	UStaticMesh* HeadwearMesh = Appearance.Headwear.LoadSynchronous();
	if (HeadwearMesh && HeadIndex != INDEX_NONE)
	{
		const FReferenceSkeleton& RefSkeleton = BodyMesh->GetRefSkeleton();
		// 메시 원점이 기준 자세 머리 뼈 자리이고 축은 컴포넌트 공간이라, 머리 뼈 기준으로 옮겨 붙인다
		const FTransform HeadRef = FAnimationRuntime::GetComponentSpaceTransformRefPose(RefSkeleton, HeadIndex);
		UStaticMeshComponent* Headwear = NewObject<UStaticMeshComponent>(this);
		Headwear->SetupAttachment(Body, HeadwearBone);
		Headwear->SetStaticMesh(HeadwearMesh);
		Headwear->SetRelativeTransform(FTransform(HeadRef.GetLocation()) * HeadRef.Inverse());
		SetUpPart(Headwear);
	}
	UpdateTeamHighlight();
}

void AWDCharacter::SetAbilityTargeted(bool bTargeted)
{
	if (bAbilityTargeted != bTargeted)
	{
		bAbilityTargeted = bTargeted;
		UpdateTeamHighlight();
	}
}

void AWDCharacter::HandleTeamsChanged(AWDGameState* GameState)
{
	UpdateTeamHighlight();
}

bool AWDCharacter::CanUseWeapons() const
{
	const AWDGameState* WDGameState = GetWorld() ? GetWorld()->GetGameState<AWDGameState>() : nullptr;
	return !IsDead() && !IsHeldInPlace() && !IsCasting() && !(WDGameState && WDGameState->IsBuyPhase());
}

void AWDCharacter::BeginCast(float Duration, float MoveSpeedScale)
{
	CastStartTime = GetWorld()->GetTimeSeconds();
	CastDuration = FMath::Max(Duration, UE_KINDA_SMALL_NUMBER);
	// 시전이 끝나면 저절로 풀린다. 양쪽에서 같은 이동 시간에 시작해 예측과 맞는다
	GetWDMovement()->StartSpeedBoost(MoveSpeedScale, Duration);
	OnCastChanged.Broadcast(this);
}

void AWDCharacter::EndCast()
{
	if (!IsCasting())
	{
		return;
	}
	CastDuration = 0.f;
	OnCastChanged.Broadcast(this);
}

float AWDCharacter::GetCastProgress() const
{
	return IsCasting() ? FMath::Clamp(static_cast<float>(GetWorld()->GetTimeSeconds() - CastStartTime) / CastDuration, 0.f, 1.f) : 0.f;
}

bool AWDCharacter::IsHeldInPlace() const
{
	const AWDGameState* WDGameState = GetWorld() ? GetWorld()->GetGameState<AWDGameState>() : nullptr;
	const AWDBomb* Bomb = WDGameState ? WDGameState->GetBomb() : nullptr;
	return Bomb && Bomb->GetActionCharacter() == this;
}

void AWDCharacter::SetBombAction(EWDBombAction Action)
{
	if (BombAction == Action)
	{
		return;
	}
	BombAction = Action;
	BombActionStartTime = GetWorld()->GetTimeSeconds();
	// 해체는 두 손을 폭탄에 대므로 든 무기를 숨기고, 설치는 든 폭탄을 놓을 자리에 내려놓는다(AWDBombWeapon).
	// 동작 중 무기를 바꿔도 맞게 모든 무기에 건다
	for (AWDWeapon* Weapon : Equipment->GetWeapons())
	{
		if (Weapon)
		{
			Weapon->HandleBombActionChanged(Action);
		}
	}
}

FVector AWDCharacter::GetBombActionTarget() const
{
	const AWDGameState* WDGameState = GetWorld()->GetGameState<AWDGameState>();
	const AWDBomb* Bomb = WDGameState ? WDGameState->GetBomb() : nullptr;
	if (Bomb && BombAction == EWDBombAction::Defuse)
	{
		return Bomb->GetActorLocation();
	}
	const float Forward = Bomb ? Bomb->PlantForward : 45.f;
	return GetActorLocation() + FRotator(0.f, GetActorRotation().Yaw, 0.f).Vector() * Forward
		- FVector(0.f, 0.f, GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
}

float AWDCharacter::GetBombActionElapsed() const
{
	return BombAction == EWDBombAction::None ? 0.f : static_cast<float>(GetWorld()->GetTimeSeconds() - BombActionStartTime);
}

bool AWDCharacter::IsAiming() const
{
	const AWDWeapon* Weapon = Equipment->GetCurrentWeapon();
	// 볼트 액션은 노리쇠를 당기는 동안 눈을 떼고(스코프가 풀림) 끝나면 버튼을 누르고 있던 대로 다시 조준한다
	return bWantsToAim && CanUseWeapons() && (!Weapon || (Weapon->bCanAim && !Weapon->IsCyclingBolt(GetWorld()->GetTimeSeconds())));
}

void AWDCharacter::SetAiming(bool bNewAiming)
{
	if (bWantsToAim == bNewAiming)
	{
		return;
	}

	bWantsToAim = bNewAiming;
	if (!HasAuthority())
	{
		ServerSetAiming(bNewAiming);
	}
	if (bNewAiming && AimSound && IsLocallyControlled() && IsPlayerControlled())
	{
		UGameplayStatics::PlaySound2D(this, AimSound);
	}
}

void AWDCharacter::ServerSetAiming_Implementation(bool bNewAiming)
{
	bWantsToAim = bNewAiming;
}

void AWDCharacter::OnStartCrouch(float HalfHeightAdjust, float ScaledHalfHeightAdjust)
{
	Super::OnStartCrouch(HalfHeightAdjust, ScaledHalfHeightAdjust);
	AbsorbCrouchStep(-ScaledHalfHeightAdjust);
}

void AWDCharacter::OnEndCrouch(float HalfHeightAdjust, float ScaledHalfHeightAdjust)
{
	Super::OnEndCrouch(HalfHeightAdjust, ScaledHalfHeightAdjust);
	AbsorbCrouchStep(ScaledHalfHeightAdjust);
}

FVector AWDCharacter::FindDropSpot(bool bInFront) const
{
	constexpr float DropDistance = 120.f;
	constexpr float WallGap = 30.f;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(WDDropSpot), false, this);
	FVector Spot = GetActorLocation();
	if (bInFront)
	{
		const FVector Ahead = FVector(GetActorForwardVector().X, GetActorForwardVector().Y, 0.f).GetSafeNormal() * DropDistance;
		FHitResult Wall;
		Spot = GetWorld()->LineTraceSingleByChannel(Wall, Spot, Spot + Ahead, ECC_Visibility, Params)
			? Wall.Location - Ahead.GetSafeNormal() * WallGap : Spot + Ahead;
	}
	FHitResult Ground;
	if (GetWorld()->LineTraceSingleByChannel(Ground, Spot, Spot - FVector(0.f, 0.f, 10000.f), ECC_Visibility, Params))
	{
		return Ground.ImpactPoint;
	}
	return Spot;
}

void AWDCharacter::Landed(const FHitResult& Hit)
{
	Super::Landed(Hit);

	// 여기서는 아직 낙하 속도다. 이동이 이후에 걷기로 바꾼다
	const float FallSpeed = -GetVelocity().Z;
	const float Damage = (FallSpeed - FallDamageMinSpeed) * FallDamagePerSpeed;
	UAbilitySystemComponent* AbilitySystem = GetAbilitySystemComponent();
	if (!HasAuthority() || Damage <= 0.f || IsDead() || !AbilitySystem)
	{
		return;
	}

	// 자해: 킬러가 없어 치명적 낙하는 자살로 센다
	FGameplayEffectContextHandle Context = AbilitySystem->MakeEffectContext();
	Context.AddInstigator(this, this);
	FGameplayEffectSpecHandle Spec = AbilitySystem->MakeOutgoingSpec(UWDGameplayEffect_Damage::StaticClass(), 1.f, Context);
	Spec.Data->SetSetByCallerMagnitude(UWDGameplayEffect_Damage::DamageDataName, Damage);
	AbilitySystem->ApplyGameplayEffectSpecToSelf(*Spec.Data);

	UE_LOGF(LogMultiFPS, Log, "%ls fell at %.0f cm/s for %.0f", *GetName(), FallSpeed, Damage);
}

void AWDCharacter::AbsorbCrouchStep(float CapsuleStep)
{
	// 지상에서는 캡슐이 발 위치를 유지하므로 중심이 움직이고, 공중에서는 제자리에서 크기가 바뀐다.
	// 시뮬레이션 프록시는 서버에서 위치를 받고 아무도 그 카메라로 보지 않는다.
	if (GetLocalRole() == ROLE_SimulatedProxy || !GetCharacterMovement()->bCrouchMaintainsBaseLocation)
	{
		return;
	}

	CrouchCameraOffset -= CapsuleStep;
	UpdateCameraOffset(0.f);
}

void AWDCharacter::UpdateCameraOffset(float DeltaSeconds)
{
	CrouchCameraOffset = FMath::FInterpTo(CrouchCameraOffset, 0.f, DeltaSeconds, CrouchCameraSpeed);
	if (FMath::IsNearlyZero(CrouchCameraOffset, 0.1f))
	{
		CrouchCameraOffset = 0.f;
	}
	FirstPersonCamera->SetRelativeLocation(CameraBaseLocation + FVector(0.f, 0.f, CrouchCameraOffset));
}

void AWDCharacter::InitAbilitySystem()
{
	AWDPlayerState* WDPlayerState = GetPlayerState<AWDPlayerState>();
	if (!WDPlayerState)
	{
		return;
	}

	UAbilitySystemComponent* AbilitySystemComponent = WDPlayerState->GetAbilitySystemComponent();
	AbilitySystemComponent->InitAbilityActorInfo(WDPlayerState, this);

	if (HasAuthority() && !IsDead())
	{
		BindHealthSet(WDPlayerState->GetAttributeSet());
	}
	if (!IsDead())
	{
		HealCue->Bind(*AbilitySystemComponent);
	}

	UE_LOGF(LogMultiFPS, Log, "[%ls] Ability system initialized for %ls (team %d)",
		HasAuthority() ? TEXT("Server") : TEXT("Client"), *WDPlayerState->GetPlayerName(), WDPlayerState->GetTeamIndex());
}

void AWDCharacter::GrantDefaultAbilities()
{
	UAbilitySystemComponent* AbilitySystem = GetAbilitySystemComponent();
	if (!HasAuthority() || !AbilitySystem)
	{
		return;
	}

	for (const TSubclassOf<UGameplayAbility>& AbilityClass : DefaultAbilities)
	{
		if (AbilityClass && !AbilitySystem->FindAbilitySpecFromClass(AbilityClass))
		{
			AbilitySystem->GiveAbility(FGameplayAbilitySpec(AbilityClass, 1, INDEX_NONE, this));
		}
	}
}

void AWDCharacter::BindHealthSet(UWDAttributeSet* HealthSet)
{
	UnbindHealthSet();

	if (HealthSet)
	{
		HealthSet->OnOutOfHealth.AddUObject(this, &ThisClass::HandleOutOfHealth);
		HealthSet->OnDamaged.AddUObject(this, &ThisClass::HandleDamaged);
		HealthSet->OnDamageReceived.AddUObject(this, &ThisClass::HandleDamageReceived);
		BoundHealthSet = HealthSet;
	}
}

void AWDCharacter::UnbindHealthSet()
{
	if (UWDAttributeSet* HealthSet = BoundHealthSet.Get())
	{
		HealthSet->OnOutOfHealth.RemoveAll(this);
		HealthSet->OnDamaged.RemoveAll(this);
		HealthSet->OnDamageReceived.RemoveAll(this);
	}
	BoundHealthSet.Reset();
}

void AWDCharacter::HandleDamaged(AActor* DamageInstigator, AActor* DamageCauser, float Damage)
{
	if (IsDead())
	{
		return;
	}

	const AWDPlayerState* VictimState = GetWDPlayerState();
	if (AWDPlayerController* VictimController = VictimState ? Cast<AWDPlayerController>(VictimState->GetPlayerController()) : nullptr)
	{
		VictimController->ClientReceivedDamage(DamageCauser ? DamageCauser->GetActorLocation() : GetActorLocation(), Damage);
	}

	// 죽지 않을 만큼 맞으면 신음(죽으면 사망 대사가 대신)
	const UWDAttributeSet* Vitals = VictimState ? VictimState->GetAttributeSet() : nullptr;
	if (HasAuthority() && Vitals && Vitals->GetHealth() > 0.f)
	{
		VictimState->GetVoice()->HandleHurt(Damage);
	}

	AWDPlayerState* AttackerState = Cast<AWDPlayerState>(DamageInstigator);
	if (HasAuthority() && AttackerState && AttackerState != VictimState)
	{
		FWDAttackerDamage* Record = Attackers.FindByPredicate([AttackerState](const FWDAttackerDamage& Entry) { return Entry.Player == AttackerState; });
		if (!Record)
		{
			Record = &Attackers.Add_GetRef({ AttackerState, 0.f });
		}
		Record->Damage += Damage;
		if (!VictimState || AttackerState->GetGenericTeamId() != VictimState->GetGenericTeamId())
		{
			AttackerState->AddDamageDealt(Damage);
		}
	}

	// 피해를 준 사람을 봇에게 알린다(공격자 폰 기준)
	APawn* AttackerPawn = AttackerState ? AttackerState->GetPawn() : nullptr;
	if (HasAuthority() && AttackerPawn && AttackerState != VictimState)
	{
		APawn* VictimPawn = VictimState && VictimState->GetPawn() ? VictimState->GetPawn() : this;
		UAISense_Damage::ReportDamageEvent(this, VictimPawn, AttackerPawn, Damage, AttackerPawn->GetActorLocation(), GetActorLocation());
	}
}

void AWDCharacter::HandleDamageReceived(const FGameplayEffectContextHandle& Context, float Damage)
{
	// 치명타가 사망보다 먼저 기록되도록 OnOutOfHealth보다 먼저 방송한다
	const FHitResult* Hit = Context.GetHitResult();
	bLastHitHeadshot = Hit && IsHeadBone(Hit->BoneName);

	// 히트 마커는 머리 판정이 필요해 OnDamaged가 아니라 여기서 보낸다. 자해에는 없다
	const AWDPlayerState* VictimState = GetWDPlayerState();
	const AWDPlayerState* AttackerState = Cast<AWDPlayerState>(Context.GetOriginalInstigator());
	AWDPlayerController* AttackerController = AttackerState ? Cast<AWDPlayerController>(AttackerState->GetPlayerController()) : nullptr;
	if (!IsDead() && AttackerController && AttackerState != VictimState)
	{
		const UWDAttributeSet* HealthSet = BoundHealthSet.Get();
		AttackerController->ClientConfirmedHit(HealthSet && HealthSet->GetHealth() <= 0.f, bLastHitHeadshot);
	}
}

void AWDCharacter::HandleOutOfHealth(AActor* DamageInstigator, AActor* DamageCauser)
{
	Die(DamageInstigator, DamageCauser);
}

void AWDCharacter::Die(AActor* DamageInstigator, AActor* DamageCauser)
{
	if (IsDead())
	{
		return;
	}

	// PlayerState의 어빌리티 시스템은 이 폰보다 오래 살아 다음 폰이 다시 묶는다
	UnbindHealthSet();
	if (UAbilitySystemComponent* AbilitySystem = GetAbilitySystemComponent())
	{
		AbilitySystem->CancelAllAbilities();
		// 시스템은 다음 병사에게 이어지므로 시체가 회복되거나 새 병사가 이어서 회복되지 않게 한다
		AbilitySystem->RemoveActiveEffectsWithGrantedTags(FGameplayTagContainer(WDGameplayTags::State_Healing));
	}

	FVector FallDirection = DamageCauser ? (GetActorLocation() - DamageCauser->GetActorLocation()).GetSafeNormal2D() : FVector::ZeroVector;
	if (FallDirection.IsNearlyZero())
	{
		FallDirection = -GetActorForwardVector();
	}

	DeathState.bIsDead = true;
	DeathState.FallDirection = FallDirection;
	ApplyDeath();
	OnDied.Broadcast(this);
	ForceNetUpdate();
	if (AWDPlayerState* DeadState = GetWDPlayerState(); DeadState && DeadState->GetVoice())
	{
		DeadState->GetVoice()->HandleDied();
	}

	if (AWDGameMode* GameMode = GetWorld()->GetAuthGameMode<AWDGameMode>())
	{
		GameMode->CharacterDied(this, DamageInstigator, DamageCauser);
	}
}

void AWDCharacter::OnRep_DeathState()
{
	if (DeathState.bIsDead)
	{
		ApplyDeath();
		OnDied.Broadcast(this);
	}
}

void AWDCharacter::ApplyDeath()
{
	bWantsToFire = false;
	bWantsToAim = false;
	// 어빌리티 시스템은 다음 병사로 이어진다: 시체가 그 회복 연출을 따라가지 않게
	HealCue->Unbind();

	UCharacterMovementComponent* Movement = GetCharacterMovement();
	Movement->StopMovementImmediately();
	Movement->DisableMovement();
	Movement->SetComponentTickEnabled(false);
	GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	bUseControllerRotationYaw = false;

	if (AWDWeapon* Weapon = Equipment->GetCurrentWeapon())
	{
		Weapon->SetEquipped(false);
	}
	FirstPersonMesh->SetVisibility(false, true);
	UpdateTeamHighlight();

	// 막 죽은 몸만. 이미 쓰러져 있던 몸이 나중에 보이게 되면(복제로 새로 생김) 소리를 내지 않는다
	if (DeathSound && GetNetMode() != NM_DedicatedServer && GetGameTimeSinceCreation() > 0.5f)
	{
		UGameplayStatics::PlaySoundAtLocation(this, DeathSound, GetActorLocation());
	}

	if (IsLocallyControlled() && IsPlayerControlled())
	{
		FirstPersonCamera->Deactivate();
		DeathCamera->Activate();
		// 사망 카메라 팔은 컨트롤 회전을 따른다: 킬러 쪽을 내려다보게 돌려 쓰러진 몸과 킬러가 함께 보이게.
		// 넘어가는 동안의 부드러움은 AWDPlayerCameraManager가 맡는다
		if (AController* OwnController = GetController(); OwnController && !DeathState.FallDirection.IsNearlyZero())
		{
			OwnController->SetControlRotation(FRotator(-DeathViewPitch, (-DeathState.FallDirection).Rotation().Yaw, 0.f));
		}
	}

	// 메시에 피직스 에셋이 있으면 래그돌로 만든다
	USkeletalMeshComponent* Body = GetMesh();
	if (!Body->GetSkeletalMeshAsset() || !Body->GetPhysicsAsset())
	{
		return;
	}

	// 이제 3인칭 시점이므로 소유자도 자기 몸을 본다
	Body->SetOwnerNoSee(false);
	for (UMeshComponent* Part : AppearanceParts)
	{
		Part->SetOwnerNoSee(false);
	}
	Body->SetCollisionProfileName(TEXT("Ragdoll"));
	// 총알이 몸을 통과하고, 사망 카메라가 자기 몸 앞으로 튀지 않게 한다
	Body->SetCollisionResponseToChannel(WD_TRACE_CHANNEL_WEAPON, ECR_Ignore);
	Body->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
	// 무릎 꿇은 자세(폭탄 설치 · 해체)처럼 다리가 바닥에 묻힌 채 래그돌이 되면 엔진이 무제한 속도로 밀어내 몸이 하늘로 튄다
	for (FBodyInstance* Part : Body->Bodies)
	{
		if (Part)
		{
			Part->SetMaxDepenetrationVelocity(RagdollMaxDepenetration);
		}
	}
	Body->SetSimulatePhysics(true);

	// 몸은 킬러 반대쪽, 곧 사망 카메라 쪽으로 쓰러진다: 팔을 서 있던 캡슐 대신 래그돌 골반에 붙여야 몸이 화면 가운데에 남는다.
	// 래그돌 떨림은 팔의 카메라 지연이 거른다
	if (DeathCamera->IsActive() && Body->DoesSocketExist(DeathCameraBone))
	{
		DeathCameraArm->AttachToComponent(Body, FAttachmentTransformRules::SnapToTargetNotIncludingScale, DeathCameraBone);
		DeathCameraArm->bEnableCameraLag = true;
	}

	Body->AddImpulseToAllBodiesBelow(DeathState.FallDirection * DeathImpulse, NAME_None, true);
}

AWDCharacter* AWDCharacter::SpawnPuppet(UWorld& World, TSubclassOf<AWDCharacter> PuppetClass, const FTransform& Transform)
{
	if (!PuppetClass)
	{
		return nullptr;
	}
	// 복제하지 않아 호스트에서 세워도 손님에게 안 가고, AI도 붙이지 않는다.
	// 주인이 없어야 뷰 타깃 쪽의 "주인은 안 보기"에 걸려 무기만 보이는 일이 없다
	AWDCharacter* Puppet = World.SpawnActorDeferred<AWDCharacter>(PuppetClass, Transform, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (!Puppet)
	{
		return nullptr;
	}
	Puppet->SetReplicates(false);
	Puppet->AutoPossessAI = EAutoPossessAI::Disabled;
	Puppet->FinishSpawning(Transform);

	// 바닥이 없어도 떨어지지 않고 옆 몸과 밀치지 않게. 이동 틱을 끄면 부른 쪽이 넣은 Velocity가 남아 걷는 동작이 나온다
	UCharacterMovementComponent* Movement = Puppet->GetCharacterMovement();
	Movement->DisableMovement();
	Movement->SetComponentTickEnabled(false);
	Puppet->SetActorEnableCollision(false);
	Puppet->GetFirstPersonRig()->SetVisibility(false, true);
	Puppet->GetMesh()->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
	return Puppet;
}

void AWDCharacter::KillPuppet(const FVector& FallDirection)
{
	if (IsDead() || GetIsReplicated())
	{
		return;
	}
	DeathState.bIsDead = true;
	DeathState.FallDirection = FallDirection;
	ApplyDeath();
}

void AWDCharacter::SetPuppetFirstPerson(bool bFirstPerson)
{
	if (GetIsReplicated())
	{
		return;
	}
	bPuppetFirstPerson = bFirstPerson;
	GetFirstPersonRig()->SetVisibility(bFirstPerson, true);
	// 팔은 기본이 "그려질 때만 포즈"라 처음 한 번 포즈가 안 잡히면 계속 안 잡힌다
	FirstPersonMesh->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
	// 조준 확대 · 꺼내기 · 발사 동작. 보통은 로컬 플레이어만 켠다(NotifyControllerChanged)
	FirstPersonAnim->SetComponentTickEnabled(bFirstPerson);
}

void AWDCharacter::SetPuppetActions(bool bAiming, bool bReloading)
{
	if (GetIsReplicated())
	{
		return;
	}
	bWantsToAim = bAiming;
	if (bReloading && !bPuppetReloading)
	{
		if (AWDWeapon* Weapon = Equipment->GetCurrentWeapon())
		{
			Weapon->PlayReloadEffects();
		}
	}
	bPuppetReloading = bReloading;
}

void AWDCharacter::TryFire()
{
	UAbilitySystemComponent* AbilitySystem = GetAbilitySystemComponent();
	const AWDWeapon* Weapon = Equipment->GetCurrentWeapon();
	if (AbilitySystem && Weapon && Weapon->FireAbility)
	{
		AbilitySystem->TryActivateAbilityByClass(Weapon->FireAbility);
	}
}

UWDCharacterInputConfig* AWDCharacter::LoadInputConfig()
{
	if (!LoadedInputConfig)
	{
		LoadedInputConfig = WDInput::LoadConfig(InputConfig, GetDefault<UWDInputSettings>()->CharacterInput, *this);
	}
	return LoadedInputConfig;
}

void AWDCharacter::Input_Move(const FInputActionValue& Value)
{
	if (IsDead())
	{
		return;
	}

	const FVector2D Axis = Value.Get<FVector2D>();
	AddMovementInput(GetActorForwardVector(), Axis.Y);
	AddMovementInput(GetActorRightVector(), Axis.X);
}

void AWDCharacter::Input_Look(const FInputActionValue& Value)
{
	FVector2D Axis = Value.Get<FVector2D>();
	if (const UWDGameUserSettings* Settings = UWDGameUserSettings::Get())
	{
		Axis = Settings->ScaleLookInput(Axis, IsAiming());
	}
	// 확대한 만큼 화면 위 움직임이 커지므로 같은 손 움직임이 같은 화면 거리가 되게 나눈다
	const AWDWeapon* Weapon = FirstPersonAnim->IsScoped() ? Equipment->GetCurrentWeapon() : nullptr;
	if (Weapon && Weapon->HasScope())
	{
		Axis /= Weapon->ScopeZoom;
	}
	AddControllerYawInput(Axis.X);
	AddControllerPitchInput(Axis.Y);
}

void AWDCharacter::Input_Jump()
{
	if (IsDead())
	{
		return;
	}

	// 웅크린 상태에서 점프하면 먼저 일어선다
	if (bIsCrouched)
	{
		UnCrouch();
		return;
	}
	Jump();
}

void AWDCharacter::Input_StopJumping()
{
	StopJumping();
}

void AWDCharacter::Input_StartWalk()
{
	bWalkHeld = true;
	UpdateSlowWalk();
}

void AWDCharacter::Input_StopWalk()
{
	bWalkHeld = false;
	UpdateSlowWalk();
}

void AWDCharacter::UpdateSlowWalk()
{
	// 느린 걷기는 이동 컴포넌트가 예측 · 복제하므로 스코프 감속도 같은 플래그로 준다
	GetWDMovement()->SetWantsToSlowWalk(bWalkHeld || FirstPersonAnim->IsScoped());
}

void AWDCharacter::Input_StartCrouch()
{
	if (!IsDead())
	{
		Crouch();
	}
}

void AWDCharacter::Input_StopCrouch()
{
	UnCrouch();
}

void AWDCharacter::StartFiring()
{
	if (!CanUseWeapons())
	{
		return;
	}

	bWantsToFire = true;

	// 탄창이 비면 재장전한다
	const AWDWeapon* Weapon = Equipment->GetCurrentWeapon();
	if (Weapon && Weapon->bUsesAmmo && Weapon->GetAmmo() <= 0)
	{
		Weapon->PlayDryFire();
		Reload();
		return;
	}
	TryFire();
}

void AWDCharacter::StopFiring()
{
	bWantsToFire = false;
}

void AWDCharacter::Reload()
{
	if (UAbilitySystemComponent* AbilitySystem = GetAbilitySystemComponent())
	{
		AbilitySystem->TryActivateAbilityByClass(UWDGameplayAbility_Reload::StaticClass());
	}
}

void AWDCharacter::Input_StartFire()
{
	AWDPlayerController* PlayerController = Cast<AWDPlayerController>(GetController());
	// 사망: 다음 팀원을 관전한다
	if (IsDead())
	{
		if (PlayerController)
		{
			PlayerController->CycleSpectate(1);
		}
		return;
	}
	// 든 폭탄은 방아쇠를 누르고 있으면 설치된다
	if (IsHoldingBomb())
	{
		if (PlayerController)
		{
			bPlantingFromTrigger = true;
			PlayerController->ServerStartBombAction(true);
		}
		return;
	}
	StartFiring();
}

void AWDCharacter::Input_StopFire()
{
	if (bPlantingFromTrigger)
	{
		bPlantingFromTrigger = false;
		if (AWDPlayerController* PlayerController = Cast<AWDPlayerController>(GetController()))
		{
			PlayerController->ServerStopBombAction();
		}
	}
	StopFiring();
}

bool AWDCharacter::UseDeviceAtOnce(const AWDDeviceWeapon& Device)
{
	UAbilitySystemComponent* AbilitySystem = GetAbilitySystemComponent();
	if (!AbilitySystem || !Device.bUseAtOnce || !CanUseWeapons())
	{
		return false;
	}
	// 장치 고유 어빌리티. 서버가 주고 복제된다
	for (const FGameplayAbilitySpec& Spec : AbilitySystem->GetActivatableAbilities())
	{
		if (Spec.SourceObject == &Device)
		{
			return AbilitySystem->TryActivateAbility(Spec.Handle);
		}
	}
	return false;
}

bool AWDCharacter::IsHoldingBomb() const
{
	const AWDWeapon* Weapon = Equipment->GetCurrentWeapon();
	return Weapon && Weapon->Slot == EWDWeaponSlot::Bomb;
}

void AWDCharacter::Input_Reload()
{
	Reload();
}

void AWDCharacter::Input_Inspect()
{
	if (FirstPersonAnim && CanUseWeapons())
	{
		FirstPersonAnim->PlayInspect();
	}
}

void AWDCharacter::Input_CycleWeapon(const FInputActionValue& Value)
{
	if (!CanUseWeapons())
	{
		return;
	}

	// 휠 업은 이전 슬롯 선택(대부분의 슈터와 같다)
	Equipment->CycleWeapon(Value.Get<float>() > 0.f ? -1 : 1);
}

void AWDCharacter::Input_StartAim()
{
	// 사망: 이전 팀원을 관전한다
	if (AWDPlayerController* DeadPlayer = IsDead() ? Cast<AWDPlayerController>(GetController()) : nullptr)
	{
		DeadPlayer->CycleSpectate(-1);
		return;
	}
	if (!CanUseWeapons())
	{
		return;
	}
	// 능력은 우클릭이 보조 사용이다
	if (AWDWeapon* Weapon = Equipment->GetCurrentWeapon(); Weapon && Weapon->HandleAltInput(*this))
	{
		return;
	}
	SetAiming(true);
}

void AWDCharacter::Input_StopAim()
{
	SetAiming(false);
}

UAISense_Sight::EVisibilityResult AWDCharacter::CanBeSeenFrom(const FCanBeSeenFromContext& Context, FVector& OutSeenLocation,
	int32& OutNumberOfLoSChecksPerformed, int32& OutNumberOfAsyncLosCheckRequested, float& OutSightStrength,
	int32* UserData, const FOnPendingVisibilityQueryProcessedDelegate* Delegate)
{
	OutNumberOfLoSChecksPerformed = 0;
	OutNumberOfAsyncLosCheckRequested = 0;
	OutSightStrength = 0.f;

	const FVector TargetLocation = GetActorLocation();
	const UWDSmokeSubsystem* Smoke = GetWorld()->GetSubsystem<UWDSmokeSubsystem>();
	if (Smoke && Smoke->BlocksSight(Context.ObserverLocation, TargetLocation))
	{
		return UAISense_Sight::EVisibilityResult::NotVisible;
	}

	// 엔진 기본 판정: 이 캐릭터 외의 것이 가로막지 않으면 보인다
	FHitResult Hit;
	const bool bHit = GetWorld()->LineTraceSingleByChannel(Hit, Context.ObserverLocation, TargetLocation,
		GetDefault<UAISystem>()->DefaultSightCollisionChannel, FCollisionQueryParams(SCENE_QUERY_STAT(WDSightTarget), true, Context.IgnoreActor));
	OutNumberOfLoSChecksPerformed = 1;
	if (bHit && !(Hit.GetActor() && Hit.GetActor()->IsOwnedBy(this)))
	{
		return UAISense_Sight::EVisibilityResult::NotVisible;
	}
	OutSeenLocation = TargetLocation;
	OutSightStrength = 1.f;
	return UAISense_Sight::EVisibilityResult::Visible;
}

void AWDCharacter::Blind(float Duration, float Strength, const FVector& Origin)
{
	UAbilitySystemComponent* AbilitySystem = GetAbilitySystemComponent();
	if (!HasAuthority() || !AbilitySystem || Duration <= 0.f)
	{
		return;
	}

	FGameplayEffectSpecHandle Spec = AbilitySystem->MakeOutgoingSpec(UWDGameplayEffect_Blinded::StaticClass(), 1.f, AbilitySystem->MakeEffectContext());
	Spec.Data->SetSetByCallerMagnitude(UWDGameplayEffect_Blinded::DurationDataName, Duration);
	AbilitySystem->ApplyGameplayEffectSpecToSelf(*Spec.Data);
	UE_LOGF(LogMultiFPS, Log, "%ls blinded for %.1f s", *GetName(), Duration);

	if (AWDPlayerController* PlayerController = Cast<AWDPlayerController>(GetController()))
	{
		PlayerController->ClientFlashed(Duration, Strength, Origin);
	}
}

bool AWDCharacter::IsBlinded() const
{
	const UAbilitySystemComponent* AbilitySystem = GetAbilitySystemComponent();
	return AbilitySystem && AbilitySystem->HasMatchingGameplayTag(WDGameplayTags::State_Blinded);
}
