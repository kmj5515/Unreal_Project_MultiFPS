// 실행: 세션 프론트엔드 > Automation에서 "WD.TacticalPing", 또는
// UnrealEditor-Cmd <uproject> -ExecCmds="Automation RunTests WD.TacticalPing; Quit" -unattended -nullrhi

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "WDPingSubsystem.h"
#include "WDPingTarget.h"
#include "WDPingTypes.h"
#include "WDPingTestTarget.h"

namespace WDTacticalPingTests
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWDPingSpamLimitTest, "WD.TacticalPing.SpamLimit", WDTacticalPingTests::Flags)
bool FWDPingSpamLimitTest::RunTest(const FString& Parameters)
{
	TArray<double, TInlineAllocator<4>> Recent;
	constexpr int32 Count = 3;
	constexpr double Window = 3.0;

	TestTrue(TEXT("1번째"), WDPingRules::ConsumeAllowance(Recent, 0.0, Count, Window));
	TestTrue(TEXT("2번째"), WDPingRules::ConsumeAllowance(Recent, 0.5, Count, Window));
	TestTrue(TEXT("3번째"), WDPingRules::ConsumeAllowance(Recent, 1.0, Count, Window));
	TestFalse(TEXT("창 안의 4번째는 막힘"), WDPingRules::ConsumeAllowance(Recent, 1.5, Count, Window));
	TestEqual(TEXT("막힌 핑은 기록하지 않음(계속 누르고 있어도 창이 밀리지 않음)"), Recent.Num(), 3);
	TestTrue(TEXT("가장 오래된 핑이 창을 벗어나면 다시 허용"), WDPingRules::ConsumeAllowance(Recent, 3.0, Count, Window));
	TestEqual(TEXT("창 밖 기록은 지워짐"), Recent.Num(), 3);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWDPingShownLocationTest, "WD.TacticalPing.ShownLocation", WDTacticalPingTests::Flags)
bool FWDPingShownLocationTest::RunTest(const FString& Parameters)
{
	FWDPing Ping;
	Ping.Location = FVector(100.f, 200.f, 0.f);

	FVector Shown;
	TestTrue(TEXT("지점 핑은 항상 표시"), Ping.GetShownLocation(Shown));
	TestTrue(TEXT("지점보다 조금 위(파묻히지 않게)"), Shown.Z > 0.f && FMath::IsNearlyEqual(Shown.X, 100.f) && FMath::IsNearlyEqual(Shown.Y, 200.f));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWDPingTargetContractTest, "WD.TacticalPing.TargetContract", WDTacticalPingTests::Flags)
bool FWDPingTargetContractTest::RunTest(const FString& Parameters)
{
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	if (!TestNotNull(TEXT("월드"), World))
	{
		return false;
	}
	AWDPingTestTarget* Target = World->SpawnActor<AWDPingTestTarget>();

	TestTrue(TEXT("다른 팀이 찍으면 적"), Target->GetPingKind(FGenericTeamId(2)) == EWDPingKind::Enemy);
	TestTrue(TEXT("같은 팀이 찍으면 지점"), Target->GetPingKind(FGenericTeamId(1)) == EWDPingKind::Location);

	FWDPing Ping;
	Ping.Kind = EWDPingKind::Enemy;
	Ping.Target = Target;
	FVector Shown;
	TestTrue(TEXT("표시 가능한 대상은 표시"), Ping.GetShownLocation(Shown));

	// 죽은 적의 마커가 남으면 시체 위치를, 주운 폭탄이면 소지자 위치를 알려 주게 된다
	Target->bMarkable = false;
	TestFalse(TEXT("표시할 수 없게 된 대상은 숨김"), Ping.GetShownLocation(Shown));

	World->DestroyWorld(false);
	return true;
}

#endif
