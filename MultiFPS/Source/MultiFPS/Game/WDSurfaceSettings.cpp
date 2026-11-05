// Copyright Epic Games, Inc. All Rights Reserved.

#include "Game/WDSurfaceSettings.h"
#include "PhysicalMaterials/PhysicalMaterial.h"

UWDSurfaceSettings::UWDSurfaceSettings()
{
	// 관통 배율: 무기 관통력(PenetrationDepth, 소총 50cm)을 기준으로 얇은 나무 · 회벽은 잘 뚫리고 모래주머니 · 흙은 거의 막는다
	auto Add = [this](EPhysicalSurface Surface, float PenetrationScale)
	{
		FWDSurfaceInfo& Info = Surfaces.Add(Surface);
		Info.PenetrationScale = PenetrationScale;
	};
	Add(WDSurfaces::Concrete, 1.f);
	Add(WDSurfaces::Plaster, 0.6f);
	Add(WDSurfaces::Wood, 0.5f);
	Add(WDSurfaces::Metal, 1.5f);
	Add(WDSurfaces::Sandbag, 2.f);
	Add(WDSurfaces::Dirt, 2.5f);
}

const FWDSurfaceInfo& UWDSurfaceSettings::GetInfo(const UPhysicalMaterial* Material)
{
	const UWDSurfaceSettings* Settings = GetDefault<UWDSurfaceSettings>();
	const FWDSurfaceInfo* Info = Settings->Surfaces.Find(UPhysicalMaterial::DetermineSurfaceType(Material));
	return Info ? *Info : Settings->Default;
}

#if WITH_EDITOR
void UWDSurfaceSettings::SetSurfaceType(UPhysicalMaterial* Material, int32 SurfaceIndex)
{
	if (Material && SurfaceIndex >= 0 && SurfaceIndex < SurfaceType_Max)
	{
		Material->Modify();
		Material->SurfaceType = static_cast<EPhysicalSurface>(SurfaceIndex);
	}
}
#endif
