// Copyright Epic Games, Inc. All Rights Reserved.

#include "AI/WDNavGapCheck.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerStart.h"
#include "NavigationSystem.h"
#include "NavMesh/RecastNavMesh.h"
#include "MultiFPS.h"

namespace WDNavGapCheck
{
	// 캡슐 바닥을 바닥에서 이만큼 띄워 경사 · 계단 한 단(26cm) 턱과 겹치지 않게 한다(cm). 무릎 높이 소품(42cm~)은 여전히 걸린다
	constexpr float FloorClearance = 30.f;
	// 폴리곤 안을 이 간격(cm) 격자로 본다. 몇 cm 틈의 내비 띠는 큰 폴리곤 한쪽 끝일 때가 많아 가운데만 보면 놓친다
	constexpr float SampleSpacing = 20.f;
	// 내비 높이에서 이만큼 위부터 아래로 진짜 바닥을 찾는다(cm). 계단은 내비가 비스듬한 판이라 단 위보다 최대 한 단(26cm)
	// 낮다. 무릎 높이 소품(42cm~)은 이보다 높아 선이 그 안에서 시작해 맞지 않고, 내비 높이 그대로 재서 걸린다
	constexpr float FloorSearchHeight = 30.f;

	// 볼록 폴리곤(부채꼴 삼각형) 안의 격자 점. 높이는 꼭짓점 평면이라 대략값
	void SamplePolygon(const TArray<FVector>& Verts, float Spacing, TArray<FVector>& OutPoints)
	{
		for (int32 Index = 1; Index + 1 < Verts.Num(); ++Index)
		{
			const FVector& A = Verts[0];
			const FVector& B = Verts[Index];
			const FVector& C = Verts[Index + 1];
			const FBox2D Bounds(TArray<FVector2D>{ FVector2D(A), FVector2D(B), FVector2D(C) });
			const float StartX = FMath::GridSnap(Bounds.Min.X, Spacing) + Spacing * 0.5f;
			const float StartY = FMath::GridSnap(Bounds.Min.Y, Spacing) + Spacing * 0.5f;
			for (float X = StartX; X < Bounds.Max.X; X += Spacing)
			{
				for (float Y = StartY; Y < Bounds.Max.Y; Y += Spacing)
				{
					const FVector Bary = FMath::GetBaryCentric2D(FVector(X, Y, 0.f), FVector(A.X, A.Y, 0.f), FVector(B.X, B.Y, 0.f), FVector(C.X, C.Y, 0.f));
					if (Bary.X >= 0.f && Bary.Y >= 0.f && Bary.Z >= 0.f)
					{
						OutPoints.Add(A * Bary.X + B * Bary.Y + C * Bary.Z);
					}
				}
			}
		}
	}
}

TArray<FVector> UWDNavGapCheck::FindBlockedNavPoints(const UObject* WorldContext, float RadiusScale)
{
	TArray<FVector> Blocked;
	UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	UNavigationSystemV1* NavSys = World ? UNavigationSystemV1::GetCurrent(World) : nullptr;
	const ARecastNavMesh* NavMesh = NavSys ? Cast<ARecastNavMesh>(NavSys->GetDefaultNavDataInstance(FNavigationSystem::DontCreate)) : nullptr;
	if (!NavMesh)
	{
		UE_LOGF(LogMultiFPS, Warning, "Nav gap check: no Recast navmesh in this world");
		return Blocked;
	}

	const float Radius = NavMesh->AgentRadius * RadiusScale;
	const float HalfHeight = FMath::Max((NavMesh->AgentHeight - WDNavGapCheck::FloorClearance) * 0.5f, Radius);
	const FCollisionShape Capsule = FCollisionShape::MakeCapsule(Radius, HalfHeight);
	const FCollisionQueryParams Params(SCENE_QUERY_STAT(WDNavGapCheck), false);
	const FVector Lift(0.f, 0.f, WDNavGapCheck::FloorClearance + HalfHeight);
	const FVector FloorSearch(0.f, 0.f, WDNavGapCheck::FloorSearchHeight);
	auto IsBlocked = [&](const FVector& NavPoint)
	{
		FHitResult Hit;
		const FVector Floor = World->LineTraceSingleByChannel(Hit, NavPoint + FloorSearch, NavPoint - FloorSearch, ECC_Pawn, Params)
			? Hit.ImpactPoint : NavPoint;
		return World->OverlapBlockingTestByChannel(Floor + Lift, FQuat::Identity, ECC_Pawn, Capsule, Params);
	};

	// 경기에서 갈 수 있는 곳만 본다: 막힌 건물 속 같은 고립된 내비 조각은 봇이 들어가지 않아 끼일 일이 없다
	const FSharedConstNavQueryFilter Filter = NavMesh->GetDefaultQueryFilter();
	TArray<FVector> Starts;
	for (TActorIterator<APlayerStart> It(World); It; ++It)
	{
		FNavLocation Projected;
		if (NavSys->ProjectPointToNavigation(It->GetActorLocation(), Projected, FVector(100.f, 100.f, 300.f), NavMesh))
		{
			Starts.Add(Projected.Location);
		}
	}
	auto IsReachable = [&](const FVector& Point)
	{
		return Starts.IsEmpty() || Starts.ContainsByPredicate([&](const FVector& Start)
		{
			return NavSys->TestPathSync(FPathFindingQuery(nullptr, *NavMesh, Start, Point, Filter));
		});
	};

	TArray<FNavTileRef> Tiles;
	NavMesh->GetAllNavMeshTiles(Tiles);
	TArray<FNavPoly> Polys;
	TArray<FVector> Verts;
	TArray<FVector> Samples;
	TArray<FVector> PolyBlocked;
	int32 NumPolys = 0;
	int32 NumSamples = 0;
	int32 NumUnreachable = 0;
	for (const FNavTileRef& Tile : Tiles)
	{
		Polys.Reset();
		NavMesh->GetPolysInTile(Tile, Polys);
		NumPolys += Polys.Num();
		for (const FNavPoly& Poly : Polys)
		{
			Verts.Reset();
			Samples.Reset();
			PolyBlocked.Reset();
			NavMesh->GetPolyVerts(Poly.Ref, Verts);
			Samples.Add(Poly.Center);
			WDNavGapCheck::SamplePolygon(Verts, WDNavGapCheck::SampleSpacing, Samples);
			NumSamples += Samples.Num();
			for (FVector& Sample : Samples)
			{
				// 꼭짓점 평면은 계단 · 단상 가장자리에서 실제 표면과 수십 cm 어긋난다. 세부 메시 높이로 맞춘다
				NavMesh->GetClosestPointOnPoly(Poly.Ref, Sample, Sample);
				if (IsBlocked(Sample))
				{
					PolyBlocked.Add(Sample);
				}
			}
			// 길 찾기는 비싸서 막힌 점이 있는 폴리곤만, 폴리곤마다 한 번
			if (!PolyBlocked.IsEmpty())
			{
				if (IsReachable(Poly.Center))
				{
					Blocked.Append(PolyBlocked);
				}
				else
				{
					++NumUnreachable;
				}
			}
		}
	}
	UE_LOGF(LogMultiFPS, Log, "Nav gap check: %d polys in %d tiles, %d samples, %d blocked points, %d unreachable polys skipped, %d player starts (capsule r %.0f, half height %.0f)",
		NumPolys, Tiles.Num(), NumSamples, Blocked.Num(), NumUnreachable, Starts.Num(), Radius, HalfHeight);
	return Blocked;
}

bool UWDNavGapCheck::IsNavigationBuilding(const UObject* WorldContext)
{
	UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	UNavigationSystemV1* NavSys = World ? UNavigationSystemV1::GetCurrent(World) : nullptr;
	return NavSys && NavSys->IsNavigationBuildInProgress();
}
