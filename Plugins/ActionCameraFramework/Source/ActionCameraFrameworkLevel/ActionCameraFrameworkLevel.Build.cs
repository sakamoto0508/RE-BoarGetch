using UnrealBuildTool;

// レベルデザインの Actor（カメラゾーン）。Core の要求の API を使う。Core のモジュール（ActionCameraFramework）は
// このモジュールを参照しない（README のカメラゾーンの章）。
public class ActionCameraFrameworkLevel : ModuleRules
{
	public ActionCameraFrameworkLevel(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new[] { "Core", "CoreUObject", "Engine", "DeveloperSettings", "ActionCameraFramework" });
	}
}
