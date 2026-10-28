// Copyright Epic Games, Inc. All Rights Reserved.

using UnrealBuildTool;

public class MultiFPS : ModuleRules
{
	public MultiFPS(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		// Allow includes relative to the module root, e.g. "Player/WDPlayerState.h"
		PublicIncludePaths.Add(ModuleDirectory);
	
		PublicDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine", "InputCore", "EnhancedInput", "GameplayAbilities", "GameplayTags", "GameplayTasks", "AIModule", "NavigationSystem", "ChaosVehicles", "PhysicsCore", "AnimationCore", "UMG", "CommonUI", "DeveloperSettings", "Niagara" });

		PrivateDependencyModuleNames.AddRange(new string[] { "NetCore", "Slate", "SlateCore", "CommonInput", "RenderCore", "RHI", "Chaos", "GeometryCollectionEngine", "FieldSystemEngine" });

		// Replicates through Iris (net.Iris.UseIrisReplication in DefaultEngine.ini)
		SetupIrisSupport(Target);
		
		// Uncomment if you are using online features
		// PrivateDependencyModuleNames.Add("OnlineSubsystem");

		// To include OnlineSubsystemSteam, add it to the plugins section in your uproject file with the Enabled attribute set to true
	}
}
