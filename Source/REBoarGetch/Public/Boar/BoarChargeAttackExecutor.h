#pragma once

#include "CoreMinimal.h"
#include "BoarChargeAttackExecutor.generated.h"

/** 両対象の突進攻撃を構成する進行フェーズです。 */
UENUM()
enum class EBoarChargeAttackPhase : uint8
{
	/** 攻撃前に停止し、プレイヤーへ突進を予告するフェーズです。 */
	Telegraph,
	/** 固定した方向へ高速移動し、接触や時間切れを待つフェーズです。 */
	Charge,
	/** 攻撃後に対象から離れ、次の行動へ移れる状態にするフェーズです。 */
	Retreat,
	/** 突進・後退後、その場で短く硬直するフェーズです。 */
	Recovery
};

/** 攻撃終了時にまだ必要な処理です。通知・復元を消費した後の再入では何も行いません。 */
enum class EBoarAttackCleanup : uint8
{
	None,
	RestoreAndNotify,
	RestoreOnly
};

/** 一個体の突進進行を値で保持します。ゲーム時間と水平位置だけで判定し、Actorには触れません。 */
struct FBoarChargeAttackExecutor
{
	/** 再入場時は前回の時間・方向・命中記録を持ち越しません。 */
	void Begin(const FVector& Forward);
	/** 負の時間を除き、現在の段階だけに加算した秒数を返します。 */
	float AdvanceTime(float DeltaTime);
	/** 予兆の終点で一度だけ方向を固定します。零方向を許すかはTaskが判断します。 */
	bool TryStartCharge(const FVector& Direction, float Duration);
	/** 檻の命中通知から同期再入しても、同じ突進のダメージを再適用させません。 */
	bool ClaimImpact();
	/** 接触・対象固有の終了条件・制限時間のいずれかで後退へ進みます。 */
	bool TryStartRetreat(bool bBlocked, bool bTargetEnded, float MaxDuration);
	/** 終了通知による位置変更を含め、実際に後退を始めるワールド位置（cm）を記録します。 */
	void RecordRetreatStart(const FVector& Location) { RetreatStart = Location; }
	/** 対象を失った場合は固定した突進方向に向いたまま後退します。 */
	FVector GetFacing(const FVector& ToTarget) const;
	/** 水平距離（cm）または後退の制限時間で必ず硬直に入ります。 */
	bool TryStartRecovery(const FVector& Location, float Distance, float Speed);
	bool IsRecoveryComplete(float Duration) const;
	/** 終了処理を外部通知より先に確定します。硬直進入時点で移動設定は復元済みです。 */
	EBoarAttackCleanup Finish();

	bool IsActive() const { return bActive; }
	EBoarChargeAttackPhase GetPhase() const { return Phase; }
	float GetElapsed() const { return Elapsed; }
	const FVector& GetChargeDirection() const { return ChargeDirection; }

private:
	void EnterPhase(EBoarChargeAttackPhase Next);

	/** 攻撃中の段階。終了後は次のBeginまで進めません。 */
	EBoarChargeAttackPhase Phase = EBoarChargeAttackPhase::Telegraph;
	/** 現在の段階に入ってからのゲーム時間（秒）。 */
	float Elapsed = 0.f;
	/** 予兆終了時に決めた水平単位方向。 */
	FVector ChargeDirection = FVector::ForwardVector;
	/** 後退距離の基準となるワールド位置（cm）。 */
	FVector RetreatStart = FVector::ZeroVector;
	/** 開始に成功し、まだ終了処理を引き受けていないか。 */
	bool bActive = false;
	/** この突進の対象への命中を処理済みか。 */
	bool bImpactClaimed = false;
};
