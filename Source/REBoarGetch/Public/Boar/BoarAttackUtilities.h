#pragma once

#include "CoreMinimal.h"

class ABoarBase;

/** 攻撃開始前の移動設定の控えです。攻撃の終わり（完了・中断のどちらでも）に必ず戻します。 */
struct FBoarAttackMovementSnapshot
{
	/** 攻撃開始前の移動速度です。 */
	float WalkSpeed = 0.0f;
	/** 攻撃開始前の、移動方向へ自動回転する設定です。 */
	bool bOrientRotationToMovement = false;
	/** 攻撃開始前の、Controllerの向きへ自動回転する設定です。 */
	bool bUseControllerDesiredRotation = false;
};

/**
 * 突進攻撃（檻への攻撃・プレイヤーへの攻撃）のTaskが共通で使う処理です。
 * 段階の進め方と攻撃対象の扱いは各Taskが決め、ここは移動設定の控え・向き直り・突進／後退の開始と後片付けだけを行います。
 * 時間と距離の判定はWorldを使わない計算として分けてあり、テストから直接確かめられます。
 */
struct REBOARGETCH_API FBoarAttackUtilities
{
	/** CharacterMovementが無いときの旋回速度（度/秒）。CharacterMovementのRotation Rateの既定値と同じ。 */
	static constexpr float FallbackTurnRate = 360.0f;

	/** 後退の打ち切り：本来かかる時間のこの倍率＋余裕（秒）。壁などで後退できないときに止まり続けないためです。 */
	static constexpr float RetreatTimeScale = 1.5f;
	static constexpr float RetreatTimeMargin = 0.2f;

	//-------------------------------------------------
	// 計算（Worldを使わない）
	//-------------------------------------------------

	/** 後退を打ち切る経過時間です（速度は1cm/s未満にしません）。 */
	static float GetRetreatTimeLimit(float RetreatDistance, float RetreatSpeed);

	/** 所定距離まで下がっておらず、打ち切り時間にも達していなければ後退を続けます。距離は水平方向だけで測ります。 */
	static bool ShouldKeepRetreating(const FVector& StartLocation, const FVector& CurrentLocation,
		float RetreatDistance, float Elapsed, float TimeLimit);

	/** 旋回速度の範囲で指定方向へ向き直った後のYawです（瞬時に向きを変えない）。 */
	static float GetTurnedYaw(const FRotator& Current, const FVector& Direction, float DeltaTime, float TurnRate);

	//-------------------------------------------------
	// Boarへの適用
	//-------------------------------------------------

	/** 旋回速度の範囲で指定方向へ向き直らせます。方向が零なら何もしません。 */
	static void TurnTowards(ABoarBase& Boar, const FVector& Direction, float DeltaTime);

	/** 移動設定を控えてから、移動とAIの移動指示を止めます（攻撃の開始）。 */
	static void SaveAndStopMovement(ABoarBase& Boar, FBoarAttackMovementSnapshot& OutSnapshot);

	/** 予兆の演出（Animation・SE）を始めます。 */
	static void PlayTelegraph(ABoarBase& Boar);

	/** 固定した方向へ突進を始めます（向き・突進速度・接触の記録・演出）。 */
	static void StartCharge(ABoarBase& Boar, const FVector& ChargeDirection);

	/**
	 * 突進を終えて後退を始めます（接触の記録を終え、後退速度にし、移動による自動回転を止めて攻撃対象の方を向けるようにする）。
	 * 突進の終了演出（Animation・SE）もここで通知します。
	 */
	static void StartRetreat(ABoarBase& Boar);

	/** 控えた自動回転の設定へ戻します。 */
	static void RestoreRotation(ABoarBase& Boar, const FBoarAttackMovementSnapshot& Snapshot);

	/** 移動を止め、控えた移動速度へ戻します。 */
	static void StopAndRestoreSpeed(ABoarBase& Boar, const FBoarAttackMovementSnapshot& Snapshot);

	/** 攻撃の後片付けです（接触の記録の終了・自動回転と移動速度の復元）。 */
	static void RestoreAll(ABoarBase& Boar, const FBoarAttackMovementSnapshot& Snapshot);
};
