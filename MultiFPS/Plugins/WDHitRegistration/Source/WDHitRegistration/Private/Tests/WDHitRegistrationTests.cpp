// 실행: 세션 프론트엔드 > Automation에서 "WD.HitRegistration", 또는
// UnrealEditor-Cmd <uproject> -ExecCmds="Automation RunTests WD.HitRegistration; Quit" -unattended -nullrhi

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Components/BoxComponent.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "WDLagCompensation.h"
#include "WDPenetration.h"
#include "WDSurfaceSettings.h"

namespace WDHitRegistrationTests
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter;

	FWDCapsuleSample MakeSample(double Time, const FVector& Center)
	{
		FWDCapsuleSample Sample;
		Sample.Time = Time;
		Sample.Center = Center;
		Sample.Radius = 40.f;
		Sample.HalfHeight = 90.f;
		return Sample;
	}

	/** 물리 씬이 있는 빈 게임 월드. 소멸하면 월드를 정리한다. */
	struct FScopedWorld
	{
		UWorld* World = nullptr;

		FScopedWorld()
		{
			World = UWorld::CreateWorld(EWorldType::Game, false);
		}
		~FScopedWorld()
		{
			if (World)
			{
				World->DestroyWorld(false);
			}
		}

		/** X축에 수직인 벽. 앞면이 FrontX, 두께 Thickness(cm). */
		UBoxComponent* AddWall(float FrontX, float Thickness, bool bImpenetrable = false) const
		{
			AActor* Actor = World->SpawnActor<AActor>();
			UBoxComponent* Box = NewObject<UBoxComponent>(Actor);
			Box->SetBoxExtent(FVector(Thickness * 0.5f, 500.f, 500.f));
			Box->SetCollisionProfileName(UCollisionProfile::BlockAll_ProfileName);
			if (bImpenetrable)
			{
				Box->ComponentTags.Add(WDPenetration::ImpenetrableTag);
			}
			Actor->SetRootComponent(Box);
			Box->RegisterComponent();
			Box->SetWorldLocation(FVector(FrontX + Thickness * 0.5f, 0.f, 0.f));
			return Box;
		}
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWDLagCompensationDistanceTest, "WD.HitRegistration.LagCompensation.DistanceToCapsule", WDHitRegistrationTests::Flags)
bool FWDLagCompensationDistanceTest::RunTest(const FString& Parameters)
{
	using namespace WDHitRegistrationTests;
	const FWDCapsuleSample Sample = MakeSample(0.0, FVector::ZeroVector);

	TestEqual(TEXT("중심은 캡슐 안"), WDLagCompensationMath::DistanceToCapsule(Sample, FVector::ZeroVector), 0.f);
	TestEqual(TEXT("옆면 바로 위는 0"), WDLagCompensationMath::DistanceToCapsule(Sample, FVector(40.f, 0.f, 0.f)), 0.f);
	TestEqual(TEXT("옆으로 100cm면 바깥면에서 60cm"), WDLagCompensationMath::DistanceToCapsule(Sample, FVector(100.f, 0.f, 0.f)), 60.f, 0.01f);
	// 머리 꼭대기는 Z=90. 반구 위쪽 30cm
	TestEqual(TEXT("머리 위 30cm"), WDLagCompensationMath::DistanceToCapsule(Sample, FVector(0.f, 0.f, 120.f)), 30.f, 0.01f);
	TestEqual(TEXT("부호 있는 거리: 중심은 반지름만큼 안"), WDLagCompensationMath::SignedDistanceToCapsule(Sample, FVector::ZeroVector), -40.f, 0.01f);
	TestEqual(TEXT("부호 있는 거리: 바깥은 같음"), WDLagCompensationMath::SignedDistanceToCapsule(Sample, FVector(100.f, 0.f, 0.f)), 60.f, 0.01f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWDLagCompensationInterpolateTest, "WD.HitRegistration.LagCompensation.Interpolate", WDHitRegistrationTests::Flags)
bool FWDLagCompensationInterpolateTest::RunTest(const FString& Parameters)
{
	using namespace WDHitRegistrationTests;
	const TArray<FWDCapsuleSample> Samples = { MakeSample(1.0, FVector(0.f)), MakeSample(2.0, FVector(100.f, 0.f, 0.f)) };

	TestEqual(TEXT("중간 시각은 중간 위치"), WDLagCompensationMath::Interpolate(Samples, 1.25).Center.X, 25.0, 0.01);
	TestEqual(TEXT("기록 이전은 첫 샘플"), WDLagCompensationMath::Interpolate(Samples, 0.5).Center.X, 0.0, 0.01);
	TestEqual(TEXT("기록 이후는 마지막 샘플"), WDLagCompensationMath::Interpolate(Samples, 3.0).Center.X, 100.0, 0.01);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWDLagCompensationRewindTest, "WD.HitRegistration.LagCompensation.RewindLimit", WDHitRegistrationTests::Flags)
bool FWDLagCompensationRewindTest::RunTest(const FString& Parameters)
{
	const float MaxRewind = UWDLagCompensation::GetRewindTime(10.f);
	TestTrue(TEXT("되감기에는 상한이 있다(고핑 사수가 과거를 무한히 쓰지 못함)"), MaxRewind < 10.f);
	TestEqual(TEXT("상한 아래 핑은 그대로"), UWDLagCompensation::GetRewindTime(MaxRewind * 0.5f), MaxRewind * 0.5f);
	TestEqual(TEXT("음수 핑은 0"), UWDLagCompensation::GetRewindTime(-1.f), 0.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWDPenetrationTraceTest, "WD.HitRegistration.Penetration.TraceBullet", WDHitRegistrationTests::Flags)
bool FWDPenetrationTraceTest::RunTest(const FString& Parameters)
{
	using namespace WDHitRegistrationTests;
	FScopedWorld Scoped;
	if (!TestNotNull(TEXT("월드"), Scoped.World))
	{
		return false;
	}

	// 물리 재질이 없으면 Default 배율. 프로젝트 설정에 따라 다르므로 거기에 맞춰 관통력을 정한다
	const float Scale = FMath::Max(UWDSurfaceSettings::GetInfo(nullptr).PenetrationScale, 0.05f);
	constexpr float Thickness = 20.f;
	const UBoxComponent* Wall = Scoped.AddWall(500.f, Thickness);

	FWDBulletTraceParams Params;
	Params.Range = 2000.f;
	Params.TraceChannel = ECC_WorldStatic;

	Params.PenetrationDepth = Thickness * Scale * 2.f;
	TArray<FHitResult> WallHits;
	FHitResult Hit = WDPenetration::TraceBullet(*Scoped.World, nullptr, Params, FVector::ZeroVector, FVector::ForwardVector, &WallHits);
	TestFalse(TEXT("충분한 관통력: 벽을 지나 사거리 끝까지"), Hit.bBlockingHit);
	TestEqual(TEXT("들어간 곳과 나온 곳"), WallHits.Num(), 2);
	if (WallHits.Num() == 2)
	{
		TestEqual(TEXT("들어간 곳 X"), WallHits[0].ImpactPoint.X, 500.0, 0.5);
		TestEqual(TEXT("나온 곳 X"), WallHits[1].ImpactPoint.X, 520.0, 0.5);
	}
	TestEqual(TEXT("빗나감도 탄 전체 구간을 담는다"), Hit.TraceEnd.X, 2000.0, 0.5);

	Params.PenetrationDepth = Thickness * Scale * 0.5f;
	Hit = WDPenetration::TraceBullet(*Scoped.World, nullptr, Params, FVector::ZeroVector, FVector::ForwardVector);
	TestTrue(TEXT("부족한 관통력: 벽에 막힘"), Hit.bBlockingHit && Hit.GetComponent() == Wall);

	Params.PenetrationDepth = 0.f;
	Hit = WDPenetration::TraceBullet(*Scoped.World, nullptr, Params, FVector::ZeroVector, FVector::ForwardVector);
	TestTrue(TEXT("관통력 0: 첫 벽에서 멈춤"), Hit.bBlockingHit && Hit.GetComponent() == Wall);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWDPenetrationImpenetrableTest, "WD.HitRegistration.Penetration.Impenetrable", WDHitRegistrationTests::Flags)
bool FWDPenetrationImpenetrableTest::RunTest(const FString& Parameters)
{
	using namespace WDHitRegistrationTests;
	FScopedWorld Scoped;
	if (!TestNotNull(TEXT("월드"), Scoped.World))
	{
		return false;
	}
	const UBoxComponent* Shield = Scoped.AddWall(500.f, 1.f, true);

	FWDBulletTraceParams Params;
	Params.Range = 2000.f;
	Params.PenetrationDepth = 1000.f;
	Params.TraceChannel = ECC_WorldStatic;
	const FHitResult Hit = WDPenetration::TraceBullet(*Scoped.World, nullptr, Params, FVector::ZeroVector, FVector::ForwardVector);
	TestTrue(TEXT("관통 불가 태그는 두께와 상관없이 막는다"), Hit.bBlockingHit && Hit.GetComponent() == Shield);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWDPenetrationMeasureTest, "WD.HitRegistration.Penetration.MeasureWalls", WDHitRegistrationTests::Flags)
bool FWDPenetrationMeasureTest::RunTest(const FString& Parameters)
{
	using namespace WDHitRegistrationTests;
	FScopedWorld Scoped;
	if (!TestNotNull(TEXT("월드"), Scoped.World))
	{
		return false;
	}
	const float Scale = FMath::Max(UWDSurfaceSettings::GetInfo(nullptr).PenetrationScale, 0.05f);
	Scoped.AddWall(300.f, 10.f);
	Scoped.AddWall(600.f, 15.f);

	float Thickness = 0.f;
	const FVector End(1000.f, 0.f, 0.f);
	TestTrue(TEXT("두 벽 합계가 관통력 안"), WDPenetration::MeasureWalls(*Scoped.World, nullptr, nullptr, FVector::ZeroVector, End, 100.f * Scale, Thickness));
	TestEqual(TEXT("배율을 곱한 두께 합계"), Thickness, 25.f * Scale, 0.5f);

	TestFalse(TEXT("합계가 관통력을 넘으면 거절(서버가 벽 너머 명중 주장을 거부)"),
		WDPenetration::MeasureWalls(*Scoped.World, nullptr, nullptr, FVector::ZeroVector, End, 20.f * Scale, Thickness));
	return true;
}

#endif
