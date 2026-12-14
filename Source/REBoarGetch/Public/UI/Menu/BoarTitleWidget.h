#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "BoarTitleWidget.generated.h"

class UButton;
class UWidget;
class UWidgetAnimation;

/**
 * タイトルロゴとPRESS STARTを表示し、登場・明滅・決定時のUMG Animationを再生する。
 * 配置・見た目・Animationの時間はWBP_Titleで調整する。開始入力は受け取らず（PlayerControllerが担当）、進行の判断もしない。
 * 右上のオプションボタンは、押されたことを通知するだけで、パネルの開閉はPlayerControllerが行う。
 */
UCLASS(Abstract)
class REBOARGETCH_API UBoarTitleWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	/** ロゴ登場Animationの再生が終わったとき（Animationが無い場合は表示した直後）の通知。 */
	DECLARE_MULTICAST_DELEGATE(FOnLogoEntranceFinished);
	/** ロゴ登場の完了を待つ処理への通知先。 */
	FOnLogoEntranceFinished OnLogoEntranceFinished;

	/** 右上のオプションボタン（三本線）が押されたときの通知。 */
	DECLARE_MULTICAST_DELEGATE(FOnOptionsButtonClicked);
	/** オプション画面を開く要求の通知先。 */
	FOnOptionsButtonClicked OnOptionsButtonClicked;

	/**
	 * ロゴを表示し、登場Animationを再生する。2回目以降は何もしない。
	 * 再生後（またはAnimation未設定なら即時）にOnLogoEntranceFinishedを1回だけ通知する。
	 */
	void PlayLogoEntrance();

	/** PRESS STARTとオプションボタンを表示し、出現Animationの後に明滅を繰り返す。2回目以降は何もしない。 */
	void ShowPressStart();

	/** 開始入力を受け付けた表示へ切り替える。明滅を止めて決定Animationを再生し、オプションボタンを押せなくする。PRESS STARTの非表示中は何もしない。 */
	void PlayPressStartAccepted();

protected:
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;

	/** ロゴ画像（または画像を含むグループ）。登場まで非表示にする。 */
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UWidget> LogoImage;

	/** PRESS STARTの文字（または文字を含むグループ）。入力を受け付けられる段階まで非表示にする。 */
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UWidget> PressStartText;

	/**
	 * オプションボタン。入力を受け付けられる段階まで非表示にする。
	 * 決定キーを取られるとPRESS STARTが押せなくなるため、WBPでFocusを受けない設定にしておく。
	 */
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UButton> OptionsButton;

	/** ロゴが拡大しながら現れ、目標サイズを少し超えて戻るAnimation。 */
	UPROPERTY(Transient, meta = (BindWidgetAnimOptional))
	TObjectPtr<UWidgetAnimation> LogoEntrance;

	/** PRESS STARTがフェードインするAnimation。終わったら明滅へ移る。 */
	UPROPERTY(Transient, meta = (BindWidgetAnimOptional))
	TObjectPtr<UWidgetAnimation> PressStartReveal;

	/** PRESS STARTの緩やかな明滅（1周期分。無限ループで再生する）。 */
	UPROPERTY(Transient, meta = (BindWidgetAnimOptional))
	TObjectPtr<UWidgetAnimation> PressStartBlink;

	/** 開始入力を受け付けたときのPRESS STARTの決定・消失Animation。 */
	UPROPERTY(Transient, meta = (BindWidgetAnimOptional))
	TObjectPtr<UWidgetAnimation> PressStartAccepted;

private:
	UFUNCTION()
	void HandleLogoEntranceFinished();

	UFUNCTION()
	void HandleOptionsButtonClicked();

	/** オプションボタンへカーソルが乗ったとき、CRT共通の選択の発光を再生する。 */
	UFUNCTION()
	void HandleOptionsButtonHovered();

	UFUNCTION()
	void HandlePressStartRevealFinished();

	/** 明滅を無限ループで開始する。 */
	void StartPressStartBlink();

	/** ロゴ登場を開始済みか。 */
	bool bLogoEntranceStarted = false;
	/** ロゴ登場の完了を通知済みか。Animation完了イベントの重複でも1回だけ通知する。 */
	bool bLogoEntranceNotified = false;
	/** PRESS STARTを表示済みか。 */
	bool bPressStartShown = false;
	/** 決定表示へ切り替えたか。切り替え後に出現Animationの完了が来ても明滅を再開しない。 */
	bool bPressStartAccepted = false;
};
