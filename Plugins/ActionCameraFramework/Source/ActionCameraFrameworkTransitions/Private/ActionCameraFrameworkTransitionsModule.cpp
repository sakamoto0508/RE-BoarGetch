#include "ACFTransitionSampleDirector.h"
#include "ACFTransitionSettings.h"
#include "Modules/ModuleManager.h"

UACFTransitionProjectSettings::UACFTransitionProjectSettings()
{
	TransitionMaterial = FSoftObjectPath(TEXT("/ActionCameraFramework/Transitions/M_ACFTransition.M_ACFTransition"));
}

/**
 * 画面・レベルの遷移（README の Transition の章）の Runtime モジュール。Engine のモジュールにだけ依存する（カメラの Core には依存しない）。
 * サンプルのコンソールコマンド（ACF.Transition.*）は ACFTransitionCommands.cpp にある（Shipping には入らない）。
 */
class FActionCameraFrameworkTransitionsModule : public IModuleInterface
{
public:
	virtual void StartupModule() override
	{
		AACFTransitionSampleDirector::RegisterCommandLineBootstrap();
	}
};

IMPLEMENT_MODULE(FActionCameraFrameworkTransitionsModule, ActionCameraFrameworkTransitions)
