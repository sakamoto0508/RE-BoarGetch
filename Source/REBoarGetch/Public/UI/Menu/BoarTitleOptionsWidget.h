#pragma once

#include "CoreMinimal.h"
#include "UI/Menu/BoarSettingsWidget.h"
#include "BoarTitleOptionsWidget.generated.h"

class UBoarCRTScreen;
class UButton;
class UWidgetAnimation;

/**
 * タイトル右上のオプションパネル。音量の操作は共用の設定画面（UBoarSettingsWidget）を使い、開閉の表示とセーブリセットの要求だけを足す。
 * 何を開いてよいか・リセットの実行・入力モードはABoarTitlePlayerControllerが決める。このWidgetはセーブデータに触れない。
 */
UCLASS(Abstract)
class REBOARGETCH_API UBoarTitleOptionsWidget : public UBoarSettingsWidget
{
	GENERATED_BODY()

public:
	/** セーブリセットの項目が選ばれたときの通知。この時点では何も削除しない（確認は受け取った側が行う）。 */
	DECLARE_MULTICAST_DELEGATE(FOnResetRequested);
	/** リセット確認画面を開く要求の通知先。 */
	FOnResetRequested OnResetRequested;

	/** パネルを表示し、最初の項目へフォーカスする。閉じるAnimationの途中なら、その位置から開き直す。 */
	void OpenPanel();

	/** 音量を保存してパネルを閉じる。Animationが終わると非表示になる。 */
	void ClosePanel();

	/** セーブリセットの項目へフォーカスする（確認ダイアログから戻ったとき、元の位置へ戻すため）。 */
	UFUNCTION()
	void FocusResetChoice();

protected:
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;

	/** セーブリセットの項目。 */
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UButton> ResetButton;

	/** パネルを包むCRT Screen。開くたびに共通の「表示開始」の信号演出を再生する。未設定ならAnimationだけで開く。 */
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UBoarCRTScreen> PanelScreen;

	/** パネルが開くAnimation。閉じるときは逆再生する。未設定なら瞬時に切り替える。 */
	UPROPERTY(Transient, meta = (BindWidgetAnimOptional))
	TObjectPtr<UWidgetAnimation> PanelReveal;

private:
	UFUNCTION()
	void HandleResetClicked();

	UFUNCTION()
	void HandlePanelRevealFinished();

	/** 開いている（または開く途中）か。Animationの終了時に、非表示にしてよいかの判断に使う。 */
	bool bPanelOpen = false;
};
