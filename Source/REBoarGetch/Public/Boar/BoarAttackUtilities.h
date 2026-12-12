#pragma once

#include "CoreMinimal.h"

class ABoarBase;
struct FBoarChargeAttackExecutor;

/** Taskが対象固有の処理を行うために必要な、このTickの結果です。 */
enum class EBoarAttackStep : uint8
{
	Running,
	RetreatStarted,
	Completed
};

/**
 * 攻撃開始前の移動設定の控えと、攻撃が書き換えた移動速度の記録です。攻撃の終わり（完了・中断のどちらでも）に戻します。
 * 移動速度は、攻撃が最後に書いた値のままのときだけ戻します（攻撃中に逃走・スタミナ等が書いた速度を上書きしない）。
 */
struct FBoarAttackMovementSnapshot
{
	/** 控えを取ったかです。CharacterMovementが無く控えられなかったときは何も戻しません。 */
	bool bSaved = false;
	/** 攻撃開始前の移動速度です。 */
	float WalkSpeed = 0.0f;
	/** 攻撃開始前の、移動方向へ自動回転する設定です。 */
	bool bOrientRotationToMovement = false;
	/** 攻撃開始前の、Controllerの向きへ自動回転する設定です。 */
	bool bUseControllerDesiredRotation = false;
	/** 攻撃が最後に書いた移動速度です（突進・後退）。戻したら空にします。 */
	TOptional<float> AppliedWalkSpeed;
};

/**
 * 突進攻撃（檻への攻撃・プレイヤーへの攻撃）のTaskが共通で使う処理です。
 * 進行判定はExecutor、対象の選択・命中・Cooldownは各Taskが担当し、ここで移動と演出に反映します。
 * 時間と距離の判定はWorldを使わない計算として分けてあり、テストから直接確かめられます。
 */
struct REBOARGETCH_API FBoarAttackUtilities
{
	/** CharacterMovementが無いときの旋回速度（度/秒）。CharacterMovementのRotation Rateの既定値と同じ。 */
	static constexpr float FallbackTurnRate = 360.0f;

	/** 壁などで後退できないときに打ち切るため、所要時間の見積もりに掛ける倍率。 */
	static constexpr float RetreatTimeScale = 1.5f;
	/** 倍率を適用した後退の打ち切り時間に加える猶予（秒）。 */
	static constexpr float RetreatTimeMargin = 0.2f;

	//-------------------------------------------------
	// 計算（Worldを使わない）
	//-------------------------------------------------

	/** 後退を打ち切る経過時間です（速度は1cm/s未満にしません）。 */
	static float GetRetreatTimeLimit(float RetreatDistance, float RetreatSpeed);

	/** 所定距離まで下がっておらず、打ち切り時間にも達していなければ後退を続けます。距離は水平方向だけで測ります。 */
	static bool ShouldKeepRetreating(const FVector& StartLocation, const FVector& CurrentLocation,
		float RetreatDistance, float Elapsed, float TimeLimit);

	/** 控えた移動速度へ戻すかです。攻撃が書いた速度が今も残っているときだけ戻します。 */
	static bool ShouldRestoreWalkSpeed(const FBoarAttackMovementSnapshot& Snapshot, float CurrentWalkSpeed);

	/** 旋回速度の範囲で指定方向へ向き直った後のYawです（瞬時に向きを変えない）。 */
	static float GetTurnedYaw(const FRotator& Current, const FVector& Direction, float DeltaTime, float TurnRate);

	//-------------------------------------------------
	// Boarへの適用
	//-------------------------------------------------

	/** 移動設定を控え、追跡を止めて予兆を開始します。 */
	static void BeginAttack(ABoarBase& Boar, FBoarChargeAttackExecutor& Attack, FBoarAttackMovementSnapshot& Movement);

	/** 1Tickで最大1段階だけ進めます。ToTargetは水平単位方向で、硬直中の零方向は旋回なしです。 */
	static EBoarAttackStep TickAttack(ABoarBase& Boar, FBoarChargeAttackExecutor& Attack,
		FBoarAttackMovementSnapshot& Movement, float DeltaTime, const FVector& ToTarget, bool bTargetEnded = false);

	/** 未実施の復元と終了通知を消費します。予兆・突進の中断を通知した場合だけtrueです。 */
	static bool FinishAttack(ABoarBase* Boar, FBoarChargeAttackExecutor& Attack, FBoarAttackMovementSnapshot& Movement);

	/** 旋回速度の範囲で指定方向へ向き直らせます。方向が零なら何もしません。 */
	static void TurnTowards(ABoarBase& Boar, const FVector& Direction, float DeltaTime);

	/** 移動設定を控えてから、移動とAIの移動指示を止めます（攻撃の開始）。 */
	static void SaveAndStopMovement(ABoarBase& Boar, FBoarAttackMovementSnapshot& OutSnapshot);

	/** 予兆の演出（Animation・SE）を始めます。 */
	static void PlayTelegraph(ABoarBase& Boar);

	/** 固定した方向へ突進を始めます（向き・突進速度・接触の記録・演出）。書いた速度をSnapshotへ記録します。 */
	static void StartCharge(ABoarBase& Boar, const FVector& ChargeDirection, FBoarAttackMovementSnapshot& Snapshot);

	/**
	 * 突進を終えて後退を始めます（接触の記録を終え、後退速度にし、移動による自動回転を止めて攻撃対象の方を向けるようにする）。
	 * 突進の終了演出（Animation・SE）もここで通知します。書いた速度をSnapshotへ記録します。
	 */
	static void StartRetreat(ABoarBase& Boar, FBoarAttackMovementSnapshot& Snapshot);

	/** 控えた自動回転の設定へ戻します（控えが無ければ何もしません）。 */
	static void RestoreRotation(ABoarBase& Boar, const FBoarAttackMovementSnapshot& Snapshot);

	/** 移動を止め、攻撃が書いた速度が残っていれば控えた移動速度へ戻します。戻したら記録を空にし、二度目は速度に触れません。 */
	static void StopAndRestoreSpeed(ABoarBase& Boar, FBoarAttackMovementSnapshot& Snapshot);

	/** 攻撃の後片付けです（接触の記録の終了・自動回転と移動速度の復元）。完了・中断のどちらからも呼びます。 */
	static void RestoreAfterAttack(ABoarBase& Boar, FBoarAttackMovementSnapshot& Snapshot);
};
