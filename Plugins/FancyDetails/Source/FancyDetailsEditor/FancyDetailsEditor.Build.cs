// Copyright Epic Games, Inc. All Rights Reserved.

using UnrealBuildTool;

public class FancyDetailsEditor : ModuleRules
{
	public FancyDetailsEditor(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = ModuleRules.PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(
			new string[]
			{
				"Core",
				"CoreUObject",
				"Engine",
				"Slate",
				"SlateCore",
				"FancyDetailsCore",
			}
		);

		PrivateDependencyModuleNames.AddRange(
			new string[]
			{
				"UnrealEd",
				"PropertyEditor",
				"ToolMenus",
				"InputCore",
				"AssetRegistry",
				"ContentBrowser",
				"GameplayTags",
				"DirectoryWatcher",
			}
		);
	}
}
