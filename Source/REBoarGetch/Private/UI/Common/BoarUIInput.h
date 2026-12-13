#pragma once

#include "CoreMinimal.h"
#include "InputCoreTypes.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "BoarUIInput.generated.h"

class FNavigationConfig;
struct FFocusEvent;
class FWeakWidgetPath;
class FWidgetPath;
class SWidget;

/**
 * 画面の決定・戻るキーの定義です。全画面で「○決定・×戻る」（ゲームパッドの右ボタンで決定、下ボタンで戻る）にそろえます。
 * 画面ごとに決定・戻るのキーを持たず、ここを参照してください。画面固有の追加キー（Archiveの E・Delete など）は各画面で足します。
 * UMGの普通のボタン（Slateの決定）は UBoarUIInputSubsystem が、メニューを戻る操作は IMC_UI（IA_UI_Back）が同じ割り当てを使います。
 */
namespace BoarUIInput
{
	/** ゲームパッドの決定（○＝右ボタン）です。 */
	inline bool IsGamepadConfirm(const FKey& Key) { return Key == EKeys::Gamepad_FaceButton_Right; }

	/** ゲームパッドの戻る（×＝下ボタン）です。 */
	inline bool IsGamepadBack(const FKey& Key) { return Key == EKeys::Gamepad_FaceButton_Bottom; }

	/** 決定：○・Enter・Space。 */
	inline bool IsConfirm(const FKey& Key) { return IsGamepadConfirm(Key) || Key == EKeys::Enter || Key == EKeys::SpaceBar; }

	/** 戻る：×・Esc。 */
	inline bool IsBack(const FKey& Key) { return IsGamepadBack(Key) || Key == EKeys::Escape; }
}

/**
 * Slateの決定・戻る（UMG Buttonをゲームパッドで押すボタン）を BoarUIInput の割り当てに合わせます。
 * エンジン既定はプラットフォームの決定ボタン（Windowsでは×＝下ボタン）なので、そのままでは画面によって決定のボタンが逆になります。
 * Game Instanceの間だけ差し替え、終了時に元の設定へ戻します（EditorではPIE終了後にEditorの操作を元へ戻すため）。
 */
UCLASS()
class UBoarUIInputSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

private:
	void HandleFocusChanging(const FFocusEvent& Event, const FWeakWidgetPath& OldPath,
		const TSharedPtr<SWidget>& OldWidget, const FWidgetPath& NewPath, const TSharedPtr<SWidget>& NewWidget);

	/** 差し替える前のSlateの設定です。未差し替えならnull。 */
	TSharedPtr<FNavigationConfig> PreviousConfig;

	/** 差し替えた設定です。終了時、別の設定に置き換えられていたら戻さないために覚えます。 */
	TSharedPtr<FNavigationConfig> InstalledConfig;
};
