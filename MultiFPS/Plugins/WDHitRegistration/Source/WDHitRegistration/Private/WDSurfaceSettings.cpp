#include "WDSurfaceSettings.h"
#include "PhysicalMaterials/PhysicalMaterial.h"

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
