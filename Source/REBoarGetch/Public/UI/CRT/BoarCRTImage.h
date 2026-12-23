#pragma once

#include "CoreMinimal.h"
#include "Components/Image.h"
#include "Containers/Ticker.h"
#include "UI/CRT/BoarCRTSettings.h"
#include "BoarCRTImage.generated.h"

class UTexture;

/**
 * CRT表現用のImage。入力を受けない装飾として、走査線・微細ノイズのOverlayや選択時の発光に使います。
 * Overlay用途ではCRTの強さ（UBoarCRTSettings）に応じたMaterial Instanceへ自動で切り替え、OFFでは描画しません。
 * PlayPulseはMaterialのScalar Parameterを実時間で減衰させるだけで、Gameplayの状態は持ちません。
 */
UCLASS(meta = (DisplayName = "Boar CRT Image"))
class REBOARGETCH_API UBoarCRTImage : public UImage
{
	GENERATED_BODY()

public:
	UBoarCRTImage();

	/**
	 * PulseParameterNameの値をStrengthから0へDuration秒（実時間）で減衰させます。
	 * 再生中に呼ぶと、残っている値と比べて強い方から再開します（演出を重ねて強くしません）。
	 * @param HoldDuration Durationのうち、最初にStrengthを保つ時間（秒、実時間）。
	 */
	UFUNCTION(BlueprintCallable, Category = "REBoarGetch|CRT")
	void PlayPulse(float Strength, float Duration, float HoldDuration = 0.f);

	/**
	 * 親のUBoarCRTScreenがRetainer Boxへ描いている間の、画面上の位置（物理px）と解像度の倍率をOverlayへ渡します。
	 * 直接描画に戻ったらResolutionScaleに0を渡します。Retainの切り替えで走査線の太さと位置が変わらないようにするためのものです。
	 */
	void SetRetainAnchor(const FVector2D& Origin, float ResolutionScale);

	/**
	 * 信号演出Preset（Focus・Warningなど）のGlowIntensityとDurationで発光させます。強さはCRTの強さ（OFF/Weak/Medium）に合わせ、OFFでは光りません。
	 * 選択・成功・警告のきっかけから呼ぶ共通の入口です。
	 */
	UFUNCTION(BlueprintCallable, Category = "REBoarGetch|CRT")
	void PlaySignalGlow(EBoarCRTSignal Signal);

	/** 再生中のPulseを止め、値を0へ戻します。 */
	UFUNCTION(BlueprintCallable, Category = "REBoarGetch|CRT")
	void StopPulse();

	/** trueならCRTの強さに応じたOverlay MaterialをProject Settingsから使い、OFFでは描画しません。falseならBrushのMaterialをそのまま使います。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "CRT")
	bool bUseLevelOverlayMaterial = true;

	/** Overlayを描く範囲の形（Panel Textureなど）。Alphaが0の場所にはOverlayを描きません。Materialの "Mask" へ渡します。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "CRT")
	TObjectPtr<UTexture> MaskTexture;

	/** この部品だけOverlayを弱める・強める倍率（0～2）。Materialの "EffectOpacity" へ掛けます。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "CRT", meta = (ClampMin = "0.0", ClampMax = "2.0"))
	float IntensityScale = 1.f;

	/** 通常時の横ノイズと走査帯の強さの倍率（0～2、走査帯は1が上限）。HUD・警告など、読みやすさを優先する部品は小さくします。表示開始の信号演出には掛かりません。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "CRT", meta = (EditCondition = "bUseLevelOverlayMaterial", ClampMin = "0.0", ClampMax = "2.0"))
	float NormalNoiseScale = 1.f;

	/** PlayPulseで動かすScalar Parameter名。Overlayは "Signal"、発光は "Pulse" を使います。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "CRT")
	FName PulseParameterName = TEXT("Signal");

	/**
	 * 発光用途（bUseLevelOverlayMaterial=false）で、Pulseを再生していない間はCollapsedにして描画しません。
	 * Pulseが0でも半透明の描画が毎フレーム残らないようにするための設定です。
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "CRT", meta = (EditCondition = "!bUseLevelOverlayMaterial"))
	bool bCollapseWhenIdle = false;

	/**
	 * 発光用途で、親のUBoarCRTScreenが信号演出を再生したときに、PresetのGlowIntensityでPulseします。
	 * 個別のきっかけ（選択・捕獲など）で光らせる発光ではfalseのままにします。
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "CRT", meta = (EditCondition = "!bUseLevelOverlayMaterial"))
	bool bPulseWithScreenSignal = false;

	/** UBoarCRTFeedbackLibrary::PlayCRTFeedbackで発光を再生するきっかけの名前（例 "Select"、"Unlock"）。画面のC++が送るタグと一致させます。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "CRT|Feedback")
	TArray<FName> FeedbackTags;

	/** FeedbackTagsで再生するときに使う演出Presetの種類。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "CRT|Feedback")
	EBoarCRTSignal FeedbackSignal = EBoarCRTSignal::Focus;

	/** PlaySignalGlowで使うPresetの長さに掛ける倍率。フェードインと重なる表示（Resultの行など）では長めにして光の走査を見せます。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "CRT", meta = (EditCondition = "!bUseLevelOverlayMaterial", ClampMin = "0.25", ClampMax = "4.0"))
	float GlowDurationScale = 1.f;

	virtual void SynchronizeProperties() override;
	virtual void ReleaseSlateResources(bool bReleaseChildren) override;
	virtual void BeginDestroy() override;

#if WITH_EDITOR
	virtual const FText GetPaletteCategory() override;
#endif

private:
	/** CRTの強さとMaskからBrushのMaterialを作り直します。 */
	void ApplyCRTMaterial();

	/** 今の経過時間でのPulseの強さ。 */
	float GetPulseValue() const;

	/** Pulseを1フレーム進めます。終わったらfalseでTickerを外します。 */
	bool TickPulse(float DeltaTime);

	/** OnLevelChangedの購読を解除します。 */
	void UnbindLevelChanged();

	/** bCollapseWhenIdleのとき、Pulseの再生中だけ描画するよう表示状態を切り替えます。 */
	void UpdateIdleVisibility(bool bPulsing);

	/** 現在のMaterialへScalar値を書きます（Materialが無ければ何もしません）。 */
	void SetScalar(FName ParameterName, float Value);

	/** OnLevelChangedの購読ハンドル。Widgetの寿命に合わせて解除します。 */
	FDelegateHandle LevelChangedHandle;

	/** CRTをOFFにしたためにOverlayを隠したか。ONへ戻したときに、この部品が隠したものだけを表示へ戻します（WBPや画面が隠したものは戻しません）。 */
	bool bHiddenForCRTOff = false;

	/** Pulseを進めるCore Tickerのハンドル。再生中だけ登録します。 */
	FTSTicker::FDelegateHandle PulseTickerHandle;

	/** 再生中のPulseの開始時の強さ。 */
	float PulseStrength = 0.f;

	/** 再生中のPulseの長さ（秒、実時間）。 */
	float PulseDuration = 0.f;

	/** 再生中のPulseが開始時の強さを保つ時間（秒、実時間）。 */
	float PulseHold = 0.f;

	/** 再生中のPulseの経過時間（秒、実時間）。 */
	float PulseElapsed = 0.f;
};
