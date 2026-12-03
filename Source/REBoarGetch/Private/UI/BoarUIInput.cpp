#include "UI/BoarUIInput.h"

#include "Framework/Application/NavigationConfig.h"
#include "Framework/Application/SlateApplication.h"

namespace
{
	/** エンジン既定の割り当てから、ゲームパッドの決定・戻るだけを BoarUIInput の割り当てへ置き換えた設定です。 */
	class FBoarUINavigationConfig : public FNavigationConfig
	{
	public:
		FBoarUINavigationConfig()
		{
			// プラットフォーム依存の決定・戻る（仮想キー）を外し、物理ボタンで指定し直します。Enter・Space・Escはそのままです。
			KeyActionRules.Remove(EKeys::Virtual_Gamepad_Accept.GetVirtualKey());
			KeyActionRules.Remove(EKeys::Virtual_Gamepad_Back.GetVirtualKey());
			KeyActionRules.Add(EKeys::Gamepad_FaceButton_Right, EUINavigationAction::Accept);
			KeyActionRules.Add(EKeys::Gamepad_FaceButton_Bottom, EUINavigationAction::Back);
		}
	};
}

void UBoarUIInputSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);

	// Slateの無い実行（Commandlet・サーバー）では何もしません。
	if (!FSlateApplication::IsInitialized())
		return;

	FSlateApplication& Slate = FSlateApplication::Get();
	PreviousConfig = Slate.GetNavigationConfig();
	InstalledConfig = MakeShared<FBoarUINavigationConfig>();
	Slate.SetNavigationConfig(InstalledConfig.ToSharedRef());
}

void UBoarUIInputSubsystem::Deinitialize()
{
	if (FSlateApplication::IsInitialized() && PreviousConfig.IsValid() &&
		FSlateApplication::Get().GetNavigationConfig() == InstalledConfig)
	{
		FSlateApplication::Get().SetNavigationConfig(PreviousConfig.ToSharedRef());
	}

	PreviousConfig.Reset();
	InstalledConfig.Reset();
	Super::Deinitialize();
}
