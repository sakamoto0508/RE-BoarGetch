#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "RetroRenderTypes.generated.h"

/** レトロ描画のプリセット。OFFは効果なしで、元の描画のまま。 */
UENUM(BlueprintType)
enum class ERetroRenderPreset : uint8 { OFF, PS1, N64, PS2, CRT };

/** 数値パラメータを使う側。Post は M_RetroPost のスカラー、Collection は MPC_Retro のスカラー（ジオメトリ用）。 */
enum class ERetroParameterTarget : uint8 { Post, Collection };

/**
 * 1つのプリセットの見た目の設定全て。floatのメンバーはGetRetroParameterDescriptors()に並べてあり、
 * Material／MPCのパラメータ名・UIのスライダー・値の範囲はそこを唯一の正本とする。
 */
USTRUCT(BlueprintType)
struct RETRORENDER_API FRetroRenderParameters
{
	GENERATED_BODY()

	// --- 画面（ポストプロセス） ---
	/** 仮想ピクセル化の強さです。0 は元の映像、1 は仮想ピクセル単位で色をサンプリングします。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Screen", meta=(ClampMin=0, ClampMax=1)) float Pixelation = 0.f;
	/** 仮想画面の横方向のピクセル数です。0 では縦解像度と画面比率から計算します。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Screen", meta=(ClampMin=0, ClampMax=1920)) float PixelResolutionX = 0.f;
	/** 仮想画面の縦方向のピクセル数です。小さいほど画面のドットが粗くなります。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Screen", meta=(ClampMin=60, ClampMax=1080)) float PixelResolutionY = 240.f;
	/** オン側にすると、仮想ピクセルが画面上で整数倍の大きさになるよう解像度を調整します。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Screen", meta=(ClampMin=0, ClampMax=1)) float IntegerScale = 1.f;
	/** 量子化で残すRGB各チャンネルの階調数です。Color Quantization が強いほど差が見えます。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Screen", meta=(ClampMin=2, ClampMax=256)) float ColorLevels = 256.f;
	/** 色の階調を削る量です。0 は元の色、1 は Color Levels に従う量子化色です。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Screen", meta=(ClampMin=0, ClampMax=1)) float ColorQuantization = 0.f;
	/** 階調の境目に加えるディザ模様の強さです。0 は無効です。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Screen", meta=(ClampMin=0, ClampMax=1)) float DitheringStrength = 0.f;
	/** ディザ模様の行列サイズです。4 は Bayer 4×4、8 は Bayer 8×8 です。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Screen", meta=(ClampMin=4, ClampMax=8)) float DitherMatrixSize = 4.f;
	/** 色の鮮やかさです。1 は基準、0 はモノクロです。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Screen") float Saturation = 1.f;
	/** 明暗差の倍率です。1 は基準で、大きいほど明暗差が強まります。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Screen") float Contrast = 1.f;
	/** 映像の明るさの倍率です。1 は基準です。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Screen") float Brightness = 1.f;
	/** 仮想ピクセル内のサンプリング方法です。0 は1点だけ（くっきり・ギザギザ）、1 は内側の4点の平均（ちらつかない）です。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Screen", meta=(ClampMin=0, ClampMax=1)) float PixelFilter = 0.f;
	/** 仮想ピクセルの間を、N64風の3点フィルタでなめらかにつなぐ強さです。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Screen", meta=(ClampMin=0, ClampMax=1)) float SoftSampling = 0.f;
	/** 距離フォグが画面にかかる強さです。0 は無効です。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Fog", meta=(ClampMin=0, ClampMax=1)) float FogStrength = 0.f;
	/** 距離フォグがかかり始める距離（cm）です。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Fog") float FogStart = 1500.f;
	/** 距離フォグの濃さが最大に達する距離（cm）です。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Fog") float FogEnd = 9000.f;
	/** 距離フォグで混ぜる色です。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Fog") FLinearColor FogColor = FLinearColor(.72f, .84f, .95f);

	// --- CRTの表示レイヤー（どのプリセットにも重ねられる） ---
	/** CRTの走査線の濃さです。0 は無効です。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="CRT", meta=(ClampMin=0, ClampMax=1)) float ScanlineStrength = 0.f;
	/** CRTのRGB蛍光体マスクの強さです。0 は無効です。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="CRT", meta=(ClampMin=0, ClampMax=1)) float PhosphorMask = 0.f;
	/** CRT画面の湾曲の強さです。0 は平面です。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="CRT", meta=(ClampMin=0, ClampMax=0.2)) float CRTCurvature = 0.f;
	/** CRTのRGBチャンネル間の色ずれの強さです。0 は無効です。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="CRT", meta=(ClampMin=0, ClampMax=4)) float ChromaticAberration = 0.f;
	/** 色が周囲の画素へにじむ強さです。0 は無効です。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="CRT", meta=(ClampMin=0, ClampMax=3)) float ColorBleed = 0.f;
	/** 画面の周辺を暗くする強さです。0 は無効です。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="CRT", meta=(ClampMin=0, ClampMax=1)) float VignetteStrength = 0.f;

	// --- ジオメトリ（MPCに書き込み、処理を組み込んだ表面Materialが読む） ---
	/** 全ての頂点を画面上の仮想グリッドへスナップする強さです（PS1の整数頂点座標の再現）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Geometry", meta=(ClampMin=0, ClampMax=1)) float VertexSnapStrength = 0.f;
	/** 頂点をスナップする仮想グリッドの横方向の解像度です。0 では Snap Resolution Y と画面比率から計算します。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Geometry", meta=(ClampMin=0, ClampMax=1920)) float SnapResolutionX = 160.f;
	/** 頂点をスナップする仮想グリッドの縦方向の解像度です。小さいほど頂点のガタつきが大きくなります。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Geometry", meta=(ClampMin=16, ClampMax=1080)) float SnapResolutionY = 120.f;
	/**
	 * これより大きいBoundsの半径（cm）を持つObjectは、スナップとアフィンを弱めて外します。0 は制限なしです。
	 * 2枚の三角形だけの巨大な地面や壁は、そのままだと数十cm傾き、下に重なった面が見えてしまうためです。
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Geometry", meta=(ClampMin=0, ClampMax=100000)) float SnapMaxObjectRadius = 1500.f;
	/**
	 * Boundsの高さ／幅の比がこれより小さい、床のような平たいObjectはスナップしません。0 は全てスナップします。
	 * 細かく分割した広場・道・水面をスナップすると、輪郭がギザギザになって地面との間に隙間が開くためです。
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Geometry", meta=(ClampMin=0, ClampMax=1)) float SnapFlatRatio = 0.08f;
	/** 三角形ごとのテクスチャ座標を、遠近補正せず画面上で線形に補間する強さです（PS1のテクスチャの歪み）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Geometry", meta=(ClampMin=0, ClampMax=1)) float AffineAmount = 0.f;
	/** 元のテクスチャサイズに関係なく、仮想テクセルのグリッドで最近傍サンプリングしたように見せる強さです。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Geometry", meta=(ClampMin=0, ClampMax=1)) float TexelSnapStrength = 0.f;
	/** UV 1単位あたりの仮想テクセル数です（ワールド座標で貼るMaterialでは1タイルあたり）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Geometry", meta=(ClampMin=4, ClampMax=1024)) float TextureResolution = 64.f;
	/** テクスチャのMipの偏りです。正の値ほど低いMipを使ってぼやけます（N64の低解像度でフィルタされたテクスチャ）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Geometry", meta=(ClampMin=-2, ClampMax=6)) float TextureMipBias = 0.f;

	// --- パイプライン（実行中だけの切り替え。プリセットをOFFにすると全て元に戻す） ---
	/** 有効な間 r.AntiAliasingMethod を0にします。TSR／TAAは仮想ピクセルの格子と頂点スナップをにじませるためです。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Pipeline") bool bDisableTemporalAA = false;
	/**
	 * ポストプロセスで反射とAmbient Occlusionを切り、PS1時代のような単純な陰影にします。
	 * Lumen GIは切りません（切るとSky Lightだけで照らされる影の面がほぼ真っ黒になるため）。
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Pipeline") bool bSimplifyLighting = false;
	/** ポストプロセスでBloom・Motion Blur・Film Grain・レンズ効果を切ります。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Pipeline") bool bDisableModernPostFX = false;
	/** World内のVolumetric Cloudを非表示にします（OFFで戻します）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Pipeline") bool bHideVolumetricClouds = false;
	/** 仮想解像度で実際に描画します（r.ScreenPercentageと最近傍の拡大）。ゲームのWorldでのみ効きます。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Pipeline") bool bLowResolutionRender = false;
};

/** 1つの数値パラメータの記述。パラメータ名・スライダーの範囲・使う側の正本。 */
struct RETRORENDER_API FRetroParameterDescriptor
{
	/** MaterialとMPCのパラメータ名（コンソールコマンドとUIの表示にも使う）。 */
	const TCHAR* Name;
	/** FRetroRenderParametersの対応するメンバー。 */
	float FRetroRenderParameters::* Member;
	/** スライダーと値の下限。 */
	float Min;
	/** スライダーと値の上限。 */
	float Max;
	/** 値を書き込む先（ポストプロセスMaterialかMPCか）。 */
	ERetroParameterTarget Target;
	/** CRTの表示レイヤーに属するか。CRTの重ね掛けでCRTプリセットから写す対象。 */
	bool bCRTLayer;
};
RETRORENDER_API TConstArrayView<FRetroParameterDescriptor> GetRetroParameterDescriptors();
RETRORENDER_API FString RetroPresetName(ERetroRenderPreset Preset);
RETRORENDER_API bool RetroPresetFromName(const FString& Name, ERetroRenderPreset& OutPreset);
/** 各プリセットの既定値（公開された値が無いものは推定値）。 */
RETRORENDER_API FRetroRenderParameters MakeDefaultRetroPreset(ERetroRenderPreset Preset);
/** CRTの表示レイヤー（走査線・マスク・湾曲・にじみ・周辺減光）をSourceからTargetへ写す。 */
RETRORENDER_API void ApplyRetroCRTLayer(FRetroRenderParameters& Target, const FRetroRenderParameters& Source);

/** 画面のドット感・色・頂点の揺れ・CRT表現を、描画プリセットごとに設定するDataAsset。 */
UCLASS(BlueprintType, meta = (ToolTip = "画面のドット感・色・頂点の揺れ・CRT表現を描画プリセットごとに設定します。"))
class RETRORENDER_API URetroRenderPresetData : public UDataAsset
{
	GENERATED_BODY()
public:
	URetroRenderPresetData();
	/** 描画プリセットの設定です。配列の順番は OFF、PS1、N64、PS2、CRT です。変更したいプリセットの要素を開いて調整します。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Presets (描画プリセット)", EditFixedSize) TArray<FRetroRenderParameters> Presets;
};
