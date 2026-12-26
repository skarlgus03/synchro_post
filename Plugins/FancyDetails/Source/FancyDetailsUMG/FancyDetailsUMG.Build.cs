// Copyright Epic Games, Inc. All Rights Reserved.

using UnrealBuildTool;

public class FancyDetailsUMG : ModuleRules
{
	public FancyDetailsUMG(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = ModuleRules.PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(
			new string[]
			{
				"Core",
				"CoreUObject",
				"EditorSubsystem",
				"Engine",
				"FancyDetailsCore",
				"ScriptableEditorWidgets",
				"Slate",
				"SlateCore",
				"UMG",
			}
		);

		PrivateDependencyModuleNames.AddRange(
			new string[]
			{
				"Blutility",
				"InputCore",
				"LevelEditor",
				"PropertyEditor",
				"UMGEditor",
				"UnrealEd",
			}
		);
	}
}
