// Copyright Epic Games, Inc. All Rights Reserved.

using UnrealBuildTool;

public class FancyDetailsExport : ModuleRules
{
	public FancyDetailsExport(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = ModuleRules.PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(
			new string[]
			{
				"Core",
				"CoreUObject",
				"Engine",
				"Json",
				"FancyDetailsCore",
			}
		);

		PrivateDependencyModuleNames.AddRange(
			new string[]
			{
				"UnrealEd",
				"AssetRegistry",
				"ImageCore",
				"SlateCore",
				"RHI",
			}
		);
	}
}
