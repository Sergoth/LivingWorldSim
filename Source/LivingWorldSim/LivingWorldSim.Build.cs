// Copyright Epic Games, Inc. All Rights Reserved.

using UnrealBuildTool;

public class LivingWorldSim : ModuleRules
{
	public LivingWorldSim(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
	
		PublicDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine", "InputCore", "EnhancedInput", "GameplayTags", "DeveloperSettings" });

		PrivateDependencyModuleNames.AddRange(new string[] { "AssetRegistry" });

		// Planner, execution, orchestration, state, and integration tests live under
		// Private/Tests and compile when WITH_DEV_AUTOMATION_TESTS is enabled.

		// Uncomment if you are using Slate UI
		// PrivateDependencyModuleNames.AddRange(new string[] { "Slate", "SlateCore" });
		
		// Uncomment if you are using online features
		// PrivateDependencyModuleNames.Add("OnlineSubsystem");

		// To include OnlineSubsystemSteam, add it to the plugins section in your uproject file with the Enabled attribute set to true
	}
}
