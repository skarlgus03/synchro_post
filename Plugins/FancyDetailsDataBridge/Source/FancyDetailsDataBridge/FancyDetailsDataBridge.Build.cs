// Copyright Epic Games, Inc. All Rights Reserved.

using UnrealBuildTool;

public class FancyDetailsDataBridge : ModuleRules
{
	public FancyDetailsDataBridge(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = ModuleRules.PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(
			new string[]
			{
				"Core",
				"CoreUObject",
				"Engine",
				"FancyDetailsCore",
				"FancyDetailsExport",
				"DataBridge",
			}
		);

		PrivateDependencyModuleNames.AddRange(
			new string[]
			{
				"Json",
				"Slate",
				"SlateCore",
				"InputCore",
				"ToolMenus",
				"UnrealEd",
				"AssetRegistry",
				"DesktopPlatform",
				"FancyDetailsEditor",
			}
		);
	}
}
