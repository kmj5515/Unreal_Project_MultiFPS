#pragma once

#include "CoreMinimal.h"
#include "Engine/EngineTypes.h"
#include "Engine/HitResult.h"

class AActor;
class UPrimitiveComponent;
class UWorld;

/** 탄 하나의 추적 조건. 무기 클래스 대신 이 값만 받아 어떤 무기 구조에도 붙일 수 있다. */
struct FWDBulletTraceParams
{
	/** 사거리(cm). */
	float Range = 10000.f;

	/** 관통력(cm). 표면 배율을 곱한 두께 합계로 깎인다. 0이면 첫 벽에서 멈춘다. */
	float PenetrationDepth = 0.f;

	/** 0보다 크면 이 반지름(cm)의 구로 쓸고, 아니면 선으로 추적한다. */
	float TraceRadius = 0.f;

	/** 폰은 막고 벽은 막는 무기 전용 채널. 프로젝트가 정한다. */
	ECollisionChannel TraceChannel = ECC_Visibility;
};

/** 벽 관통 탄 추적. 클라이언트 추적, 서버 재검증, 다른 머신의 연출 재추적이 모두 같은 함수를 써서 결과가 같다. */
namespace WDPenetration
{
	/** 탄 하나가 통과하는 최대 벽 수. */
	constexpr int32 MaxWalls = 3;

	/** 아무리 얇아도 어떤 탄도 통과하지 못하는 벽의 컴포넌트 태그. 예: 설치된 방어벽. */
	WDHITREGISTRATION_API extern const FName ImpenetrableTag;

	/** Hit이 맞은 표면의 관통 배율(UWDSurfaceSettings). 트레이스가 물리 재질을 돌려줘야 한다. */
	WDHITREGISTRATION_API float GetPenetrationScale(const FHitResult& Hit);

	/**
	 * 탄이 Entry에서 부딪힌 Wall의 Direction 쪽 반대면(ImpactPoint, 바깥을 향한 ImpactNormal). 그 자리 두께가 MaxThickness보다 크거나
	 * 관통 불가(ImpenetrableTag)면 false. Wall 자체만 추적한다.
	 */
	WDHITREGISTRATION_API bool FindWallExit(UPrimitiveComponent& Wall, const FVector& Entry, const FVector& Direction, float MaxThickness, FHitResult& OutExit);

	/**
	 * 탄 하나를 Start에서 Direction으로 추적하며, 폰이 아닌 것은 PenetrationDepth까지 통과한다.
	 * 벽마다 두께에 표면 관통 배율을 곱해 관통력을 쓴다.
	 * 결과는 처음 맞은 폰, 탄을 막은 벽, 또는 사거리 끝의 빗나감(bBlockingHit false)이다.
	 * TraceStart와 TraceEnd는 항상 탄 전체의 것(Start, 사거리 끝)이라 빗나감도 다른 머신이 다시 추적할 수 있다.
	 * OutWallHits가 있으면 뚫고 지나간 벽마다 들어간 곳과 나온 곳을 차례로 더한다(탄흔 연출용, 판정에는 안 씀).
	 */
	WDHITREGISTRATION_API FHitResult TraceBullet(const UWorld& World, const AActor* Shooter, const FWDBulletTraceParams& Params, const FVector& Start, const FVector& Direction,
		TArray<FHitResult>* OutWallHits = nullptr);

	/**
	 * 서버: Start와 End 사이 레벨 지오메트리(스태틱 오브젝트)의 총 두께(표면 관통 배율을 곱한 값). Target은 제외하고, 탄이 지나갈 때처럼 잰다.
	 * 클라이언트가 보고한 명중이 서버 지형에서도 뚫리는지 확인하는 데 쓴다. 벽 하나가 MaxThickness보다 두껍거나 MaxWalls보다 많으면 false.
	 */
	WDHITREGISTRATION_API bool MeasureWalls(const UWorld& World, const AActor* Shooter, const AActor* Target, const FVector& Start, const FVector& End, float MaxThickness, float& OutThickness);
}
