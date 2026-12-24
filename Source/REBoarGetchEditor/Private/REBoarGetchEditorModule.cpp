#include "DataSync/BoarTuningCommands.h"
#include "Modules/ModuleManager.h"

/** Editor専用機能の登録と解除を行う。 */
class FREBoarGetchEditorModule : public IModuleInterface
{
public:
	virtual void StartupModule() override { TuningCommands.Register(); }
	virtual void ShutdownModule() override { TuningCommands.Unregister(); }

private:
	/** ボア調整値を同期するメニューとコマンド。 */
	FBoarTuningCommands TuningCommands;
};

IMPLEMENT_MODULE(FREBoarGetchEditorModule, REBoarGetchEditor)
