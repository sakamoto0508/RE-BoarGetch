#pragma once

#include "CoreMinimal.h"
#include "SpecialCoinMotion.generated.h"

/** ステージに置かれた特別コインの待機中の回転・浮遊の調整値です。 */
USTRUCT(BlueprintType)
struct REBOARGETCH_API FSpecialCoinIdleMotion
{
	GENERATED_BODY()

	/** 鉛直軸（親のZ軸）周りの回転速度（degree/秒、ゲーム時間）。144で約2.5秒/回転。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "SpecialCoin", meta = (Units = "deg"))
	float SpinDegreesPerSecond = 144.0f;

	/** 基準位置からの上下の振れ幅（片側、cm）。取得判定の位置は動かしません。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "SpecialCoin", meta = (ClampMin = "0.0", Units = "cm"))
	float BobAmplitude = 6.0f;

	/** 上下1往復の時間（秒、ゲーム時間）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "SpecialCoin", meta = (ClampMin = "0.05", Units = "s"))
	float BobPeriod = 1.75f;
};

/** 取得演出（拡大・発光→上昇→縮小）の時間配分と大きさです。時間は取得成立からのゲーム時間（秒）。 */
USTRUCT(BlueprintType)
struct REBOARGETCH_API FSpecialCoinCollectTimeline
{
	GENERATED_BODY()

	/** 拡大と発光が最大になる時刻（秒）。星Particleもこの時刻に出します。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "SpecialCoin", meta = (ClampMin = "0.0", Units = "s"))
	float PopEndTime = 0.10f;

	/** 上昇し終え、縮小を始める時刻（秒）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "SpecialCoin", meta = (ClampMin = "0.0", Units = "s"))
	float RiseEndTime = 0.30f;

	/** 縮小し切って演出が終わる時刻（秒）。終了時にActorを非表示にします。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "SpecialCoin", meta = (ClampMin = "0.01", Units = "s"))
	float Duration = 0.50f;

	/** 拡大の頂点での大きさ（等倍に対する倍率）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "SpecialCoin", meta = (ClampMin = "0.0"))
	float PopScale = 1.3f;

	/** 取得時の位置からの上昇量（cm）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "SpecialCoin", meta = (ClampMin = "0.0", Units = "cm"))
	float RiseHeight = 40.0f;

	/** 取得演出中の回転速度の倍率（待機中のSpinDegreesPerSecondに掛けます）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "SpecialCoin", meta = (ClampMin = "0.0"))
	float SpinSpeedMultiplier = 2.5f;
};

/** 待機中の回転・浮遊の位相です。基準位置への加算ではなく、位相から毎回Offsetを求めるため位置がずれません。 */
struct FSpecialCoinIdleState
{
	/** 現在の回転角（degree、0以上360未満）。 */
	float SpinDegrees = 0.f;
	/** 上下の位相（0以上1未満、1で1往復）。 */
	float BobPhase = 0.f;
};

/** 取得演出のある時点の見た目です。 */
struct FSpecialCoinCollectPose
{
	/** 演出が終わったか（Duration以降はtrue）。 */
	bool bFinished = false;
	/** 等倍に対する大きさの倍率。 */
	float Scale = 1.f;
	/** 取得時の位置からの上昇量（cm）。 */
	float Rise = 0.f;
	/** 白金色の発光の強さ（0～1）。Materialの CollectGlow へ渡します。 */
	float Glow = 0.f;
};

/** 特別コインの待機・取得演出の見た目を計算します。World・Actorを使わないので、調整値と時間だけで確かめられます。 */
struct REBOARGETCH_API FSpecialCoinMotion
{
	/**
	 * DeltaTime秒（ゲーム時間）だけ位相を進めます。角度・位相は範囲内へ折り返すので、長時間置いても精度が落ちません。
	 * SpinMultiplierは回転速度だけに掛けます（取得演出中の加速用）。
	 */
	static FSpecialCoinIdleState Advance(const FSpecialCoinIdleState& State, float DeltaTime, const FSpecialCoinIdleMotion& Motion,
	                                     float SpinMultiplier = 1.f);

	/** 位相から基準位置への上下Offset（cm、上が正）を返します。 */
	static float GetBobOffset(const FSpecialCoinIdleState& State, const FSpecialCoinIdleMotion& Motion);

	/**
	 * 取得成立からElapsed秒の見た目を返します。
	 * 時刻の設定が前後していても、各段階は拡大→上昇→縮小の順に詰めて扱います。
	 */
	static FSpecialCoinCollectPose EvaluateCollect(float Elapsed, const FSpecialCoinCollectTimeline& Timeline);
};
