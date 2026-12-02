#pragma once

#include "CoreMinimal.h"
#include "Components/Image.h"
#include "Containers/Ticker.h"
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
	 */
	UFUNCTION(BlueprintCallable, Category = "REBoarGetch|CRT")
	void PlayPulse(float Strength, float Duration);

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

	/** PlayPulseで動かすScalar Parameter名。Overlayは "Signal"、発光は "Pulse" を使います。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "CRT")
	FName PulseParameterName = TEXT("Signal");

	virtual void SynchronizeProperties() override;
	virtual void ReleaseSlateResources(bool bReleaseChildren) override;
	virtual void BeginDestroy() override;

#if WITH_EDITOR
	virtual const FText GetPaletteCategory() override;
#endif

private:
	/** CRTの強さとMaskからBrushのMaterialを作り直します。 */
	void ApplyCRTMaterial();

	/** Pulseを1フレーム進めます。終わったらfalseでTickerを外します。 */
	bool TickPulse(float DeltaTime);

	/** OnLevelChangedの購読を解除します。 */
	void UnbindLevelChanged();

	/** 現在のMaterialへScalar値を書きます（Materialが無ければ何もしません）。 */
	void SetScalar(FName ParameterName, float Value);

	/** OnLevelChangedの購読ハンドル。Widgetの寿命に合わせて解除します。 */
	FDelegateHandle LevelChangedHandle;

	/** Pulseを進めるCore Tickerのハンドル。再生中だけ登録します。 */
	FTSTicker::FDelegateHandle PulseTickerHandle;

	/** 再生中のPulseの開始時の強さ。 */
	float PulseStrength = 0.f;

	/** 再生中のPulseの長さ（秒、実時間）。 */
	float PulseDuration = 0.f;

	/** 再生中のPulseの経過時間（秒、実時間）。 */
	float PulseElapsed = 0.f;
};
