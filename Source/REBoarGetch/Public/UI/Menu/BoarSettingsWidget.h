#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "BoarSettingsWidget.generated.h"

class UBoarAudioManagerSubsystem;
class USlider;
class UTextBlock;
class UButton;

/** 設定画面終了時に、TitleまたはPauseへの復帰を呼び出し元に委ねる通知。 */
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnBoarSettingsClosed);

/** 操作一覧を開く要求。ReturnFocusは閉じた後に戻すボタン、bGamepadは最初に開くタブ（最後に使った入力機器）。 */
DECLARE_MULTICAST_DELEGATE_TwoParams(FOnBoarControlsRequested, UWidget* /*ReturnFocus*/, bool /*bGamepad*/);

/**
 * Title/Pause共用。親画面への復帰と入力モードは呼び出し元が管理します。
 * 音量の適用と保存はUBoarAudioManagerSubsystemが行い、この画面は値の受け渡しと、保存するタイミング（操作の確定時）の通知だけを担当します。
 * Tutorial自動表示のON/OFFは、GameInstanceの設定（正本）を表示・変更するだけで、この画面は値を保持しません。
 * 操作一覧は開く要求を通知するだけで、生成・親画面・Focus・Pauseは受け取った側（UIFlow・Title Controller）が管理します。
 */
UCLASS(Abstract, Blueprintable)
class REBOARGETCH_API UBoarSettingsWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	/** 設定画面を閉じたことを親画面へ通知する。 */
	UPROPERTY(BlueprintAssignable, Category = "Settings")
	FOnBoarSettingsClosed OnClosed;

	UFUNCTION(BlueprintCallable, Category = "Settings")
	void FocusInitialChoice();

	UFUNCTION(BlueprintCallable, Category = "Settings")
	void RequestClose();

	/** 操作一覧を開く要求の通知先。 */
	FOnBoarControlsRequested OnControlsRequested;

	/** 最後に使った入力機器がゲームパッドか（操作一覧の最初のタブに使う）。この画面で入力が無ければControllerの記録を使います。 */
	bool WasLastInputGamepad() const;

protected:
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;
	virtual void NativeTick(const FGeometry& Geometry, float DeltaTime) override;
	virtual FReply NativeOnPreviewKeyDown(const FGeometry& Geometry, const FKeyEvent& KeyEvent) override;
	virtual FReply NativeOnPreviewMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& MouseEvent) override;

	/** 確定した音量の保存をAudioSubsystemへ依頼する。変わっていなければ何も書かれない。 */
	UFUNCTION()
	void SaveVolumes();

	/** 音量を取得できないときに、数値の代わりに出す文。 */
	UPROPERTY(EditDefaultsOnly, Category = "Settings|Text")
	FText NoValueText = NSLOCTEXT("BoarSettings", "NoValue", "—");

	/** WBPでBGM音量スライダーを探すWidget名。 */
	UPROPERTY(EditDefaultsOnly, Category = "Settings|Bindings")
	FName BGMSliderName;

	/** WBPでSE音量スライダーを探すWidget名。 */
	UPROPERTY(EditDefaultsOnly, Category = "Settings|Bindings")
	FName SESliderName;

	/** WBPでBGM音量の数値欄を探すWidget名。 */
	UPROPERTY(EditDefaultsOnly, Category = "Settings|Bindings")
	FName BGMValueTextName;

	/** WBPでSE音量の数値欄を探すWidget名。 */
	UPROPERTY(EditDefaultsOnly, Category = "Settings|Bindings")
	FName SEValueTextName;

	/** BGM音量の量を示すバー（UProgressBar、任意）。スライダーの値を表示するだけで、音量の変更はスライダーだけが行います。 */
	UPROPERTY(EditDefaultsOnly, Category = "Settings|Bindings")
	FName BGMFillBarName;

	/** SE音量の量を示すバー（UProgressBar、任意）。 */
	UPROPERTY(EditDefaultsOnly, Category = "Settings|Bindings")
	FName SEFillBarName;

	/** WBPで戻るボタンを探すWidget名。 */
	UPROPERTY(EditDefaultsOnly, Category = "Settings|Bindings")
	FName BackButtonName;

	/** WBPで図鑑を開くボタンを探すWidget名。 */
	UPROPERTY(EditDefaultsOnly, Category = "Settings|Bindings")
	FName EncyclopediaButtonName;

	/** Tutorial自動表示を切り替えるボタン（押すたびにON/OFFが入れ替わる）。 */
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UButton> TutorialButton;

	/** ON/OFFの2択の表示。選択中の側は塗り（形）と印でも示し、色だけに頼らない。 */
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UWidget> TutorialOnSelected;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UWidget> TutorialOffSelected;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> TutorialOnText;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> TutorialOffText;

	/** 操作一覧を開くボタン。 */
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UButton> ControlsButton;

	/** ON/OFFのうち選択中の文字色。 */
	UPROPERTY(EditDefaultsOnly, Category = "Settings|Tutorial")
	FSlateColor ChoiceSelectedColor = FLinearColor(0.012f, 0.04f, 0.08f, 1.0f);

	/** ON/OFFのうち選択していない側の文字色。 */
	UPROPERTY(EditDefaultsOnly, Category = "Settings|Tutorial")
	FSlateColor ChoiceNormalColor = FLinearColor(0.38f, 0.62f, 0.72f, 1.0f);

private:
	UFUNCTION()
	void ToggleTutorial();

	UFUNCTION()
	void FocusTutorial();

	UFUNCTION()
	void OpenControls();

	UFUNCTION()
	void FocusControls();

	/** GameInstanceの現在値をON/OFFの表示へ反映する（他の画面で変わった場合も含む）。 */
	void RefreshTutorialChoice();
	void HandleAutoTutorialChanged(bool bEnabled);

	FDelegateHandle AutoTutorialChangedHandle;
	/** この画面で入力を受けたか、受けたならゲームパッドだったか。 */
	TOptional<bool> ObservedGamepad;

	UFUNCTION()
	void OpenEncyclopedia();

	UFUNCTION()
	void FocusEncyclopedia();

	/** 設定画面から図鑑を開くボタン。 */
	UPROPERTY(Transient)
	TObjectPtr<UButton> EncyclopediaButton;

	UFUNCTION()
	void ChangeBGM(float Value);

	UFUNCTION()
	void ChangeSE(float Value);

	UFUNCTION()
	void FocusBack();

	void RefreshValues();

	/** BGMとSEの現在音量の取得・設定先。 */
	UPROPERTY(Transient)
	TObjectPtr<UBoarAudioManagerSubsystem> Audio;

	/** BGM音量を調整するスライダー。 */
	UPROPERTY(Transient)
	TObjectPtr<USlider> BGMSlider;

	/** SE音量を調整するスライダー。 */
	UPROPERTY(Transient)
	TObjectPtr<USlider> SESlider;

	/** BGM音量の量を示すバー（任意）。 */
	UPROPERTY(Transient)
	TObjectPtr<class UProgressBar> BGMFillBar;

	/** SE音量の量を示すバー（任意）。 */
	UPROPERTY(Transient)
	TObjectPtr<class UProgressBar> SEFillBar;

	/** 現在のBGM音量を表示するテキスト。 */
	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> BGMValueText;

	/** 現在のSE音量を表示するテキスト。 */
	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> SEValueText;

	/** 設定画面を閉じるボタン。 */
	UPROPERTY(Transient)
	TObjectPtr<UButton> BackButton;

	/** 表示への音量反映中にユーザー操作として扱わないためのフラグ。 */
	bool bRefreshing = false;
	/** 設定画面を開いた後に初期フォーカスを設定する必要があるか。 */
	bool bInitialFocusPending = true;
};
