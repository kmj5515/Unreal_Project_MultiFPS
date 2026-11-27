#include "WDPenetration.h"
#include "Components/PrimitiveComponent.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "WDSurfaceSettings.h"

namespace WDPenetration
{
	const FName ImpenetrableTag(TEXT("WDImpenetrable"));

	// 벽 반대쪽 면에서 이만큼(cm) 지난 곳에서 탄을 다시 시작해, 같은 면에 다시 맞지 않게 한다
	constexpr float ExitNudge = 0.5f;

	float GetPenetrationScale(const FHitResult& Hit)
	{
		return FMath::Max(UWDSurfaceSettings::GetInfo(Hit.PhysMaterial.Get()).PenetrationScale, 0.05f);
	}

	bool FindWallExit(UPrimitiveComponent& Wall, const FVector& Entry, const FVector& Direction, float MaxThickness, FHitResult& OutExit)
	{
		if (MaxThickness <= 0.f || Wall.ComponentHasTag(ImpenetrableTag))
		{
			return false;
		}
		// 탄이 닿을 수 있는 가장 깊은 지점에서 되짚는다. 벽 안에서 시작하면 면을 못 찾으므로 너무 두껍다고 본다
		FCollisionQueryParams Params(SCENE_QUERY_STAT(WDWallExit), true);
		Params.bReturnPhysicalMaterial = true;
		return Wall.LineTraceComponent(OutExit, Entry + Direction * MaxThickness, Entry, Params);
	}

	FHitResult TraceBullet(const UWorld& World, const AActor* Shooter, const FWDBulletTraceParams& BulletParams, const FVector& Start, const FVector& Direction,
		TArray<FHitResult>* OutWallHits)
	{
		const FVector End = Start + Direction * BulletParams.Range;
		FCollisionQueryParams Params(SCENE_QUERY_STAT(WDBulletTrace), true, Shooter);
		Params.bReturnPhysicalMaterial = true;

		float DepthLeft = BulletParams.PenetrationDepth;
		FVector From = Start;
		FHitResult Hit;
		for (int32 Wall = 0; ; ++Wall)
		{
			const bool bHit = BulletParams.TraceRadius > 0.f
				? World.SweepSingleByChannel(Hit, From, End, FQuat::Identity, BulletParams.TraceChannel, FCollisionShape::MakeSphere(BulletParams.TraceRadius), Params)
				: World.LineTraceSingleByChannel(Hit, From, End, BulletParams.TraceChannel, Params);
			if (!bHit)
			{
				Hit = FHitResult(nullptr, nullptr, End, Direction);
				break;
			}

			// 관통력은 재질 배율을 곱한 두께로 줄어든다: 물렁한 재질은 같은 관통력으로 더 두껍게 뚫는다
			FHitResult Exit;
			UPrimitiveComponent* WallComponent = Hit.GetComponent();
			const bool bWall = !Cast<APawn>(Hit.GetActor());
			const float Scale = GetPenetrationScale(Hit);
			if (!bWall || Wall >= MaxWalls || !WallComponent || !FindWallExit(*WallComponent, Hit.ImpactPoint, Direction, DepthLeft / Scale, Exit))
			{
				break;
			}
			if (OutWallHits)
			{
				OutWallHits->Add(Hit);
				OutWallHits->Add(Exit);
			}
			DepthLeft -= FVector::Dist(Hit.ImpactPoint, Exit.ImpactPoint) * Scale;
			From = Exit.ImpactPoint + Direction * ExitNudge;
		}
		Hit.TraceStart = Start;
		Hit.TraceEnd = End;
		return Hit;
	}

	bool MeasureWalls(const UWorld& World, const AActor* Shooter, const AActor* Target, const FVector& Start, const FVector& End, float MaxThickness, float& OutThickness)
	{
		OutThickness = 0.f;
		const FVector Direction = (End - Start).GetSafeNormal();
		FCollisionQueryParams Params(SCENE_QUERY_STAT(WDWallCheck), true, Shooter);
		Params.AddIgnoredActor(Target);
		Params.bReturnPhysicalMaterial = true;
		const FCollisionObjectQueryParams WorldOnly(FCollisionObjectQueryParams::InitType::AllStaticObjects);

		FVector From = Start;
		for (int32 Wall = 0; ; ++Wall)
		{
			FHitResult Hit;
			if (!World.LineTraceSingleByObjectType(Hit, From, End, WorldOnly, Params))
			{
				return true;
			}
			FHitResult Exit;
			UPrimitiveComponent* WallComponent = Hit.GetComponent();
			const float Scale = GetPenetrationScale(Hit);
			if (Wall >= MaxWalls || !WallComponent || !FindWallExit(*WallComponent, Hit.ImpactPoint, Direction, (MaxThickness - OutThickness) / Scale, Exit))
			{
				return false;
			}
			OutThickness += FVector::Dist(Hit.ImpactPoint, Exit.ImpactPoint) * Scale;
			From = Exit.ImpactPoint + Direction * ExitNudge;
		}
	}
}
