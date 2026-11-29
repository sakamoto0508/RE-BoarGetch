using UnrealBuildTool;

// 画面・レベルの遷移（README の Transition の章）。Engine のモジュールにだけ依存する独立した Runtime のモジュール:
// カメラの Core（ActionCameraFramework）を使わないので、ゲームはカメラの要求なしで遷移を使え、Core もこのモジュールを知らない。
// MoviePlayer は実行時には任意（スタンドアロン・パッケージ版のブロッキングの OpenLevel の間のロード画面。
// UACFTransitionSettings::bUseMoviePlayerDuringLoad）。
public class ActionCameraFrameworkTransitions : ModuleRules
{
	public ActionCameraFrameworkTransitions(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new[] { "Core", "CoreUObject", "Engine", "DeveloperSettings", "SlateCore", "Slate" });
		PrivateDependencyModuleNames.AddRange(new[] { "RenderCore", "RHI", "MoviePlayer", "ApplicationCore" });
	}
}
