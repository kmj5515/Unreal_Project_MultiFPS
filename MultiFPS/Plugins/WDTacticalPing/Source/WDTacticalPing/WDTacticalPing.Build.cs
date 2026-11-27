using UnrealBuildTool;

public class WDTacticalPing : ModuleRules
{
	public WDTacticalPing(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		// AIModule: FGenericTeamId(팀 구분은 엔진 표준 인터페이스로 한다)
		PublicDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine", "AIModule" });
		PrivateDependencyModuleNames.AddRange(new string[] { "NetCore" });

		// 핑은 RPC로 오가므로 Iris를 쓰는 프로젝트에서도 복제되게 한다
		SetupIrisSupport(Target);
	}
}
