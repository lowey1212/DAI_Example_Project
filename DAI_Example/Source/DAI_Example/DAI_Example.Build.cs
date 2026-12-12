// Fill out your copyright notice in the Description page of Project Settings.

using UnrealBuildTool;

public class DAI_Example : ModuleRules
{
	public DAI_Example(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		SetupIrisSupport(Target);
		PrivateDependencyModuleNames.Add("AnimGraphRuntime");
	
		PublicDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine", "InputCore", "UMG", "GameplayCameras" });

		PrivateDependencyModuleNames.AddRange(new string[] { "DAI", "Niagara", "MotionWarping", "PoseSearch", "PhysicsControl", "GameplayAbilities", "GameplayTasks", "GameplayTags", "PhysicsCore", "ClothingSystemRuntimeInterface", "Slate", "SlateCore", "Landscape", "EnhancedInput", "Mover" });

		// Uncomment if you are using Slate UI
		// PrivateDependencyModuleNames.AddRange(new string[] { "Slate", "SlateCore" });
		
		// Uncomment if you are using online features
		// PrivateDependencyModuleNames.Add("OnlineSubsystem");

		// To include OnlineSubsystemSteam, add it to the plugins section in your uproject file with the Enabled attribute set to true
	}
}
