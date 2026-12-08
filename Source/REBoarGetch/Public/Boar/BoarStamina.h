#pragma once

#include "CoreTypes.h"

/** 種別設定から更新時に借りるスタミナ計算用の値。調整値はBoarDataAssetが所有する。 */
struct FBoarStaminaSettings
{
	/** スタミナの最大値。 */
	float MaxStamina;
	/** 消費対象の移動中にゲーム時間1秒あたりに消費する量。 */
	float DrainPerSecond;
	/** 回復中にゲーム時間1秒あたりに回復する量。 */
	float RecoveryPerSecond;
	/** 回復状態を終える残量の最大値に対する割合。 */
	float RecoverExitRatio;
	/** この種別がスタミナを使うか。 */
	bool bUseStamina;
	/** 逃走中の移動だけを消費対象にするか。 */
	bool bDrainOnlyWhileEscaping;
};

/** スタミナ更新後、呼び出し側が移動・SEに反映する結果。 */
enum class EBoarStaminaUpdate : uint8
{
	/** 非対応または最大値が無効な経路。移動速度更新・SEは発生させない。 */
	NoSideEffects,
	/** 回復状態に変化がなかったため、移動速度だけを反映する。 */
	Unchanged,
	/** スタミナ切れで回復状態に入った。 */
	Exhausted,
	/** 復帰しきい値に達して回復状態を終えた。 */
	Recovered,
};

/** Boarのスタミナ残量と回復状態を値で所有し、移動やSEに反映する遷移を返す。 */
class REBOARGETCH_API FBoarStamina
{
public:
	/** ステージ初期化で残量を種別の最大値に合わせる。使用種別の回復フラグは従来どおり保持する。 */
	void InitializeForStage(float MaxStamina, bool bUseStamina);

	/** 種別切替・檻からの解放で、残量を種別の最大値に戻し回復状態を解除する。 */
	void Reset(float MaxStamina);

	/**
	 * Actor Tickのゲーム時間（秒）と移動・逃走の状態から更新する。捕獲中・進行停止中は呼び出し側で更新を止める。
	 * DeltaSecondsが0でも、残量としきい値から回復状態を判定する。
	 */
	EBoarStaminaUpdate Update(float DeltaSeconds, bool bIsMoving, bool bIsEscaping,
		const FBoarStaminaSettings& Settings);

	/** 残量の割合を0〜1で返す。非対応の種別または最大値が無効な場合は1を返す。 */
	float GetNormalized(float MaxStamina, bool bUseStamina) const;

	float GetCurrent() const { return CurrentStamina; }
	bool IsRecovering() const { return bIsRecoveringStamina; }

private:
	/** 生成時は従来の表示初期値を持ち、種別適用後はその最大値を基準に増減する残量。 */
	float CurrentStamina = 100.0f;

	/** 枯渇後、復帰しきい値まで回復している状態か。 */
	bool bIsRecoveringStamina = false;
};
