// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

class AActor;
class UMaterialInterface;
class UStaticMesh;
class UStaticMeshComponent;

namespace WDAura
{
	/**
	 * 캐릭터 몸에 붙는 연출용 메시(충돌 · 그림자 없음)를 만들어 등록한다. 몸 메시(원점이 발, 웅크려도 바닥)에 붙고, 몸의 회전 · 크기는
	 * 따르지 않는다(재질이 월드 위쪽 · 로컬 cm 기준). Mesh나 Material이 없으면 null.
	 */
	UStaticMeshComponent* CreatePart(AActor& Owner, const TCHAR* Name, UStaticMesh* Mesh, UMaterialInterface* Material);
}
