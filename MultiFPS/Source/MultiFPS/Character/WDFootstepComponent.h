// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Chaos/ChaosEngineInterface.h"
#include "Components/ActorComponent.h"
#include "WDFootstepComponent.generated.h"

class ACharacter;
class USoundAttenuation;
class USoundBase;

/** 한 표면에서 고르는 발소리들. */
USTRUCT(BlueprintType)
struct FWDFootstepSounds
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Footsteps")
	TArray<TObjectPtr<USoundBase>> Sounds;
};

/**
 * 붙어 있는 캐릭터의 발소리. 달리기만 들린다: 걷기(느린 걷기)와 웅크림은 조용하며, 이는 속도만으로
 * 모든 머신에서 판단한다. StrideLength만큼 이동할 때마다 한 걸음이며 착지는 항상 한 걸음이다.
 * 모든 머신이 보이는 걸음을 재생하고, 서버는 봇의 청각에도(NoiseRange) 알린다.
 * 소리는 걸음마다 발밑 표면(물리 재질의 표면 종류, DefaultEngine.ini PhysicalSurfaces)으로 고른다.
 *
 * 속도는 연속값이라 매 프레임이 아닌 저빈도 타이머로 샘플링한다.
 */
UCLASS(ClassGroup = (MultiFPS), meta = (BlueprintSpawnableComponent))
class MULTIFPS_API UWDFootstepComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UWDFootstepComponent();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	/** 걸음마다 무작위로 하나를 고르며 연속으로 같은 것은 없다. None이면 소리는 없지만 봇에게는 들린다. SurfaceSounds에 없는 표면에서 쓴다. */
	UPROPERTY(EditDefaultsOnly, Category = "Footsteps")
	TArray<TObjectPtr<USoundBase>> Sounds;

	/** 표면별 발소리. 비어 있지 않은 것만 Sounds 대신 쓴다(SourceArt/Sounds/build_footsteps.py가 채움). */
	UPROPERTY(EditDefaultsOnly, Category = "Footsteps")
	TMap<TEnumAsByte<EPhysicalSurface>, FWDFootstepSounds> SurfaceSounds;

	/** 플레이어에게 발소리가 닿는 거리. None이면 사운드 자체 값. */
	UPROPERTY(EditDefaultsOnly, Category = "Footsteps")
	TObjectPtr<USoundAttenuation> Attenuation;

	/** 이 지상 속도를 넘으면 발소리가 난다. 느린 걷기와 달리기 사이 값. */
	UPROPERTY(EditDefaultsOnly, Category = "Footsteps", meta = (ClampMin = "0", Units = "cm/s"))
	float AudibleSpeed = 380.f;

	/** 한 걸음당 이동 거리. */
	UPROPERTY(EditDefaultsOnly, Category = "Footsteps", meta = (ClampMin = "1", Units = "cm"))
	float StrideLength = 190.f;

	/** 봇이 발소리를 듣는 거리. */
	UPROPERTY(EditDefaultsOnly, Category = "Footsteps", meta = (ClampMin = "0", Units = "cm"))
	float NoiseRange = 2500.f;

	/** 자기 발소리 음량. */
	UPROPERTY(EditDefaultsOnly, Category = "Footsteps", meta = (ClampMin = "0"))
	float OwnVolume = 0.5f;

	/** 속도 샘플링 간격(초). */
	UPROPERTY(EditDefaultsOnly, Category = "Footsteps", meta = (ClampMin = "0.02", Units = "s"))
	float SampleInterval = 0.1f;

#if WITH_EDITOR
	/** 에디터 도구용(build_footsteps.py): SurfaceType<SurfaceIndex>의 발소리. 파이썬은 이름 붙인 표면을 키로 못 쓴다. */
	UFUNCTION(BlueprintCallable, Category = "Footsteps")
	void SetSurfaceSounds(int32 SurfaceIndex, const TArray<USoundBase*>& InSounds);
#endif

private:
	UFUNCTION()
	void HandleLanded(const FHitResult& Hit);

	void Sample();
	void Step();
	/** 발밑 표면의 발소리 목록. */
	const TArray<TObjectPtr<USoundBase>>& FindSounds(const FVector& Feet) const;

	TWeakObjectPtr<ACharacter> Character;
	FTimerHandle SampleTimer;
	/** 마지막 걸음 이후 이동한 거리. */
	float Stride = 0.f;
	int32 LastSound = INDEX_NONE;
};
