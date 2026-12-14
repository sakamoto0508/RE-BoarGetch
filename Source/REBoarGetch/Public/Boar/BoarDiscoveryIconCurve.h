#pragma once

#include "CoreMinimal.h"
#include "BoarDiscoveryIconCurve.generated.h"

/** 発見アイコンのポップアップの時間配分と大きさの変化です。時間は表示開始からのゲーム時間（秒、Pause中は進みません）。 */
USTRUCT(BlueprintType)
struct REBOARGETCH_API FBoarDiscoveryIconTimeline
{
	GENERATED_BODY()

	/** 拡大して上へ跳ねる段階が終わる時刻（秒）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "DiscoveryIcon", meta = (ClampMin = "0.0", Units = "s"))
	float PopEndTime = 0.10f;

	/** 弾みながら等倍へ落ち着く段階が終わる時刻（秒）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "DiscoveryIcon", meta = (ClampMin = "0.0", Units = "s"))
	float SettleEndTime = 0.24f;

	/** 表示を維持し終え、縮小・Fade Outを始める時刻（秒）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "DiscoveryIcon", meta = (ClampMin = "0.0", Units = "s"))
	float FadeStartTime = 0.62f;

	/** 完全に消えて非表示になる時刻（秒）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "DiscoveryIcon", meta = (ClampMin = "0.01", Units = "s"))
	float Duration = 0.80f;

	/** 表示開始時の大きさ（等倍に対する倍率）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "DiscoveryIcon", meta = (ClampMin = "0.0"))
	float StartScale = 0.5f;

	/** 跳ねた頂点での大きさ（倍率）。アイコンの描画範囲はこの大きさまで確保します。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "DiscoveryIcon", meta = (ClampMin = "0.0"))
	float PopScale = 1.3f;

	/** 消える瞬間の大きさ（倍率）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "DiscoveryIcon", meta = (ClampMin = "0.0"))
	float EndScale = 0.6f;

	/** 跳ねた後に残る、表示位置からの持ち上がり（cm）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "DiscoveryIcon", meta = (ClampMin = "0.0", Units = "cm"))
	float PopRise = 6.0f;

	/** 等倍へ落ち着くまでの揺れの周期数。0.75で「縮みすぎて戻る」が1回入ります。0なら単調に戻ります。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "DiscoveryIcon", meta = (ClampMin = "0.0"))
	float SettleBounceCycles = 0.75f;
};

/** 発見アイコンのある時点の見た目です。 */
struct FBoarDiscoveryIconPose
{
	/** 表示中か（表示開始前・Duration以降はfalse）。 */
	bool bVisible = false;
	/** 等倍に対する大きさの倍率。 */
	float Scale = 0.f;
	/** 表示位置からの持ち上がり（cm）。 */
	float Rise = 0.f;
	/** 不透明度（0～1）。 */
	float Opacity = 0.f;
};

/** Billboardの正方形の板の中で、アイコン画像を置く範囲（板のUV、左上が0・右下が1）。 */
struct FBoarDiscoveryIconRect
{
	/** 左端のU。 */
	float U0 = 0.f;
	/** 上端のV。 */
	float V0 = 0.f;
	/** 右端のU。 */
	float U1 = 1.f;
	/** 下端のV。 */
	float V1 = 1.f;
};

/** 発見アイコンのポップアップの見た目を計算します。World・Actorを使わないので、調整値と経過時間だけで確かめられます。 */
struct REBOARGETCH_API FBoarDiscoveryIconCurve
{
	/**
	 * 表示開始からElapsed秒の見た目を返します。
	 * 時刻の設定が前後していても、各段階はPop→Settle→Hold→Fadeの順に詰めて扱います。
	 */
	static FBoarDiscoveryIconPose Evaluate(float Elapsed, const FBoarDiscoveryIconTimeline& Timeline);

	/** 板の半分の大きさ（cm）。最大の大きさ（PopScale）と持ち上がりを含めても、下端を基準に板からはみ出しません。 */
	static float GetBoardHalfSize(float IconHeight, float IconAspectRatio, const FBoarDiscoveryIconTimeline& Timeline);

	/**
	 * Poseの大きさ・持ち上がりのアイコンを、板の下端中央を基準に置いた範囲を返します。
	 * IconHeightは等倍時の画像全体の高さ（cm）、IconAspectRatioは画像の幅/高さです。
	 */
	static FBoarDiscoveryIconRect GetIconRect(const FBoarDiscoveryIconPose& Pose, float IconHeight, float IconAspectRatio,
	                                         float BoardHalfSize);
};
