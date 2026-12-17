// Copyright Epic Games, Inc. All Rights Reserved.

#include "Game/WDHighlightReplay.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Character/WDCharacter.h"
#include "Components/CapsuleComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Weapon/WDEquipmentComponent.h"
#include "Weapon/WDShotEffects.h"
#include "Weapon/WDWeapon.h"
#include "Weapon/WDWeaponPickup.h"

namespace WDHighlightReplay
{
	/** 캡슐 가운데에서 눈까지(cm): 서 있을 때 · 웅크렸을 때. */
	constexpr float EyeRise = 70.f;
	constexpr float CrouchEyeRise = 25.f;
	/** 카메라가 너무 위 · 아래를 보지 않게. */
	constexpr float MaxCameraPitch = 50.f;
	constexpr float CameraProbeRadius = 12.f;
	/** 카메라 자리까지 이 비율도 못 가면 반대 어깨를 본다. 반대쪽이 이만큼 더 트여야 넘긴다. */
	constexpr float SwitchSideBelow = 0.75f;
	constexpr float SwitchSideMargin = 0.2f;
	constexpr float FadeInTime = 0.5f;
	/** 1인칭 주인공이 쓰러질 때 카메라가 뒤 · 위로 빠지는 거리(cm). */
	constexpr float DeathPullBack = 160.f;
	constexpr float DeathRise = 70.f;
	constexpr float CrouchCameraSpeed = 10.f;
}

AWDHighlightReplay::AWDHighlightReplay()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;
	SetReplicates(false);
}

bool AWDHighlightReplay::Play(const FWDHighlightClip& InClip, TSubclassOf<AWDCharacter> PuppetClass, APlayerController* InViewer)
{
	UWorld* World = GetWorld();
	if (!InClip.IsValid() || !PuppetClass || !InViewer)
	{
		return false;
	}
	Viewer = InViewer;
	Clip = InClip;
	PuppetHalfHeight = PuppetClass->GetDefaultObject<AWDCharacter>()->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();

	HideWorld();
	Puppets.SetNum(Clip.Tracks.Num());
	PuppetWeapons.Init(FWDHighlightClip::NoWeapon, Clip.Tracks.Num());
	for (int32 Index = 0; Index < Clip.Tracks.Num(); ++Index)
	{
		const FWDHighlightTrack& Track = Clip.Tracks[Index];
		if (Track.Frames.IsEmpty())
		{
			continue;
		}
		const FWDHighlightFrame& First = Track.Frames[0];
		const FTransform Transform(FRotator(0.f, FRotator::DecompressAxisFromShort(First.Yaw), 0.f), First.Feet + FVector(0.f, 0.f, PuppetHalfHeight));
		AWDCharacter* Puppet = AWDCharacter::SpawnPuppet(*World, PuppetClass, Transform);
		if (!Puppet)
		{
			continue;
		}
		Puppet->ApplyAppearance(Track.Agent);
		if (bFirstPerson && Index == 0)
		{
			Puppet->SetPuppetFirstPerson(true);
		}
		// 모형 틱(1인칭 카메라 높이를 되돌림) 뒤에 자세 · 카메라를 맞춘다
		AddTickPrerequisiteActor(Puppet);
		Puppets[Index] = Puppet;
		SetPuppetWeapon(Index, First.Weapon);
	}
	if (!Puppets[0])
	{
		return false;
	}

	FActorSpawnParameters Params;
	Params.ObjectFlags |= RF_Transient;
	Camera = World->SpawnActor<ACameraActor>(Params);
	if (!Camera)
	{
		return false;
	}
	if (UCameraComponent* View = Camera->GetCameraComponent())
	{
		View->SetFieldOfView(CameraFOV);
		View->SetConstraintAspectRatio(false);
	}

	FirstPersonCameraBase = Puppets[0]->GetFirstPersonCamera()->GetRelativeLocation();
	bViewingSubject = bFirstPerson;
	ClipTime = 0.f;
	PlayEvents(0.f);
	Pose(Clip.GetPlayRate(0.f));
	UpdateCamera(0.f, true);
	InViewer->SetViewTarget(bViewingSubject ? static_cast<AActor*>(Puppets[0]) : static_cast<AActor*>(Camera));
	if (APlayerCameraManager* CameraManager = InViewer->PlayerCameraManager)
	{
		CameraManager->StartCameraFade(1.f, 0.f, WDHighlightReplay::FadeInTime, FLinearColor::Black, false, false);
	}
	SetActorTickEnabled(true);
	return true;
}

void AWDHighlightReplay::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	RestoreWorld();
	for (AWDCharacter* Puppet : Puppets)
	{
		if (Puppet)
		{
			Puppet->Destroy();
		}
	}
	Puppets.Reset();
	if (Camera)
	{
		Camera->Destroy();
		Camera = nullptr;
	}
	Super::EndPlay(EndPlayReason);
}

void AWDHighlightReplay::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (bFinished)
	{
		return;
	}
	const float Rate = Clip.GetPlayRate(ClipTime);
	ClipTime = FMath::Min(ClipTime + DeltaSeconds * Rate, Clip.Duration);
	PlayEvents(ClipTime);
	Pose(Rate);
	UpdateCamera(DeltaSeconds, false);
	if (ClipTime >= Clip.Duration)
	{
		Finish();
	}
}

void AWDHighlightReplay::Finish()
{
	bFinished = true;
	SetActorTickEnabled(false);
	OnFinished.Broadcast();
}

void AWDHighlightReplay::HideWorld()
{
	// 액터를 숨기면(bHidden) 호스트에서 손님에게 복제되므로 이 화면의 컴포넌트만 숨긴다
	auto HideActor = [this](const AActor* Actor)
	{
		Actor->ForEachComponent<UPrimitiveComponent>(false, [this](UPrimitiveComponent* Component)
		{
			if (!Component->bHiddenInGame)
			{
				Component->SetHiddenInGame(true);
				HiddenComponents.Add(Component);
			}
		});
	};
	TArray<AActor*> Attached;
	for (TActorIterator<AWDCharacter> It(GetWorld()); It; ++It)
	{
		// 복제 안 하는 몸은 모형(결과 무대 · 이 재생)
		if (!It->GetIsReplicated())
		{
			continue;
		}
		HideActor(*It);
		Attached.Reset();
		It->GetAttachedActors(Attached, true, true);
		for (const AActor* Child : Attached)
		{
			HideActor(Child);
		}
	}
	for (TActorIterator<AWDWeaponPickup> It(GetWorld()); It; ++It)
	{
		HideActor(*It);
	}
}

void AWDHighlightReplay::RestoreWorld()
{
	for (const TWeakObjectPtr<UPrimitiveComponent>& Component : HiddenComponents)
	{
		if (UPrimitiveComponent* Shown = Component.Get())
		{
			Shown->SetHiddenInGame(false);
		}
	}
	HiddenComponents.Reset();
}

void AWDHighlightReplay::Pose(float Rate)
{
	const float Position = ClipTime / Clip.SampleInterval;
	for (int32 Index = 0; Index < Puppets.Num(); ++Index)
	{
		AWDCharacter* Puppet = Puppets[Index];
		const TArray<FWDHighlightFrame>& Frames = Clip.Tracks[Index].Frames;
		if (!Puppet || Puppet->IsDead() || Frames.IsEmpty())
		{
			continue;
		}
		// 표본이 끝났으면(장면 안에서 죽음) 쓰러뜨릴 때까지 마지막 자세
		const int32 Last = Frames.Num() - 1;
		const int32 From = FMath::Clamp(FMath::FloorToInt32(Position), 0, Last);
		const int32 To = FMath::Min(From + 1, Last);
		const float Alpha = From == To ? 0.f : FMath::Clamp(Position - From, 0.f, 1.f);
		const FWDHighlightFrame& A = Frames[From];
		const FWDHighlightFrame& B = Frames[To];

		const float YawA = FRotator::DecompressAxisFromShort(A.Yaw);
		const float Yaw = YawA + FMath::FindDeltaAngleDegrees(YawA, FRotator::DecompressAxisFromShort(B.Yaw)) * Alpha;
		const float PitchA = FRotator::NormalizeAxis(FRotator::DecompressAxisFromShort(A.Pitch));
		const float Pitch = PitchA + FMath::FindDeltaAngleDegrees(PitchA, FRotator::NormalizeAxis(FRotator::DecompressAxisFromShort(B.Pitch))) * Alpha;
		const FVector Feet = FMath::Lerp(FVector(A.Feet), FVector(B.Feet), Alpha);
		Puppet->SetActorLocationAndRotation(Feet + FVector(0.f, 0.f, PuppetHalfHeight), FRotator(0.f, Yaw, 0.f));
		Puppet->SetRemoteViewPitch(Pitch);
		Puppet->bIsCrouched = (A.Flags & WDHighlightFlags::Crouched) != 0;
		// 다리 동작은 이동 속도에서 나온다(이동 틱이 꺼져 있어 넣은 값이 남는다)
		FVector Velocity = From == To ? FVector::ZeroVector : FVector(B.Feet - A.Feet) / Clip.SampleInterval;
		Velocity.Z = 0.f;
		Puppet->GetCharacterMovement()->Velocity = Velocity;
		// 느린 구간에선 몸 동작도 느리게(래그돌 물리는 제 속도)
		Puppet->CustomTimeDilation = Rate;
		if (A.Weapon != PuppetWeapons[Index])
		{
			SetPuppetWeapon(Index, A.Weapon);
		}
		// 무기를 바꾼 뒤에 넣어야 재장전 연출이 새 무기에서 난다
		Puppet->SetPuppetActions((A.Flags & WDHighlightFlags::Aiming) != 0, (A.Flags & WDHighlightFlags::Reloading) != 0);
	}
}

void AWDHighlightReplay::SetPuppetWeapon(int32 TrackIndex, uint8 Weapon)
{
	PuppetWeapons[TrackIndex] = Weapon;
	AWDCharacter* Puppet = Puppets[TrackIndex];
	const TArray<TSubclassOf<AWDWeapon>>& Weapons = Clip.Tracks[TrackIndex].Weapons;
	if (!Puppet || !Weapons.IsValidIndex(Weapon) || !Weapons[Weapon])
	{
		return;
	}
	const TSubclassOf<AWDWeapon> WeaponClass = Weapons[Weapon];
	UWDEquipmentComponent* Equipment = Puppet->GetEquipment();
	const EWDWeaponSlot Slot = WeaponClass->GetDefaultObject<AWDWeapon>()->Slot;
	const AWDWeapon* InSlot = Equipment->GetWeapon(Slot);
	if (InSlot && InSlot->GetClass() == WeaponClass)
	{
		Equipment->EquipSlot(static_cast<int32>(Slot));
	}
	else if (AWDWeapon* Given = Equipment->GiveWeapon(WeaponClass))
	{
		Given->SetReplicates(false);
	}
}

void AWDHighlightReplay::PlayEvents(float UpTo)
{
	UWDShotEffects* ShotEffects = GetWorld()->GetSubsystem<UWDShotEffects>();
	for (; NextShot < Clip.Shots.Num() && Clip.Shots[NextShot].Time <= UpTo; ++NextShot)
	{
		const FWDHighlightShot& Shot = Clip.Shots[NextShot];
		AWDCharacter* Shooter = Puppets.IsValidIndex(Shot.Track) ? Puppets[Shot.Track].Get() : nullptr;
		if (!Shooter || Shooter->IsDead())
		{
			continue;
		}
		if (Shot.Weapon != PuppetWeapons[Shot.Track])
		{
			SetPuppetWeapon(Shot.Track, Shot.Weapon);
		}
		if (AWDWeapon* Weapon = Shooter->GetEquipment()->GetCurrentWeapon())
		{
			Weapon->PlayFireEffects(Shot.Shot.Attack);
			if (ShotEffects)
			{
				ShotEffects->PlayShot(Shooter, Weapon, Shot.Shot);
			}
		}
	}
	for (; NextKill < Clip.Kills.Num() && Clip.Kills[NextKill].Time <= UpTo; ++NextKill)
	{
		const FWDHighlightKill& Kill = Clip.Kills[NextKill];
		if (AWDCharacter* Victim = Puppets.IsValidIndex(Kill.Victim) ? Puppets[Kill.Victim].Get() : nullptr)
		{
			Victim->CustomTimeDilation = 1.f;
			Victim->KillPuppet(Kill.FallDirection);
		}
		if (Kill.bBySubject)
		{
			OnSubjectKill.Broadcast(++SubjectKills, Kill.bHeadshot);
		}
	}
}

void AWDHighlightReplay::GetCameraGoal(FVector& OutLocation, FRotator& OutRotation)
{
	const AWDCharacter* Subject = Puppets[0];
	if (Subject->IsDead())
	{
		// 쓰러진 주인공은 그 자리에서 래그돌 골반을 내려다본다
		OutLocation = Camera->GetActorLocation();
		OutRotation = (Subject->GetMesh()->GetBoneLocation(TEXT("pelvis")) - OutLocation).Rotation();
		return;
	}
	const FVector Eye = Subject->GetActorLocation() + FVector(0.f, 0.f, Subject->bIsCrouched ? WDHighlightReplay::CrouchEyeRise : WDHighlightReplay::EyeRise);
	const float Yaw = Subject->GetActorRotation().Yaw;
	OutRotation = FRotator(FMath::Clamp(FRotator::NormalizeAxis(Subject->GetBaseAimRotation().Pitch), -WDHighlightReplay::MaxCameraPitch, WDHighlightReplay::MaxCameraPitch), Yaw, 0.f);
	const FVector Right = FRotationMatrix(FRotator(0.f, Yaw, 0.f)).GetUnitAxis(EAxis::Y);
	const FVector Back = Eye - OutRotation.Vector() * CameraDistance + FVector(0.f, 0.f, CameraRise);

	FVector Mine;
	const float MineFree = ProbeCamera(Eye, Back + Right * (bCameraLeft ? -CameraSide : CameraSide), Mine);
	OutLocation = Mine;
	if (MineFree < WDHighlightReplay::SwitchSideBelow)
	{
		// 벽에 붙은 어깨면 화면 반이 벽이다. 반대쪽이 확실히 더 트였을 때만 넘겨 왔다 갔다 하지 않게
		FVector Other;
		const float OtherFree = ProbeCamera(Eye, Back + Right * (bCameraLeft ? CameraSide : -CameraSide), Other);
		if (OtherFree > MineFree + WDHighlightReplay::SwitchSideMargin)
		{
			bCameraLeft = !bCameraLeft;
			OutLocation = Other;
		}
	}
}

float AWDHighlightReplay::ProbeCamera(const FVector& Eye, const FVector& Goal, FVector& OutLocation) const
{
	// 숨긴 실제 몸은 충돌이 남아 있어 무시한다. 모형은 충돌이 없다
	FCollisionQueryParams Query(SCENE_QUERY_STAT(WDHighlightCamera), false, this);
	for (TActorIterator<AWDCharacter> It(GetWorld()); It; ++It)
	{
		Query.AddIgnoredActor(*It);
	}
	FHitResult Hit;
	if (GetWorld()->SweepSingleByChannel(Hit, Eye, Goal, FQuat::Identity, ECC_Camera, FCollisionShape::MakeSphere(WDHighlightReplay::CameraProbeRadius), Query))
	{
		OutLocation = Hit.Location;
		return Hit.Time;
	}
	OutLocation = Goal;
	return 1.f;
}

void AWDHighlightReplay::UpdateFirstPersonCamera(float DeltaSeconds, bool bSnap)
{
	AWDCharacter* Subject = Puppets[0];
	UCameraComponent* View = Subject->GetFirstPersonCamera();
	// 모형 캡슐은 서 있는 높이 그대로라 웅크리면 캡슐이 줄어든 만큼 눈을 내린다
	const float Drop = Subject->bIsCrouched ? PuppetHalfHeight - Subject->GetCharacterMovement()->GetCrouchedHalfHeight() : 0.f;
	CrouchDrop = bSnap ? Drop : FMath::FInterpTo(CrouchDrop, Drop, DeltaSeconds, WDHighlightReplay::CrouchCameraSpeed);
	View->SetRelativeLocation(FirstPersonCameraBase - FVector(0.f, 0.f, CrouchDrop));

	const FRotator Aim(FRotator::NormalizeAxis(Subject->GetBaseAimRotation().Pitch), Subject->GetActorRotation().Yaw, 0.f);
	FirstPersonAim = bSnap ? Aim : FMath::RInterpTo(FirstPersonAim, Aim, DeltaSeconds, FirstPersonFollowSpeed);
	View->SetWorldRotation(FirstPersonAim);
}

void AWDHighlightReplay::UpdateCamera(float DeltaSeconds, bool bSnap)
{
	AWDCharacter* Subject = Puppets[0];
	if (!Camera || !Subject)
	{
		return;
	}
	if (bViewingSubject)
	{
		if (!Subject->IsDead())
		{
			UpdateFirstPersonCamera(DeltaSeconds, bSnap);
			// 쓰러지면 넘어갈 카메라를 1인칭 자리에 붙여 둔다
			const UCameraComponent* View = Subject->GetFirstPersonCamera();
			Camera->SetActorLocationAndRotation(View->GetComponentLocation(), View->GetComponentRotation());
			return;
		}
		// 1인칭 카메라는 래그돌 속에 갇히므로 따로 둔 카메라로 뒤 위로 빠져 쓰러진 몸을 내려다본다
		bViewingSubject = false;
		const FVector Back = -Camera->GetActorForwardVector().GetSafeNormal2D();
		FVector Pulled;
		ProbeCamera(Camera->GetActorLocation(), Camera->GetActorLocation() + Back * WDHighlightReplay::DeathPullBack + FVector(0.f, 0.f, WDHighlightReplay::DeathRise), Pulled);
		Camera->SetActorLocation(Pulled);
		if (APlayerController* ViewerController = Viewer.Get())
		{
			ViewerController->SetViewTarget(Camera, FViewTargetTransitionParams());
		}
	}
	FVector Location;
	FRotator Rotation;
	GetCameraGoal(Location, Rotation);
	if (!bSnap)
	{
		Location = FMath::VInterpTo(Camera->GetActorLocation(), Location, DeltaSeconds, CameraFollowSpeed * 1.5f);
		Rotation = FMath::RInterpTo(Camera->GetActorRotation(), Rotation, DeltaSeconds, CameraFollowSpeed);
	}
	Camera->SetActorLocationAndRotation(Location, Rotation);
}
