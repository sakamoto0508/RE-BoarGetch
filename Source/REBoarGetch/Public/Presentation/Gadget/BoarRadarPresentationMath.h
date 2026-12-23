#pragma once

#include "CoreMinimal.h"

/**
 * ボアレーダーの電子ビープの発音タイミングを決める状態です（World・Timerを使わない値の型）。
 * 演出側のTickから毎フレーム「表示用の探知強度」と「対象の有無」を渡し、発音すべきフレームだけtrueを返します。
 * 強度が変わっても待ち時間を作り直さず、残り時間を新しい間隔へ縮めるだけなので、対象の切替で連打・重複しません。
 */
struct REBOARGETCH_API FBoarRadarBeepScheduler
{
	/**
	 * 強度からビープ間隔（秒）を求めます。強度0で最長、1で最短の線形補間です。
	 * Min・Maxが逆でも短い方を最短として扱います。
	 */
	static float ComputeInterval(float Strength, float MinInterval, float MaxInterval);

	/**
	 * 経過時間を進め、このフレームで発音するならtrueを返します（1回の呼び出しで鳴るのは最大1回）。
	 * @param DeltaSeconds  前回からの経過時間（秒、ゲーム時間）。
	 * @param Strength      表示用の探知強度（0〜1）。
	 * @param bHasTarget    探知対象がいるか。いない・強度0なら無音で、次に対象を捉えたときは待たずに鳴らします。
	 */
	bool Update(float DeltaSeconds, float Strength, bool bHasTarget, float MinInterval, float MaxInterval);

	/** 無音の状態へ戻します（使用終了時）。 */
	void Reset();

	/** 発音中（対象を捉えて間隔を刻んでいる）か。 */
	bool IsSounding() const { return bSounding; }

	/** 次の発音までの残り時間（秒）。無音中は0です。 */
	float GetTimeUntilNextBeep() const { return TimeUntilNextBeep; }

private:
	float TimeUntilNextBeep = 0.0f;
	/** 前回の発音からの経過時間。対象を一瞬見失ってすぐ捉え直したとき、最短間隔より早く鳴らさないために使います。 */
	float TimeSinceLastBeep = TNumericLimits<float>::Max();
	bool bSounding = false;
};

/** 頭上HUDと端末画面が共有する、探知強度からの見た目の計算です。 */
struct REBOARGETCH_API FBoarRadarPresentationMath
{
	/**
	 * 強度に応じた色です。WarmStartまでは通常色、WarmStart〜WarmFullで通常色→中間色（黄）、
	 * WarmFull〜StrongFullで中間色→最大反応色（赤）へ線形に変化し、StrongFull以上は最大反応色です。
	 */
	static FLinearColor EvaluateSignalColor(float Strength, const FLinearColor& NormalColor, const FLinearColor& WarmColor,
		const FLinearColor& StrongColor, float WarmStart, float WarmFull, float StrongFull);

	/** 表示用の強度を目標へ指数的に近づけます。Speedが0以下なら補間せず目標値を返します。 */
	static float SmoothSignal(float Current, float Target, float DeltaSeconds, float Speed);

	/**
	 * 波形の位相を進めます。速度（周/秒）は強度0でIdleCyclesPerSecond、1でStrongCyclesPerSecondの線形補間です。
	 * 端末のMaterialは位相の1倍と1.7倍の正弦を重ねるため、両方が連続する20πで折り返します。
	 */
	static float AdvanceWavePhase(float Phase, float DeltaSeconds, float Strength, float IdleCyclesPerSecond, float StrongCyclesPerSecond);

	/**
	 * 波形の縦位置（-1〜1に振幅を掛けた値）です。端末の画面と同じ形（包絡線 × 2つの正弦）で、u は横方向の0〜1です。
	 * @param Cycles 画面の横幅に入る主波の周期数。
	 */
	static float EvaluateWave(float U, float Phase, float Amplitude, float Cycles);
};
