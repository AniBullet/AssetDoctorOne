// Copyright Bullet.S. MIT License.

using System.IO;
using UnrealBuildTool;

public class AssetDoctorOne : ModuleRules
{
	public AssetDoctorOne(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = ModuleRules.PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core",
			"CoreUObject",
			"Engine",
			"DeveloperSettings",
		});

		PrivateDependencyModuleNames.AddRange(new string[]
		{
			"ApplicationCore",
			"AssetRegistry",
			"AssetTools",
			"BlueprintGraph",
			"ClassViewer",
			"ContentBrowser",
			"ContentBrowserData",
			"InputCore",
			"Json",
			"Projects",
			"RenderCore", // the screenshot test (Tests/AssetDoctorUiShotTests.cpp): FlushRenderingCommands
			"RHI", // the screenshot test skips itself under GUsingNullRHI
			"Settings",
			"Slate",
			"SourceControl",
			"SlateCore",
			"ToolMenus",
			"UMG", // the screenshot test: FWidgetRenderer
			"UnrealEd",
			"WorkspaceMenuStructure",
		});

		// UE 5.8+ ships an MCP server plugin. Its headers only, never linked: the tools are registered when the project has it enabled,
		// and a project without it loads this plugin unchanged.
		bool bWithMcp = File.Exists(Path.Combine(EngineDirectory, "Plugins", "Experimental", "ModelContextProtocol", "ModelContextProtocol.uplugin"));
		if (bWithMcp)
		{
			PrivateIncludePathModuleNames.Add("ModelContextProtocol");
			PrivateDependencyModuleNames.Add("JsonUtilities");
		}
		PrivateDefinitions.Add("WITH_ASSETDOCTOR_MCP=" + (bWithMcp ? "1" : "0"));
	}
}
