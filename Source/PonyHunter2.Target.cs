// Copyright Epic Games, Inc. All Rights Reserved.

using UnrealBuildTool;
using System.Collections.Generic;

public class PonyHunter2Target : TargetRules
{
	public PonyHunter2Target(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Game;
		DefaultBuildSettings = BuildSettingsVersion.V8;
		IncludeOrderVersion = EngineIncludeOrderVersion.Unreal5_8;
		ExtraModuleNames.Add("PonyHunter2");

		// Build the game with only the plugins the .uproject enables, instead of every engine plugin that is
		// on by default (about 150, nearly all unused by this 2D game). The editor target keeps them all.
		bAllowEnginePluginsEnabledByDefault = false;
	}
}
