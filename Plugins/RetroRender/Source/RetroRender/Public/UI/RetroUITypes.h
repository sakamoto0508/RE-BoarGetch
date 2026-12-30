#pragma once
#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "RetroUITypes.generated.h"

/** UIのレトロ表現のプリセット。Offは効果なしで、元のUIをそのまま描く。 */
UENUM(BlueprintType)
enum class ERetroUIPreset : uint8
{
	Off UMETA(DisplayName="OFF"),
	GreenTerminal,
	AmberTerminal,
	ColorCRT UMETA(DisplayName="Color CRT"),
	RetroPixel,
	/** Parameters（またはCustom Preset Asset）の値を使う。 */
	Custom
};

/**
 * UIに掛ける効果の値全て。floatのメンバーはGetRetroUIParameterDescriptors()に並べてあり、Materialのパラメータ名と値の範囲はそこを正本とする。
 * 長さの単位のpxはUMGの設計上のpx（DPI Scale 1のときの1px）で、解像度が変わっても見た目の細かさが保たれる。
 */
USTRUCT(BlueprintType)
struct RETRORENDER_API FRetroUIParameters
{
	GENERATED_BODY()

	/** 画素を粗くする強さです。0 は元の細かさ、1 は Pixel Size の四角で描きます。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Pixel", meta=(ClampMin=0, ClampMax=1)) float Pixelation = 0.f;
	/** 粗くした画素の一辺の長さ（px）です。大きいほど小さな文字が読みにくくなります。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Pixel", meta=(ClampMin=1, ClampMax=16)) float PixelSize = 2.f;
	/** 色の階調を Color Levels まで減らす強さです。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Pixel", meta=(ClampMin=0, ClampMax=1)) float ColorQuantization = 0.f;
	/** 減色したときに残す、RGB各チャンネルの階調数です。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Pixel", meta=(ClampMin=2, ClampMax=256)) float ColorLevels = 8.f;
	/** 減色の境目に加えるディザ模様の強さです。Color Quantization が 0 なら効きません。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Pixel", meta=(ClampMin=0, ClampMax=1)) float DitheringStrength = 0.f;

	/** 走査線の濃さです。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="CRT", meta=(ClampMin=0, ClampMax=1)) float ScanlineStrength = 0.f;
	/** 走査線の間隔（px）です。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="CRT", meta=(ClampMin=2, ClampMax=16)) float ScanlineSpacing = 3.f;
	/** RGB蛍光体の縦じまの強さです。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="CRT", meta=(ClampMin=0, ClampMax=1)) float PhosphorMask = 0.f;
	/** 赤と青が左右にずれる幅（px）です。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="CRT", meta=(ClampMin=0, ClampMax=4)) float ChromaticAberration = 0.f;
	/** 色だけが左右へにじむ幅（px）です。明るさはにじまないので、文字の形は保たれます。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="CRT", meta=(ClampMin=0, ClampMax=4)) float ColorBleed = 0.f;
	/** 明るい部分が周囲へ光って見える強さです（蛍光体の発光）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="CRT", meta=(ClampMin=0, ClampMax=1)) float Glow = 0.f;
	/**
	 * 画面の湾曲の強さです。見た目の位置とクリックの位置がずれるので、Retro UI Retainer Box の Allow Curvature をオンにした
	 * ときだけ効きます。操作しない表示専用のUIで使ってください。
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="CRT", meta=(ClampMin=0, ClampMax=0.1)) float Curvature = 0.f;
	/** 周辺を暗くする強さです。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="CRT", meta=(ClampMin=0, ClampMax=1)) float Vignette = 0.f;

	/** ざらついたノイズの強さです。UIが描かれている部分にだけ乗ります。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Noise", meta=(ClampMin=0, ClampMax=0.5)) float Noise = 0.f;
	/** 明るさのゆらぎの強さです。光の刺激を避けるため、上限は 10%、速さは毎秒 2 回ほどに抑えています。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Noise", meta=(ClampMin=0, ClampMax=0.1)) float Flicker = 0.f;

	/** 元の色を捨てて、Tint の単色にする強さです。0 では、Tint は色味としてだけ掛かります。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Color", meta=(ClampMin=0, ClampMax=1)) float Monochrome = 0.f;
	/** 画面の色です。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Color", meta=(HideAlphaChannel)) FLinearColor Tint = FLinearColor::White;
	/** 色の鮮やかさです。1 が基準です。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Color", meta=(ClampMin=0, ClampMax=2)) float Saturation = 1.f;
	/** 明るさの倍率です。1 が基準です。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Color", meta=(ClampMin=0.5, ClampMax=2)) float Brightness = 1.f;
	/** 明暗差の倍率です。1 が基準です。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Color", meta=(ClampMin=0.5, ClampMax=2)) float Contrast = 1.f;

	/** 範囲外の値を収め、有限でない値を最小値（色は白）にする。 */
	void Sanitize();
};

/** UIの効果の数値1つの記述。 */
struct RETRORENDER_API FRetroUIParameterDescriptor
{
	/** Materialのパラメータ名（FRetroUIParametersのメンバー名と同じ）。 */
	const TCHAR* Name;
	float FRetroUIParameters::* Member;
	float Min;
	float Max;
};
RETRORENDER_API TConstArrayView<FRetroUIParameterDescriptor> GetRetroUIParameterDescriptors();
/** 標準プリセットの値。OffとCustomは効果の無い値を返す。 */
RETRORENDER_API FRetroUIParameters MakeRetroUIPreset(ERetroUIPreset Preset);

/** 自分で調整したUIの効果を保存しておくDataAsset。Retro UI Retainer BoxのCustom Preset Assetに設定する。 */
UCLASS(BlueprintType)
class RETRORENDER_API URetroUIPresetData : public UDataAsset
{
	GENERATED_BODY()
public:
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Retro UI", meta=(ShowOnlyInnerProperties)) FRetroUIParameters Parameters;
};
