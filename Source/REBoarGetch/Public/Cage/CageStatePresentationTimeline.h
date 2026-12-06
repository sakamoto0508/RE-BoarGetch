#pragma once

#include "CoreMinimal.h"
#include "CageStatePresentationTimeline.generated.h"

/**
 * 檻の破壊（電気ショート→柵の消失→機能停止）と復旧（台座の再起動→ホログラム再構築）の演出時間（秒、ゲーム時間）。
 * 破壊側は破壊成立からの経過、復旧側はGameplayの復旧予定時点までの残り時間で表す。
 * 復旧待ち時間そのものはACage::RespawnDelayが正本であり、ここには持たない。
 */
USTRUCT(BlueprintType)
struct REBOARGETCH_API FCageStatePresentationTimings
{
	GENERATED_BODY()

	/** 破壊成立から、檻全体へ青白い電気が走り終えるまで（秒）。短い発光と火花のBurstはこの時点で出る。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, meta = (ClampMin = "0.0", Units = "s"))
	float ElectricRunDuration = 0.15f;

	/** 破壊成立から、発光と火花のBurstが終わり柵の消失が始まるまで（秒）。ElectricRunDuration以上。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, meta = (ClampMin = "0.0", Units = "s"))
	float BurstEndTime = 0.25f;

	/** 破壊成立から、柵・上部構造が消え終わり機能停止表示になるまで（秒）。BurstEndTime以上。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, meta = (ClampMin = "0.0", Units = "s"))
	float DissolveEndTime = 0.6f;

	/** 復旧予定時点の何秒前に台座を再起動（警告灯の消灯・シアンの点灯）するか（秒）。再構築演出全体の長さ。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, meta = (ClampMin = "0.0", Units = "s"))
	float ReconstructLeadTime = 0.8f;

	/** 復旧予定時点の何秒前にホログラムが現れ、下から上への再構築を始めるか（秒）。ReconstructLeadTime以下。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, meta = (ClampMin = "0.0", Units = "s"))
	float HologramLeadTime = 0.6f;

	/** 復旧予定時点の何秒前に再構築ラインが最上部へ届くか（秒）。HologramLeadTime未満。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, meta = (ClampMin = "0.0", Units = "s"))
	float BuildCompleteLeadTime = 0.1f;

	/** ホログラムが現れてから不透明度が最大になるまで（秒）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, meta = (ClampMin = "0.0", Units = "s"))
	float HologramFadeInTime = 0.1f;

	/** 復旧成立時に台座から広がるリングの長さ（秒）。Niagaraの寿命として渡す。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, meta = (ClampMin = "0.01", Units = "s"))
	float RestoreRingDuration = 0.25f;
};

/** ある時点で檻の見た目へ反映する演出量。値はすべて0～1で、Materialと再構築VFXの入力になる。 */
struct REBOARGETCH_API FCageStatePresentationFrame
{
	/** 電気ショートの発光量（1＝最大）。 */
	float ShortCircuit = 0.f;

	/** 柵・上部構造の残り具合（1＝全体が実体、0＝台座だけ）。再構築中は実体化ラインの高さの割合。 */
	float FrameRemain = 1.f;

	/** 消失・実体化ライン（切断面の縁）を光らせるか（0／1）。 */
	float CutEdge = 0.f;

	/** 機能停止の暗さ（1＝通常の発光を消灯して暗くする）。 */
	float Disabled = 0.f;

	/** 赤い警告灯を点滅させるか（0／1）。 */
	float Warning = 0.f;

	/** 台座の再起動を示すシアンの点灯量（1＝最大）。 */
	float Reboot = 0.f;

	/** ホログラムの不透明度（0＝非表示）。 */
	float Hologram = 0.f;

	/** 復旧予定時点に向けた再構築の最中か。 */
	bool bReconstructing = false;
};

/**
 * 檻の状態演出の進行を計算する。World・Actorを触らない純粋な計算で、入力が同じなら結果も同じ。
 * Gameplayの破壊・復旧の成立は判断しない（破壊中であることは呼び出し側が通知で知っている前提）。
 */
struct REBOARGETCH_API FCageStatePresentationTimeline
{
	/**
	 * 破壊・復旧の演出全体に掛ける時間の倍率を返す（1＝Timings通り、1未満＝短縮）。
	 * 復旧待ち（RespawnWaitSeconds、破壊成立時点の残り秒）が破壊演出と再構築の合計より短いときは、
	 * 復旧を遅らせないよう全体を比例して縮める。0以下（即時復旧）は0を返し、演出を省略させる。
	 */
	static float ComputeTimeScale(const FCageStatePresentationTimings& Timings, float RespawnWaitSeconds);

	/**
	 * 破壊中の演出量を返す。
	 * @param ElapsedSinceBreak 破壊成立からの経過（秒、ゲーム時間）。
	 * @param RespawnRemaining  Gameplayの復旧Timerの残り（秒）。負なら復旧予定なし（再構築しない）。
	 * @param TimeScale         ComputeTimeScaleの結果。0なら破壊直後から機能停止の見た目にする。
	 */
	static FCageStatePresentationFrame Evaluate(const FCageStatePresentationTimings& Timings, float ElapsedSinceBreak,
	                                            float RespawnRemaining, float TimeScale);
};
