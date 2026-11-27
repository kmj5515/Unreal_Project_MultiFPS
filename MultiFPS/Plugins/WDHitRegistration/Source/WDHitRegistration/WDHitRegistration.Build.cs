using UnrealBuildTool;

public class WDHitRegistration : ModuleRules
{
	public WDHitRegistration(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine", "PhysicsCore", "DeveloperSettings" });
	}
}
