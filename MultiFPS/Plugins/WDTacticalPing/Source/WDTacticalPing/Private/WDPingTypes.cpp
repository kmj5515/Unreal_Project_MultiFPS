#include "WDPingTypes.h"
#include "GameFramework/Actor.h"
#include "WDPingTarget.h"

namespace WDPing
{
	// 표시한 지점이나 대상 꼭대기 위(cm)에 두어 마커가 파묻히지 않게 한다
	constexpr float MarkerLift = 40.f;
}

bool FWDPing::GetShownLocation(FVector& OutLocation) const
{
	const AActor* Marked = Target.Get();
	if (!Marked)
	{
		OutLocation = Location + FVector(0.f, 0.f, WDPing::MarkerLift);
		return true;
	}
	if (const IWDPingTarget* PingTarget = Cast<IWDPingTarget>(Marked); PingTarget && !PingTarget->IsPingMarkable())
	{
		return false;
	}
	FVector Origin;
	FVector Extent;
	Marked->GetActorBounds(true, Origin, Extent);
	OutLocation = FVector(Origin.X, Origin.Y, Origin.Z + Extent.Z + WDPing::MarkerLift);
	return true;
}
