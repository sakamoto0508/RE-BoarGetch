#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "BoarRadarPresentationData.generated.h"

class USoundBase;

/**
 * ボアレーダーの反応演出（頭上の波形HUD・電子ビープ・端末の発光）の調整値です。
 * 頭上HUDと端末画面は同じ色・強度・位相・発光を参照するため、値はこのDataAsset 1つにまとめます。
 * 探知の範囲・強度の式・対象の選び方はABoarRadarGadget側の設定で、ここでは扱いません。
 */
UCLASS(BlueprintType)
class REBOARGETCH_API UBoarRadarPresentationData : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	//-------------------------------------------------
	// 1. 探知強度の表示
	//-------------------------------------------------

	/** 表示用の探知強度を、探知の値へ近づける速さ（大きいほど速い）。0で補間しません。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "1. Signal (探知強度)", meta = (ClampMin = "0.0", UIMax = "30.0"))
	float SignalInterpSpeed = 8.0f;

	//-------------------------------------------------
	// 2. 色（頭上HUD・端末で共通）
	//-------------------------------------------------

	/** 通常の色（シアン）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "2. Color (色)")
	FLinearColor NormalColor = FLinearColor(0.033f, 0.791f, 0.888f);

	/** 中程度の反応の色（黄）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "2. Color (色)")
	FLinearColor WarmColor = FLinearColor(1.0f, 0.75f, 0.03f);

	/** 最大反応の色（赤）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "2. Color (色)")
	FLinearColor StrongColor = FLinearColor(1.0f, 0.03f, 0.02f);

	/** この強度までは通常色のまま。ここから黄へ変わり始めます。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "2. Color (色)", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float WarmStartStrength = 0.35f;

	/** この強度で黄になり、ここから赤へ変わり始めます。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "2. Color (色)", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float WarmFullStrength = 0.55f;

	/** この強度以上は赤（最大反応）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "2. Color (色)", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float StrongFullStrength = 0.8f;

	//-------------------------------------------------
	// 3. 波形（頭上HUD）
	//-------------------------------------------------

	/** 波形パネルの大きさ（Slate単位。DPI Scaleに合わせて拡大されます）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "3. Waveform (波形)")
	FVector2D WaveformSize = FVector2D(176.0f, 50.0f);

	/** 強度0の振幅（パネル高さの半分に対する割合）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "3. Waveform (波形)", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float MinAmplitude = 0.12f;

	/** 強度1の振幅（パネル高さの半分に対する割合）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "3. Waveform (波形)", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float MaxAmplitude = 0.78f;

	/** パネルの横幅に入る主波の周期数（端末画面の式は2.5で固定）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "3. Waveform (波形)", meta = (ClampMin = "0.5", UIMax = "8.0"))
	float WaveCycles = 2.5f;

	/** 強度0の波の流れる速さ（周/秒）。端末画面も同じ位相で動きます。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "3. Waveform (波形)", meta = (ClampMin = "0.0", UIMax = "6.0"))
	float IdleWaveSpeed = 0.6f;

	/** 強度1の波の流れる速さ（周/秒）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "3. Waveform (波形)", meta = (ClampMin = "0.0", UIMax = "6.0"))
	float StrongWaveSpeed = 2.2f;

	/** 強度0の明るさ（線の不透明度）。対象なしでも低輝度で動き続けます。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "3. Waveform (波形)", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float IdleBrightness = 0.4f;

	/** 波形の線の太さ（Slate単位）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "3. Waveform (波形)", meta = (ClampMin = "0.5", UIMax = "8.0"))
	float LineThickness = 2.5f;

	/** 線の周りのにじみ（擬似的な発光）の太さ。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "3. Waveform (波形)", meta = (ClampMin = "0.0", UIMax = "16.0"))
	float GlowThickness = 9.0f;

	/** にじみの不透明度。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "3. Waveform (波形)", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float GlowOpacity = 0.22f;

	/** パネルの背景（黒〜暗色、半透明）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "3. Waveform (波形)")
	FLinearColor BackgroundColor = FLinearColor(0.0f, 0.008f, 0.012f, 0.72f);

	/** 背景の角の丸み（Slate単位）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "3. Waveform (波形)", meta = (ClampMin = "0.0", UIMax = "20.0"))
	float CornerRadius = 6.0f;

	/** 中心線（基準線）の不透明度。0で描きません。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "3. Waveform (波形)", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float BaselineOpacity = 0.12f;

	//-------------------------------------------------
	// 4. 発光（ビープと同時。HUD・端末で共通）
	//-------------------------------------------------

	/** ビープ1回の発光の長さ（秒）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "4. Flash (発光)", meta = (ClampMin = "0.01", UIMax = "0.5", Units = "s"))
	float FlashDuration = 0.08f;

	/** HUDの発光で線の色を白へ寄せる割合（0〜1）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "4. Flash (発光)", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float HUDFlashWhiten = 0.45f;

	/** HUDの発光で背景とにじみに足す明るさ（不透明度）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "4. Flash (発光)", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float HUDFlashGlow = 0.35f;

	/** 端末の発光でMaterialのPulseIntensityに入れる値（明るさ × (1 + 値)）。強すぎると筐体の形が見えなくなります。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "4. Flash (発光)", meta = (ClampMin = "0.0", UIMax = "3.0"))
	float TerminalFlashPulse = 0.9f;

	//-------------------------------------------------
	// 5. 表示位置（頭上HUD）
	//-------------------------------------------------

	/** Capsuleの上端から、パネルの下端までの高さ（cm）。頭の骨ではなくCapsuleを基準にするので、首の揺れでは動きません。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "5. Placement (表示位置)", meta = (UIMin = "0.0", UIMax = "150.0", Units = "cm"))
	float HeadOffset = 28.0f;

	/** 基準点の高さを追う速さ。着地・しゃがみなどの急な上下だけをなじませます（0で補間なし）。水平は補間しません。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "5. Placement (表示位置)", meta = (ClampMin = "0.0", UIMax = "60.0"))
	float AnchorHeightInterpSpeed = 18.0f;

	/**
	 * ジャンプなどで頭上の位置だけが画面の上へ出たとき、プレイヤー本体（Capsuleの中心）が画面内なら、パネルを画面の上端に留めます。
	 * 本体が画面外・カメラの背面なら隠します。左右・下へ出たときも隠します（方向を示す画面端の表示にはしません）。
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "5. Placement (表示位置)")
	bool bKeepOnScreenTop = true;

	/** 画面の端からこの距離（Slate単位）より外に出たら隠します。端へ固定する表示はしません。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "5. Placement (表示位置)", meta = (UIMin = "-200.0", UIMax = "200.0"))
	float ScreenEdgeMargin = 0.0f;

	//-------------------------------------------------
	// 6. ビープ音
	//-------------------------------------------------

	/** 電子ビープの音源。短い音にします（長い音は前の音を止めてから鳴らすため途中で切れます）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "6. Beep (ビープ)")
	TObjectPtr<USoundBase> BeepSound;

	/** ビープの音量倍率（SE音量設定とMaster音量が掛かります）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "6. Beep (ビープ)", meta = (ClampMin = "0.0", UIMax = "2.0"))
	float BeepVolume = 0.6f;

	/** 強度1のビープ間隔（秒）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "6. Beep (ビープ)", meta = (ClampMin = "0.05", UIMax = "2.0", Units = "s"))
	float MinBeepInterval = 0.18f;

	/** 強度0に近いときのビープ間隔（秒）。強度0・対象なしは無音です。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "6. Beep (ビープ)", meta = (ClampMin = "0.05", UIMax = "4.0", Units = "s"))
	float MaxBeepInterval = 1.2f;

	//-------------------------------------------------
	// 7. 端末（BP_BoarRadarGadgetのMesh）
	//-------------------------------------------------

	/** 波形モニターのMaterial Slot名。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "7. Terminal (端末)")
	FName ScreenSlotName = TEXT("Screen");

	/** 前方センサーと側面ラインのMaterial Slot名。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "7. Terminal (端末)")
	FName GlowSlotName = TEXT("Glow");

	/** 使用中のモニターの発光の強さ（MaterialのEmissiveIntensity）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "7. Terminal (端末)", meta = (ClampMin = "0.0", UIMax = "10.0"))
	float ScreenActiveIntensity = 3.0f;

	/** 使用していないときのモニターの発光（待機の弱い光）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "7. Terminal (端末)", meta = (ClampMin = "0.0", UIMax = "10.0"))
	float ScreenStandbyIntensity = 0.8f;

	/** 使用中のセンサー・ラインの発光の強さ。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "7. Terminal (端末)", meta = (ClampMin = "0.0", UIMax = "10.0"))
	float GlowActiveIntensity = 1.6f;

	/** 使用していないときのセンサー・ラインの発光。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "7. Terminal (端末)", meta = (ClampMin = "0.0", UIMax = "10.0"))
	float GlowStandbyIntensity = 0.5f;

	/** M_BoarRadarSignalのParameter名（Materialを作り直して名前が変わったときだけ変更します）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "7. Terminal (端末)", AdvancedDisplay)
	FName SignalStrengthParameter = TEXT("SignalStrength");

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "7. Terminal (端末)", AdvancedDisplay)
	FName PulseParameter = TEXT("PulseIntensity");

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "7. Terminal (端末)", AdvancedDisplay)
	FName WavePhaseParameter = TEXT("WavePhase");

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "7. Terminal (端末)", AdvancedDisplay)
	FName EmissiveColorParameter = TEXT("EmissiveColor");

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "7. Terminal (端末)", AdvancedDisplay)
	FName EmissiveIntensityParameter = TEXT("EmissiveIntensity");

	/** 強度に応じた色（HUD・端末で共通）。 */
	FLinearColor GetSignalColor(float Strength) const;
};
