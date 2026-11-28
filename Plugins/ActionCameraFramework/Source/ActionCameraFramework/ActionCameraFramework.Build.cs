using UnrealBuildTool;

public class ActionCameraFramework : ModuleRules
{
	public ActionCameraFramework(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		// Runtime は Editor のモジュールに依存してはいけない（README.md を参照）。
		PublicDependencyModuleNames.AddRange(new[] { "Core", "CoreUObject", "Engine" });
		PrivateDependencyModuleNames.AddRange(new[] { "DeveloperSettings" });
	}
}
