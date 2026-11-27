// Copyright Epic Games, Inc. All Rights Reserved.

using UnrealBuildTool;

public class MultiFPS : ModuleRules
{
	public MultiFPS(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		// 모듈 루트 기준 include 허용 (예: "Player/WDPlayerState.h")
		PublicIncludePaths.Add(ModuleDirectory);
	
		PublicDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine", "InputCore", "EnhancedInput", "GameplayAbilities", "GameplayTags", "GameplayTasks", "AIModule", "NavigationSystem", "PhysicsCore", "AnimationCore", "UMG", "CommonUI", "DeveloperSettings", "Niagara" });

		// 따로 저장소에서 관리하는 재사용 플러그인(Plugins/): 사격 판정, 전술 핑
		PublicDependencyModuleNames.AddRange(new string[] { "WDHitRegistration", "WDTacticalPing" });

		PrivateDependencyModuleNames.AddRange(new string[] { "NetCore", "Slate", "SlateCore", "MoviePlayer", "EngineSettings", "CommonInput", "RenderCore", "RHI", "Chaos", "GeometryCollectionEngine", "FieldSystemEngine" });

		// Iris로 복제한다 (DefaultEngine.ini의 net.Iris.UseIrisReplication)
		SetupIrisSupport(Target);
		
		// 로컬 네트워크 게임용 세션 (OnlineSubsystemNull, DefaultEngine.ini)
		PrivateDependencyModuleNames.AddRange(new string[] { "OnlineSubsystem", "OnlineSubsystemUtils" });
	}
}
