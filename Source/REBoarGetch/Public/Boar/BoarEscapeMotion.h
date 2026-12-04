#pragma once

#include "CoreMinimal.h"
#include "Boar/BoarEscapeMotionTypes.h"

struct FBoarEscapeTurnSettings;

/** 逃走時の状態遷移・方向維持・旋回を管理する。 */
class REBOARGETCH_API FBoarEscapeMotion
{
public:
	// ---- 状態の窓口 ----
	/** 逃走状態を読みます。 */
	const FBoarEscapeMotionState& GetState() const { return State; }
	/** 移行中だけの書き込み口です。*/
	FBoarEscapeMotionState& GetMutableState() { return State; }

	// ---- 旋回・切り返しの段階 ----
	/** 切り返し中（減速〜旋回）か返します。 */
	bool IsPivoting() const;

	/** その場で止まっている段階（逃走開始の旋回・踏ん張り・停止）か返します。 */
	bool IsMovementHeld() const;

	/** 旋回方向です。+1で右（時計回り）、-1で左、旋回していないときは0です。 */
	float GetTurnDirection() const;

	/** 現在の旋回速度（度/秒）です。旋回していないときは0です。*/
	float GetTurnRate(const FBoarEscapeTurnSettings& Settings) const;

	/** 逃走中の速度倍率（減速・停止・加速）です。 */
	float GetSpeedScale(const FBoarEscapeTurnSettings& Settings) const;

	// ---- 方向維持と切り返しの判定 ----
	/** 方向維持の経過秒数です。始まっていないときは負の値です。 */
	float GetCommitElapsed(double Now) const;

	/** 方向維持の残り秒数です。始まっていない（旋回中など）ときは負の値です。 */
	float GetCommitRemaining(double Now, const FBoarEscapeTurnSettings& Settings) const;

	/** 方向維持時間（N秒）を過ぎ、方向を再評価する時期か返します。旋回中・方向維持が始まっていないときはfalseです。 */
	bool IsCommitExpired(double Now, const FBoarEscapeTurnSettings& Settings) const;

	/** 方向維持を始めてからの水平移動距離（cm）です。始まっていないときは負の値です。 */
	float GetCommitDistance(const FVector& CurrentLocation) const;

	/** 連続切り返しの抑制中か返します（前回の切り返し・逃走開始旋回を終えてからMinPivotInterval未満）。 */
	bool IsPivotCoolingDown(double Now, const FBoarEscapeTurnSettings& Settings) const;

	/** 切り返しの判定角度（度）です。基準は維持方向、無ければ CurrentYaw です。 */
	float GetReferenceYawDelta(const FVector& Direction, float CurrentYaw) const;

	/** 維持方向を変えます。方向維持時間は変えません（新しい方向を確定するときはCommitEscapeHeadingを使います）。 */
	void SetHeading(const FVector& Direction);

	/** 方向維持（N秒）を今から始めます。bFromTurnEnd：逃走開始旋回・切り返しを終えて走り出した（連続切り返し抑制の基準にもする）。 */
	void StartCommit(double Now, const FVector& Location, bool bFromTurnEnd);

	/** 逃走の段階・維持方向・方向維持・再開用の控えを戻します。 
	 * 前回の時刻（LastExitTime・LastPivotEndTime）、逃走の開始時刻、相手は、再入・再開の判定に使うため戻しません。
	 * 戻す前に段階が動いていた（None以外だった）かを返します。 */
	bool Reset();

	/** 再開用の控えを作ります（Resetの前に呼びます）。再開できない（無効・方向なし）ときは bValid=false です。 */
	FBoarSuspendedEscape MakeSuspended(double Now, const FBoarEscapeTurnSettings& Settings) const;

	/** 控えを保存します（Resetの後に呼びます。Resetは控えを消すため）。 */
	void SetSuspended(const FBoarSuspendedEscape& Suspended);

	/** 控えを取り出して無効にします。控えがなかったときは bValid=false のものを返します。 */
	FBoarSuspendedEscape ConsumeSuspended();

	/** 控えた経過秒数を引き継いで、方向維持を再開します（別Stateにいた時間は数えません）。 */
	void ResumeCommit(double Now, const FVector& Location, float CommitElapsed);

	/** 逃げ切り判定を1フレーム進めます。見失った時刻・逃走の開始時刻を更新し、呼び出し側が反応すべき結果を返します。
	 *  bActive：逃走中で相手がいる。bThreatPerceived：逃走相手を認識している。bOtherPerceived：別の相手を認識している。 */
	FBoarEscapeThreatHoldResult UpdateThreatHold(double Now, bool bActive, bool bThreatPerceived, bool bOtherPerceived,
	                                             const FBoarEscapeTurnSettings& Settings);

private:
	/** 逃走システムのRuntime状態。 */
	FBoarEscapeMotionState State;
};
