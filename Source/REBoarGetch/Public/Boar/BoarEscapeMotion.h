#pragma once

#include "CoreMinimal.h"
#include "Boar/BoarEscapeMotionTypes.h"

struct FBoarEscapeTurnSettings;

/**
 * 逃走時の状態遷移・方向維持・旋回を管理する。WorldやActorは持たず、時刻（Now：ゲーム時間・秒）・向き・位置は引数で受け取る。
 * 状態の書き換えはこのクラスの関数だけで行い、エンジン側の操作（向き・速度・Montage・停止）とログは呼び出し側（ABoarBase）が行う。
 */
class REBOARGETCH_API FBoarEscapeMotion
{
public:
	// ---- 状態の窓口 ----
	/** 逃走状態を読みます。 */
	const FBoarEscapeMotionState& GetState() const { return State; }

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

	// ---- 段階の進行 ----
	/** 段階を切り替えます。変わったかを返します。Braceに入るときは、残りの角度（CurrentYawから旋回先まで）から旋回速度を決めます。
	 *  Noneに入るときは旋回方向を0にします。 */
	bool SetPhase(EBoarEscapeTurnPhase NewPhase, double Now, float CurrentYaw, const FBoarEscapeTurnSettings& Settings);

	/** 現在の段階の経過秒数を進めます。 */
	void AdvancePhase(float DeltaSeconds);

	/** 逃走開始・切り返しの後の加速（開始時の速度割合と加速時間）を決めます。 */
	void SetAcceleration(float StartRatio, float Duration);

	// ---- 逃走の開始・終了 ----
	/** 新しい逃走を始めます。逃げ切り判定の開始時刻をNowにし、見失った時刻を消します。 */
	void BeginSession(double Now);

	/** 逃走開始の旋回の旋回先と方向を決めます。YawDelta：今の向きから旋回先までの角度（正で右）。 */
	void BeginStartTurn(float TargetYaw, float YawDelta);

	/** 切り返しを始めます。旋回先・方向・理由・回数・計測値を記録し、方向維持を止めます（旋回を終えて走り出してから始め直す）。
	 *  旋回速度は踏ん張り（Brace）の開始時に決めます。 */
	void BeginPivot(double Now, float TargetYaw, float YawDelta, EBoarEscapePivotReason Reason, float ThreatDistance);

	/** 中断した旋回を再開するときの旋回方向を、残りの角度から決め直します。 */
	void SetTurnDirection(float YawDelta);

	/** 逃走Stateを抜けた時刻を記録します（直後の再入を「継続」と判定するため）。 */
	void MarkExit(double Now);

	/** 逃走相手を設定します。nullptrなら直前の相手を残します。 */
	void SetThreat(const AActor* Threat);

	// ---- デバッグ計測 ----
	/** 切り返し中の逃走相手との最短距離を更新します。負の距離（相手なし）は無視します。 */
	void TrackPivotThreatDistance(float ThreatDistance);

	/** 切り返しの計測を終えます（加速を終えたとき）。 */
	void EndPivotTiming();

private:
	/** 逃走システムのRuntime状態。 */
	FBoarEscapeMotionState State;
};
