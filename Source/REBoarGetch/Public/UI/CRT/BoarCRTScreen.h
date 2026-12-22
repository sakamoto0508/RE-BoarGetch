#pragma once

#include "CoreMinimal.h"
#include "Components/RetainerBox.h"
#include "Containers/Ticker.h"
#include "UI/CRT/BoarCRTSettings.h"
#include "BoarCRTScreen.generated.h"

class UBoarCRTImage;
enum class EACFTransitionEvent : uint8;
struct FACFTransitionHandle;

/**
 * 子のUIを1つの「受信画面」として扱い、表示開始・警告などの短い信号演出（色収差・水平Glitch・ノイズ強調）を再生するRetainer Box。
 * 通常時はRetainを切って子をそのまま描画し、Render TargetもEffect Materialも使いません。
 * 演出中と、通常時の横ノイズが出ている短い間だけRetainを有効にし、描画済みTextureへProject SettingsのSignal Effect Materialを掛けます。
 * 通常時の横ノイズの時刻は全Screenで1つのTickerが数え、Screenごとには持ちません。
 */
UCLASS(meta = (DisplayName = "Boar CRT Screen"))
class REBOARGETCH_API UBoarCRTScreen : public URetainerBox
{
	GENERATED_BODY()

public:
	UBoarCRTScreen();

	/**
	 * 信号演出を再生します。CRTがOFFなら何もしません。
	 * MinSignalInterval未満の連続呼び出しは、より優先度の高い演出（Warning > Transition > Focus）だけを受け付けます。
	 * 子孫のUBoarCRTImage（Overlay用途）へノイズ強調のPulseも送ります。
	 * @param StrengthScale Presetの値に掛ける倍率（部品ごとの弱め・強め用）。
	 */
	UFUNCTION(BlueprintCallable, Category = "REBoarGetch|CRT")
	void PlaySignal(EBoarCRTSignal Signal, float StrengthScale = 1.f);

	/**
	 * 画面遷移（ACF）の再生中なら終わるまで待ち、さらにDelay秒（実時間）後に信号演出を再生します。
	 * 遷移のOverlayに覆われて見えない演出を出さないためです。待機中に再度呼ぶと、待機をやり直します。
	 * @param StrengthScale Presetの値に掛ける倍率。
	 */
	UFUNCTION(BlueprintCallable, Category = "REBoarGetch|CRT")
	void PlaySignalWhenVisible(EBoarCRTSignal Signal, float Delay = 0.f, float StrengthScale = 1.f);

	/** PlaySignalWhenVisibleで待機中の演出とACFの購読を取り消します（再生中の演出は止めません）。 */
	UFUNCTION(BlueprintCallable, Category = "REBoarGetch|CRT")
	void CancelPendingSignal();

	/** 再生中の演出を止め、Retainを切って通常描画へ戻します。 */
	UFUNCTION(BlueprintCallable, Category = "REBoarGetch|CRT")
	void StopSignal();

	/** 演出を再生中か（通常時の横ずれは含みません）。 */
	UFUNCTION(BlueprintPure, Category = "REBoarGetch|CRT")
	bool IsSignalActive() const { return SignalTickerHandle.IsValid() && !bNormalNoiseActive; }

	/** この部品の色収差・Glitchの倍率（0～2）。文字が多い部品は小さくします。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "CRT", meta = (ClampMin = "0.0", ClampMax = "2.0"))
	float DistortionScale = 1.f;

	/** 通常時の横ノイズに合わせた横ずれの倍率（0～2）。0ならこの部品は通常時にRetainしません。HUD・警告など、読みやすさを優先する部品は0にします。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "CRT", meta = (ClampMin = "0.0", ClampMax = "2.0"))
	float NormalDistortionScale = 1.f;

	/** この部品の演出の長さの倍率（PresetのDurationに掛けます）。Pauseのように頻繁に開く画面は短くします。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "CRT", meta = (ClampMin = "0.25", ClampMax = "3.0"))
	float DurationScale = 1.f;

	/** UBoarCRTFeedbackLibrary::PlayCRTFeedbackで信号演出を再生するきっかけの名前（例 "Select"、"Unlock"）。画面のC++が送るタグと一致させます。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "CRT|Feedback")
	TArray<FName> FeedbackTags;

	/** FeedbackTagsで再生するときに使う演出Presetの種類。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "CRT|Feedback")
	EBoarCRTSignal FeedbackSignal = EBoarCRTSignal::Focus;

	/** 表示されたとき（Slate Widgetの生成時）に、ShowSignalを自動で再生します。入力は待たせません。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "CRT|Show")
	bool bPlaySignalOnShow = false;

	/** 表示されたときに再生する信号演出の種類。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "CRT|Show", meta = (EditCondition = "bPlaySignalOnShow"))
	EBoarCRTSignal ShowSignal = EBoarCRTSignal::Transition;

	/** 表示されてから演出を始めるまでの待ち時間（秒、実時間）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "CRT|Show", meta = (EditCondition = "bPlaySignalOnShow", ClampMin = "0.0", ClampMax = "2.0"))
	float ShowSignalDelay = 0.f;

	/** 表示中の全CRT Screenへ信号演出を送ります（確認用のコンソールコマンドから使います）。 */
	static void PlaySignalOnAllScreens(EBoarCRTSignal Signal);

	virtual void SynchronizeProperties() override;
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual void ReleaseSlateResources(bool bReleaseChildren) override;
	virtual void BeginDestroy() override;

#if WITH_EDITOR
	virtual const FText GetPaletteCategory() override;
#endif

private:
	/** 通常時の横ノイズを数える共通Ticker。横ずれを使う部品が1つも無ければ登録しません。 */
	friend struct FBoarCRTNormalNoiseClock;

	/** 通常時の横ずれをDuration秒（実時間）だけ再生します。信号演出の再生中・待機中は何もしません。 */
	void PlayNormalNoise(float Duration);

	/** ActivePresetに必要ならRetainを有効にし、Tickerを登録して再生を始めます。 */
	void StartActivePreset();

	/** Retain中だけ、この部品の画面上の位置と解像度の倍率を子孫のOverlayへ渡します。 */
	void UpdateRetainAnchor();

	/** 演出を1フレーム進めます。終わったらfalseでTickerを外します。 */
	bool TickSignal(float DeltaTime);

	/** Effect MaterialへScalar値を書きます。 */
	void SetEffectScalar(FName ParameterName, float Value);

	/** ACFの遷移イベントを受け、終了したら待機中の演出の待ち時間を数え始めます。 */
	void HandleTransitionEvent(FACFTransitionHandle Handle, EACFTransitionEvent Event);

	/** 待機中の演出の待ち時間を数え、経過したら再生します。 */
	void StartPendingCountdown();

	/** 再生中なのが通常時の横ずれか（信号演出はいつでも割り込めます）。 */
	bool bNormalNoiseActive = false;

	/** 子孫のOverlay。再生を始めるときに集め、止めたら空にします。 */
	TArray<TWeakObjectPtr<UBoarCRTImage>> ActiveOverlays;

	/** 表示待ちの演出に掛ける倍率。 */
	float PendingStrength = 1.f;

	/** 表示待ちの演出の種類。 */
	EBoarCRTSignal PendingSignal = EBoarCRTSignal::Transition;

	/** 表示待ちの演出を再生するまでの待ち時間（秒、実時間）。 */
	float PendingDelay = 0.f;

	/** 表示待ちの演出の経過時間（秒、実時間）。 */
	float PendingElapsed = 0.f;

	/** 表示待ちの演出を数えるCore Tickerのハンドル。待機中だけ登録します。 */
	FTSTicker::FDelegateHandle PendingTickerHandle;

	/** ACFの遷移イベントの購読ハンドル。遷移の終了を待つ間だけ登録します。 */
	FDelegateHandle TransitionEventHandle;

	/** 再生中の演出のPreset（強さは倍率適用前、長さはDurationScale適用後）。 */
	FBoarCRTSignalPreset ActivePreset;

	/** 再生中の演出の種類（重なりの優先度判定に使います）。 */
	EBoarCRTSignal ActiveSignal = EBoarCRTSignal::Focus;

	/** 再生中の演出に掛ける倍率（強さ設定×部品の倍率）。 */
	float ActiveScale = 0.f;

	/** 再生中の演出の経過時間（秒、実時間）。 */
	float Elapsed = 0.f;

	/** 乱れの模様を切り替えた時刻（秒、Elapsed基準）。信号らしく一定間隔で模様を飛ばします。 */
	float LastSeedTime = 0.f;

	/** 演出を進めるCore Tickerのハンドル。再生中だけ登録します。 */
	FTSTicker::FDelegateHandle SignalTickerHandle;
};
