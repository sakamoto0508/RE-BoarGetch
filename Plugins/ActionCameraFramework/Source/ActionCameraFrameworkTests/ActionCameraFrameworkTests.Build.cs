using UnrealBuildTool;

// Core と Sequencer のモジュールの自動テストと、そのテスト専用のクラス（テスト用の Camera Shake、Sequencer の受け取り側・確認用の
// Modifier・テスト用の PlayerCameraManager、テスト環境）。
// .uplugin では Type DeveloperTool: Editor と Debug / Development のゲームのターゲットでビルドし（テストは -game でも動く）、
// Test / Shipping ではビルドしない。ActionCameraFramework / ActionCameraFrameworkSequencer はこのモジュールに依存しない。
// このモジュールはそれらの公開した API だけを使う。
public class ActionCameraFrameworkTests : ModuleRules
{
	public ActionCameraFrameworkTests(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		PrivateDependencyModuleNames.AddRange(new[]
		{
			"Core", "CoreUObject", "Engine", "DeveloperSettings",
			"ActionCameraFramework", "ActionCameraFrameworkSequencer", "ActionCameraFrameworkLevel", "ActionCameraFrameworkTransitions",
			"Slate", "SlateCore", "UMG", "RHI", "RenderCore",
			"LevelSequence", "MovieScene", "MovieSceneTracks",
		});
	}
}
