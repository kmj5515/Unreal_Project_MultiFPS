// Copyright Epic Games, Inc. All Rights Reserved.

#include "Player/WDFlashEffectComponent.h"
#include "Audio/WDAudioSettings.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/AudioComponent.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetRenderingLibrary.h"
#include "Sound/SoundBase.h"
#include "Sound/SoundClass.h"
#include "Sound/SoundMix.h"
#include "TimerManager.h"
#include "UObject/ConstructorHelpers.h"

namespace WDFlashEffect
{
	// 먹먹함이 걸리는 시간(터지는 순간 바로)
	constexpr float MuffleFadeIn = 0.02f;
	// 중간에 끊을 때 소리가 돌아오는 시간
	constexpr float QuickRestore = 0.15f;
}

UWDFlashEffectComponent::UWDFlashEffectComponent()
{
	PrimaryComponentTick.bCanEverTick = false;

	// 합성음(SourceArt/Sounds/make_sounds.py)
	static ConstructorHelpers::FObjectFinder<USoundBase> Ringing(TEXT("/Game/Audio/Abilities/S_Flash_Tinnitus.S_Flash_Tinnitus"));
	if (Ringing.Succeeded())
	{
		TinnitusSound = Ringing.Object;
	}
}

void UWDFlashEffectComponent::BeginPlay()
{
	Super::BeginPlay();
	if (APlayerController* Controller = GetOwner<APlayerController>())
	{
		Controller->OnPossessedPawnChanged.AddUniqueDynamic(this, &ThisClass::HandlePossessedPawnChanged);
	}
}

void UWDFlashEffectComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (APlayerController* Controller = GetOwner<APlayerController>())
	{
		Controller->OnPossessedPawnChanged.RemoveDynamic(this, &ThisClass::HandlePossessedPawnChanged);
	}
	Clear();
	EndDeafen(WDFlashEffect::QuickRestore);
	Super::EndPlay(EndPlayReason);
}

void UWDFlashEffectComponent::Flash(float InDuration, float InStrength, const FVector& Origin)
{
	UWorld* World = GetWorld();
	APlayerController* Controller = GetOwner<APlayerController>();
	if (!World || !Controller || !Controller->IsLocalController() || InDuration <= 0.f)
	{
		return;
	}
	const double Now = World->GetTimeSeconds();
	InStrength = FMath::Clamp(InStrength, 0.f, 1.f);
	if (IsFlashing(Now) && Now + InDuration <= StartTime + Duration && InStrength <= Strength)
	{
		return;
	}
	StartTime = Now;
	Duration = InDuration;
	Strength = InStrength;

	// 자국은 눈에 박히므로 터진 순간의 화면 자리에 고정된다(고개를 돌려도 따라 돎)
	int32 SizeX = 0;
	int32 SizeY = 0;
	Controller->GetViewportSize(SizeX, SizeY);
	FVector2D Screen = FVector2D::ZeroVector;
	bHasBurn = SizeX > 0 && SizeY > 0 && Controller->ProjectWorldLocationToScreen(Origin, Screen, true)
		&& Screen.X >= 0.f && Screen.Y >= 0.f && Screen.X <= SizeX && Screen.Y <= SizeY;
	BurnFraction = bHasBurn ? FVector2D(Screen.X / SizeX, Screen.Y / SizeY) : FVector2D::ZeroVector;

	bHasAfterimage = false;
	if (Strength >= AfterimageMinStrength)
	{
		CaptureAfterimage();
	}

	if (APlayerCameraManager* Camera = Controller->PlayerCameraManager)
	{
		if (!Camera->FindCameraModifierByClass(UWDFlashCameraModifier::StaticClass()))
		{
			Camera->AddNewCameraModifier(UWDFlashCameraModifier::StaticClass());
		}
	}

	StartSound();
	World->GetTimerManager().SetTimer(RecoverTimer, this, &ThisClass::FadeSound, FMath::Max(GetHoldTime(), 0.01f), false);
	OnFlashed.Broadcast();
}

void UWDFlashEffectComponent::Clear()
{
	if (const UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(RecoverTimer);
	}
	const bool bWasFlashing = StartTime >= 0.0;
	StartTime = -1.0;
	bHasAfterimage = false;
	bHasBurn = false;
	StopSound();
	if (bWasFlashing)
	{
		OnFlashed.Broadcast();
	}
}

void UWDFlashEffectComponent::HandlePossessedPawnChanged(APawn* OldPawn, APawn* NewPawn)
{
	Clear();
}

bool UWDFlashEffectComponent::IsFlashing(double Now) const
{
	return StartTime >= 0.0 && Now - StartTime < Duration * LingerFraction;
}

float UWDFlashEffectComponent::GetHoldTime() const
{
	return Duration * HoldFraction * Strength;
}

float UWDFlashEffectComponent::GetRecoverProgress(double Now) const
{
	const float Hold = GetHoldTime();
	const float Elapsed = static_cast<float>(Now - StartTime);
	return Elapsed <= Hold ? 0.f : FMath::Clamp((Elapsed - Hold) / FMath::Max(Duration - Hold, 0.01f), 0.f, 1.f);
}

float UWDFlashEffectComponent::GetWhiteness(double Now) const
{
	if (!IsFlashing(Now))
	{
		return 0.f;
	}
	const float Peak = FMath::Lerp(WeakestWhiteness, 1.f, Strength);
	return Peak * FMath::Square(1.f - GetRecoverProgress(Now));
}

float UWDFlashEffectComponent::GetAfterimageOpacity(double Now) const
{
	if (!bHasAfterimage || !IsFlashing(Now))
	{
		return 0.f;
	}
	// 하얀 동안엔 옅게 비치다 걷히기 시작하면 또렷해지고, 흰 막(제곱)보다 느리게 빠져 걷힌 뒤에도 잠시 장면 위에 남는다
	const float Recover = GetRecoverProgress(Now);
	return AfterimageOpacity * Strength * FMath::Lerp(0.35f, 1.f, FMath::Min(Recover * 3.f, 1.f)) * FMath::Pow(1.f - Recover, 0.6f);
}

float UWDFlashEffectComponent::GetBurnOpacity(double Now, FVector2D& OutScreenFraction) const
{
	OutScreenFraction = BurnFraction;
	if (!bHasBurn || !IsFlashing(Now))
	{
		return 0.f;
	}
	const float Age = static_cast<float>(Now - StartTime) / (Duration * LingerFraction);
	return BurnOpacity * Strength * FMath::Pow(1.f - Age, 1.5f);
}

float UWDFlashEffectComponent::GetBloomWeight(double Now) const
{
	if (!IsFlashing(Now))
	{
		return 0.f;
	}
	// 절반까지 그대로, 이후 걷힌다
	const float Age = static_cast<float>(Now - StartTime) / (Duration * LingerFraction);
	return Strength * (Age < 0.5f ? 1.f : FMath::Pow(1.f - (Age - 0.5f) * 2.f, 1.5f));
}

void UWDFlashEffectComponent::CaptureAfterimage()
{
	APlayerController* Controller = GetOwner<APlayerController>();
	APlayerCameraManager* Camera = Controller ? Controller->PlayerCameraManager.Get() : nullptr;
	if (!Camera)
	{
		return;
	}
	int32 SizeX = 0;
	int32 SizeY = 0;
	Controller->GetViewportSize(SizeX, SizeY);
	const float Aspect = SizeX > 0 && SizeY > 0 ? static_cast<float>(SizeX) / SizeY : 16.f / 9.f;
	const int32 Height = AfterimageHeight;
	const int32 Width = FMath::RoundToInt(Height * Aspect);
	if (!AfterimageTarget || AfterimageTarget->SizeX != Width || AfterimageTarget->SizeY != Height)
	{
		AfterimageTarget = UKismetRenderingLibrary::CreateRenderTarget2D(this, Width, Height, RTF_RGBA8, FLinearColor::Black, false);
	}
	if (!Capture)
	{
		// 한 장만 찍는다: 매 프레임 · 움직일 때 찍지 않음
		Capture = NewObject<USceneCaptureComponent2D>(Controller, TEXT("FlashAfterimageCapture"));
		Capture->bCaptureEveryFrame = false;
		Capture->bCaptureOnMovement = false;
		Capture->CaptureSource = SCS_FinalColorLDR;
		Capture->SetUsingAbsoluteLocation(true);
		Capture->SetUsingAbsoluteRotation(true);
		Capture->RegisterComponent();
	}
	// 장면 캡처는 본인에게만 숨기는 설정을 따르지 않아 내 3인칭 몸 · 든 무기가 눈앞에 찍힌다
	Capture->HiddenActors.Reset();
	if (APawn* Pawn = Controller->GetPawn())
	{
		TArray<AActor*> Attached;
		Pawn->GetAttachedActors(Attached, true, true);
		Capture->HiddenActors.Add(Pawn);
		for (AActor* Actor : Attached)
		{
			Capture->HiddenActors.Add(Actor);
		}
	}
	Capture->TextureTarget = AfterimageTarget;
	Capture->FOVAngle = Camera->GetFOVAngle();
	Capture->SetWorldLocationAndRotation(Camera->GetCameraLocation(), Camera->GetCameraRotation());
	Capture->CaptureScene();
	bHasAfterimage = AfterimageTarget != nullptr;
}

USoundClass* UWDFlashEffectComponent::FindMuffledClass() const
{
	for (const FWDVolumeCategory& Category : GetDefault<UWDAudioSettings>()->VolumeCategories)
	{
		if (Category.Name == MuffledCategory)
		{
			return Category.SoundClass.LoadSynchronous();
		}
	}
	return nullptr;
}

void UWDFlashEffectComponent::Deafen(float InDuration, float InStrength)
{
	USoundClass* MuffledClass = FindMuffledClass();
	UWorld* World = GetWorld();
	if (!MuffledClass || !World || InDuration <= 0.f || InStrength <= 0.f)
	{
		return;
	}
	EndDeafen(WDFlashEffect::QuickRestore);
	if (!DeafenMix)
	{
		DeafenMix = NewObject<USoundMix>(this, TEXT("BlastDeafenMix"));
	}
	const float Clamped = FMath::Min(InStrength, 1.f);
	FSoundClassAdjuster Adjuster;
	Adjuster.SoundClassObject = MuffledClass;
	Adjuster.VolumeAdjuster = FMath::Lerp(1.f, MuffledVolume, Clamped);
	Adjuster.LowPassFilterFrequency = FMath::Lerp(MildLowPass, MuffledLowPass, Clamped);
	Adjuster.bApplyToChildren = true;
	DeafenMix->SoundClassEffects = { Adjuster };
	DeafenMix->FadeInTime = DeafenAttack;
	UGameplayStatics::PushSoundMixModifier(this, DeafenMix);

	const float Hold = DeafenAttack + InDuration * DeafenHoldFraction;
	DeafenFadeOut = FMath::Max(InDuration * (1.f - DeafenHoldFraction), WDFlashEffect::QuickRestore);
	World->GetTimerManager().SetTimer(DeafenTimer, this, &ThisClass::FadeDeafen, Hold, false);
}

void UWDFlashEffectComponent::FadeDeafen()
{
	EndDeafen(DeafenFadeOut);
}

void UWDFlashEffectComponent::EndDeafen(float Fade)
{
	if (const UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(DeafenTimer);
	}
	if (DeafenMix)
	{
		DeafenMix->FadeOutTime = Fade;
		// 걸려 있지 않으면 아무 일도 없다
		UGameplayStatics::PopSoundMixModifier(this, DeafenMix);
	}
}

void UWDFlashEffectComponent::StartSound()
{
	StopSound();

	if (USoundClass* MuffledClass = FindMuffledClass())
	{
		if (!MuffleMix)
		{
			MuffleMix = NewObject<USoundMix>(this, TEXT("FlashMuffleMix"));
		}
		FSoundClassAdjuster Adjuster;
		Adjuster.SoundClassObject = MuffledClass;
		Adjuster.VolumeAdjuster = FMath::Lerp(1.f, MuffledVolume, Strength);
		Adjuster.LowPassFilterFrequency = FMath::Lerp(MildLowPass, MuffledLowPass, Strength);
		Adjuster.bApplyToChildren = true;
		MuffleMix->SoundClassEffects = { Adjuster };
		MuffleMix->FadeInTime = WDFlashEffect::MuffleFadeIn;
		MuffleMix->FadeOutTime = FMath::Max(Duration - GetHoldTime(), WDFlashEffect::QuickRestore);
		UGameplayStatics::PushSoundMixModifier(this, MuffleMix);
	}

	if (TinnitusSound)
	{
		Tinnitus = UGameplayStatics::SpawnSound2D(this, TinnitusSound, Strength);
	}
}

void UWDFlashEffectComponent::FadeSound()
{
	const float Remaining = FMath::Max(Duration - GetHoldTime(), WDFlashEffect::QuickRestore);
	if (MuffleMix)
	{
		MuffleMix->FadeOutTime = Remaining;
		UGameplayStatics::PopSoundMixModifier(this, MuffleMix);
	}
	if (Tinnitus)
	{
		Tinnitus->FadeOut(Remaining, 0.f);
		Tinnitus = nullptr;
	}
}

void UWDFlashEffectComponent::StopSound()
{
	if (MuffleMix)
	{
		MuffleMix->FadeOutTime = WDFlashEffect::QuickRestore;
		// 이미 걷히는 중이면 아무 일도 없다
		UGameplayStatics::PopSoundMixModifier(this, MuffleMix);
	}
	if (Tinnitus)
	{
		Tinnitus->FadeOut(WDFlashEffect::QuickRestore, 0.f);
		Tinnitus = nullptr;
	}
}

// ---- 카메라

void UWDFlashCameraModifier::ModifyPostProcess(float DeltaTime, float& PostProcessBlendWeight, FPostProcessSettings& PostProcessSettings)
{
	const APlayerController* Controller = CameraOwner ? CameraOwner->GetOwningPlayerController() : nullptr;
	const UWDFlashEffectComponent* Flash = Controller ? Controller->FindComponentByClass<UWDFlashEffectComponent>() : nullptr;
	const UWorld* World = GetWorld();
	PostProcessBlendWeight = Flash && World ? Flash->GetBloomWeight(World->GetTimeSeconds()) : 0.f;
	if (PostProcessBlendWeight <= 0.f)
	{
		return;
	}
	PostProcessSettings.bOverride_AutoExposureBias = true;
	PostProcessSettings.AutoExposureBias = ExposureBoost;
	PostProcessSettings.bOverride_BloomIntensity = true;
	PostProcessSettings.BloomIntensity = BloomIntensity;
	PostProcessSettings.bOverride_ColorSaturation = true;
	PostProcessSettings.ColorSaturation = FVector4(1.f, 1.f, 1.f, Saturation);
	PostProcessSettings.bOverride_SceneFringeIntensity = true;
	PostProcessSettings.SceneFringeIntensity = FringeIntensity;
	PostProcessSettings.bOverride_DepthOfFieldFocalDistance = true;
	PostProcessSettings.DepthOfFieldFocalDistance = BlurFocalDistance;
	PostProcessSettings.bOverride_DepthOfFieldFstop = true;
	PostProcessSettings.DepthOfFieldFstop = BlurFstop;
}
