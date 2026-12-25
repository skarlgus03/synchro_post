// Copyright Epic Games, Inc. All Rights Reserved.

using UnrealBuildTool;

public class FancyDetailsPreview3D : ModuleRules
{
	public FancyDetailsPreview3D(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = ModuleRules.PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(
			new string[]
			{
				"Core",
				"CoreUObject",
				"Engine",
				"FancyDetailsCore",
				"Slate",
				"SlateCore",
			}
		);

		PrivateDependencyModuleNames.AddRange(
			new string[]
			{
				"AdvancedPreviewScene",
				"InputCore",
				"RenderCore",
				"UnrealEd",
			}
		);
	}
}
