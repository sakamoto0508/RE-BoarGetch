#include "Framework/Application/SlateApplication.h"
#include "Framework/Docking/TabManager.h"
#include "Modules/ModuleManager.h"
#include "SACFCameraTuningPanel.h"
#include "WorkspaceMenuStructure.h"
#include "WorkspaceMenuStructureModule.h"
#include "Widgets/Docking/SDockTab.h"

#define LOCTEXT_NAMESPACE "ActionCameraFrameworkEditor"

/**
 * Action Camera Framework の Editor モジュール（README の調整・検証の章）。
 *
 * - 「ACF Camera Tuning」タブ（Window > Developer Tools > Debug）: 実行時の調整 API（ACFCameraTuning.h）を通して、PIE の
 *   プレイヤーのカメラを編集する。Editor 専用で、Runtime のモジュールはこれに依存しない。
 * - プリセットとシーケンスは標準の Data Asset エディタで作り、UACFCameraPreset::IsDataValid / UACFCameraSequence::IsDataValid
 *   で確認する（実装は Runtime モジュールの ACFCameraPresetValidation で共有し、WITH_EDITOR のときだけ）。
 * - Editor 専用のモジュールが必要なテスト（Data Validation、Asset Registry、PIE）。
 */
class FActionCameraFrameworkEditorModule : public IModuleInterface
{
public:
	static inline const FName TuningTabName = TEXT("ACFCameraTuning");

	virtual void StartupModule() override
	{
		if (!FSlateApplication::IsInitialized())
		{
			return; // Slate が無い（コマンドレットなど）ときは UI を登録しない
		}
		FGlobalTabmanager::Get()->RegisterNomadTabSpawner(TuningTabName, FOnSpawnTab::CreateStatic(&FActionCameraFrameworkEditorModule::SpawnTuningTab))
			.SetDisplayName(LOCTEXT("TuningTab", "ACF Camera Tuning"))
			.SetTooltipText(LOCTEXT("TuningTabTip", "Tune the Action Camera Framework camera of a PIE player (the preset assets are not changed)."))
			.SetGroup(WorkspaceMenu::GetMenuStructure().GetDeveloperToolsDebugCategory());
		bRegistered = true;
	}

	virtual void ShutdownModule() override
	{
		if (bRegistered && FSlateApplication::IsInitialized())
		{
			FGlobalTabmanager::Get()->UnregisterNomadTabSpawner(TuningTabName);
		}
	}

private:
	static TSharedRef<SDockTab> SpawnTuningTab(const FSpawnTabArgs& Args)
	{
		return SNew(SDockTab).TabRole(ETabRole::NomadTab)[SNew(SACFCameraTuningPanel)];
	}

	bool bRegistered = false;
};

IMPLEMENT_MODULE(FActionCameraFrameworkEditorModule, ActionCameraFrameworkEditor)

#undef LOCTEXT_NAMESPACE
