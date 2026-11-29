using UnrealBuildTool;

// 遷移の Editor 側（README「Editor Preview」の章）: 「ACF Transition Preview」タブと、Editor 専用のテスト（プレビューのパネル、
// PIE でのレベル遷移）。Runtime のモジュールはこれに依存しない。
public class ActionCameraFrameworkTransitionsEditor : ModuleRules
{
	public ActionCameraFrameworkTransitionsEditor(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		PublicDependencyModuleNames.AddRange(new[] { "Core", "CoreUObject", "Engine" });
		PrivateDependencyModuleNames.AddRange(new[]
		{
			"ActionCameraFrameworkTransitions", "UnrealEd", "Slate", "SlateCore", "InputCore", "PropertyEditor",
			"WorkspaceMenuStructure", "AssetTools", "ContentBrowser", "AssetRegistry", "ToolMenus",
		});
	}
}
