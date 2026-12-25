using UnrealBuildTool;

public class REBoarGetchEditor : ModuleRules
{
	public REBoarGetchEditor(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		PrivateDependencyModuleNames.AddRange(new[] {
			"Core", "CoreUObject", "Engine", "UnrealEd", "Slate", "SlateCore", "ToolMenus", "MessageLog", "AssetRegistry", "UMG", "UMGEditor", "REBoarGetch" });
	}
}
