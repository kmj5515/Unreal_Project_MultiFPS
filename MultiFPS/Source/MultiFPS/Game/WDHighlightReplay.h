// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Game/WDHighlight.h"
#include "WDHighlightReplay.generated.h"

class ACameraActor;
class AWDCharacter;

DECLARE_MULTICAST_DELEGATE_TwoParams(FWDOnHighlightKill, int32 /*SubjectKills*/, bool /*bHeadshot*/);

/**
 * 하이라이트 재생(이 화면에만): 실제 병사 · 떨어진 무기를 숨기고, 클립의 병사마다 모형을 세워 표본 사이를 보간해 움직이며
 * 사격 연출 · 죽음(래그돌)을 다시 낸다. 주인공 1인칭(팔 · 총)으로 보고(bFirstPerson, 끄면 어깨 뒤), 주인공이 쓰러지면 뒤로 빠져 내려다본다.
 * 주인공 처치 앞뒤는 느리게 돈다.
 * 재생하는 동안만 틱한다. 끝나면 OnFinished, 없어질 때 숨긴 것을 되돌린다.
 */
UCLASS(NotPlaceable, Transient)
class MULTIFPS_API AWDHighlightReplay : public AActor
{
	GENERATED_BODY()

public:
	AWDHighlightReplay();

	/** 모형을 세우고 Viewer의 화면을 이 재생으로 넘긴다. 세울 수 없으면 false. */
	bool Play(const FWDHighlightClip& InClip, TSubclassOf<AWDCharacter> PuppetClass, APlayerController* InViewer);

	const FWDHighlightClip& GetClip() const { return Clip; }
	/** 1인칭으로 보는 주인공 모형. 3인칭 재생이면 null. 쓰러진 뒤에도 같은 모형(1인칭 애니메이션이 멈춰 스코프가 풀림). */
	AWDCharacter* GetFirstPersonSubject() const { return bFirstPerson && !Puppets.IsEmpty() ? Puppets[0].Get() : nullptr; }

	FSimpleMulticastDelegate OnFinished;
	FWDOnHighlightKill OnSubjectKill;

	virtual void Tick(float DeltaSeconds) override;

protected:
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	/** 주인공 눈으로 본다. 끄면 어깨 뒤 3인칭. */
	UPROPERTY(EditAnywhere, Category = "Highlight")
	bool bFirstPerson = true;

	/** 1인칭 시선이 기록된 조준을 따라가는 빠르기. 표본(초당 12) 사이 덜컥임만 거르게 크게. */
	UPROPERTY(EditAnywhere, Category = "Highlight")
	float FirstPersonFollowSpeed = 18.f;

	/** 3인칭: 주인공 눈 뒤로 떨어진 거리 · 오른쪽 · 위(cm). */
	UPROPERTY(EditAnywhere, Category = "Highlight", meta = (Units = "cm"))
	float CameraDistance = 170.f;

	UPROPERTY(EditAnywhere, Category = "Highlight", meta = (Units = "cm"))
	float CameraSide = 50.f;

	UPROPERTY(EditAnywhere, Category = "Highlight", meta = (Units = "cm"))
	float CameraRise = 15.f;

	UPROPERTY(EditAnywhere, Category = "Highlight", meta = (Units = "deg"))
	float CameraFOV = 75.f;

	/** 카메라가 조준을 따라가는 빠르기. 클수록 바로 따라간다. 표본(초당 12) 사이 덜컥임을 거른다. */
	UPROPERTY(EditAnywhere, Category = "Highlight")
	float CameraFollowSpeed = 9.f;

private:
	void HideWorld();
	void RestoreWorld();
	void Pose(float Rate);
	void PlayEvents(float UpTo);
	void SetPuppetWeapon(int32 TrackIndex, uint8 Weapon);
	/** 주인공 어깨 뒤 카메라 자리 · 방향. 한쪽 어깨가 벽에 막히면 반대 어깨로 넘긴다. */
	void GetCameraGoal(FVector& OutLocation, FRotator& OutRotation);
	/** Eye에서 Goal까지 막히지 않고 갈 수 있는 비율(0~1)과 그 자리. */
	float ProbeCamera(const FVector& Eye, const FVector& Goal, FVector& OutLocation) const;
	void UpdateCamera(float DeltaSeconds, bool bSnap);
	/** 주인공 1인칭 카메라 컴포넌트를 기록된 조준 · 웅크림에 맞춘다(컨트롤러가 없어 엔진이 돌려 주지 않음). */
	void UpdateFirstPersonCamera(float DeltaSeconds, bool bSnap);
	void Finish();

	FWDHighlightClip Clip;
	/** 트랙마다 하나. 세우지 못한 트랙은 null. */
	UPROPERTY(Transient)
	TArray<TObjectPtr<AWDCharacter>> Puppets;
	/** 트랙마다 지금 든 무기 번호. */
	TArray<uint8> PuppetWeapons;
	/** 서 있는 캡슐 반높이. 표본의 발밑에서 액터 위치로. */
	float PuppetHalfHeight = 0.f;
	UPROPERTY(Transient)
	TObjectPtr<ACameraActor> Camera;
	/** 재생 동안 숨긴 실제 몸 · 무기의 컴포넌트. 원래 보이던 것만. */
	TArray<TWeakObjectPtr<UPrimitiveComponent>> HiddenComponents;
	float ClipTime = 0.f;
	int32 NextShot = 0;
	int32 NextKill = 0;
	int32 SubjectKills = 0;
	/** 카메라가 주인공 왼쪽 어깨 뒤에 있다. */
	bool bCameraLeft = false;
	/** 지금 주인공 모형(1인칭)을 뷰 타깃으로 보고 있다. */
	bool bViewingSubject = false;
	TWeakObjectPtr<APlayerController> Viewer;
	FVector FirstPersonCameraBase = FVector::ZeroVector;
	FRotator FirstPersonAim = FRotator::ZeroRotator;
	float CrouchDrop = 0.f;
	bool bFinished = false;
};
