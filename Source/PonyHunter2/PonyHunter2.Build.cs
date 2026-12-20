// Copyright Epic Games, Inc. All Rights Reserved.
// Portions Copyright Sylvain Michel René Nowé 2026

using UnrealBuildTool;

public class PonyHunter2 : ModuleRules
{
	public PonyHunter2(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
	
		PublicDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine", "InputCore", "EnhancedInput", "Paper2D" });

		PrivateDependencyModuleNames.AddRange(new string[] { "ProceduralMeshComponent", "Slate", "SlateCore", "RHI", "ApplicationCore" });

		// Reading texture source pixels, to bake the horse hit masks in the editor.
		if (Target.bBuildEditor)
		{
			PrivateDependencyModuleNames.Add("ImageCore");
		}

		// Uncomment if you are using Slate UI
		// PrivateDependencyModuleNames.AddRange(new string[] { "Slate", "SlateCore" });
		
		// Uncomment if you are using online features
		// PrivateDependencyModuleNames.Add("OnlineSubsystem");

		// To include OnlineSubsystemSteam, add it to the plugins section in your uproject file with the Enabled attribute set to true
	}
}
