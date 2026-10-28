// Copyright Epic Games, Inc. All Rights Reserved.

using UnrealBuildTool;

public class MultiFPS : ModuleRules
{
	public MultiFPS(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		// Allow includes relative to the module root, e.g. "Player/WDPlayerState.h"
		PublicIncludePaths.Add(ModuleDirectory);
	
		PublicDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine", "InputCore", "EnhancedInput", "GameplayAbilities", "GameplayTags", "GameplayTasks", "AIModule", "NavigationSystem", "PhysicsCore", "AnimationCore", "UMG", "CommonUI", "DeveloperSettings", "Niagara" });

		PrivateDependencyModuleNames.AddRange(new string[] { "NetCore", "Slate", "SlateCore", "CommonInput", "RenderCore", "RHI", "Chaos", "GeometryCollectionEngine", "FieldSystemEngine" });

		// Replicates through Iris (net.Iris.UseIrisReplication in DefaultEngine.ini)
		SetupIrisSupport(Target);
		
		// Sessions for the games on the local network (OnlineSubsystemNull, DefaultEngine.ini)
		PrivateDependencyModuleNames.AddRange(new string[] { "OnlineSubsystem", "OnlineSubsystemUtils" });
	}
}
