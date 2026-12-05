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

	/** 現在の段階です。 */
	EBoarEscapeTurnPhase GetPhase() const { return State.Phase; }

	/** 直前の段階です（加速の開始が切り返しの後か、逃走開始の旋回の後かの区別に使います）。 */
	EBoarEscapeTurnPhase GetPreviousPhase() const { return State.PreviousPhase; }

	/** 逃げている相手です（見失っても直前の相手を返します）。 */
	const AActor* GetThreat() const { return State.Threat.Get(); }

	/** 旋回開始時に固定した旋回先のYaw（度）です。 */
	float GetTurnTargetYaw() const { return State.TurnTargetYaw; }

	/** 維持方向が設定済みか返します。 */
	bool HasHeading() const { return State.bHasHeading; }

	/** 維持している逃走方向です。 */
	const FVector& GetHeading() const { return State.Heading; }

	/** 直近の切り返しの理由です。 */
	EBoarEscapePivotReason GetLastPivotReason() const { return State.LastPivotReason; }

	/** 旋回・切り返しの途中（Noneでも加速でもない）か返します。この間は新しい切り返しを始めません。 */
	bool IsTurnInProgress() const;

	/** 逃走Stateを抜けてからの秒数です。 */
	double GetSecondsSinceExit(double Now) const { return Now - State.LastExitTime; }

	// ---- 旋回の計算 ----
	/** 今の向きから旋回先までの角度（度、-180〜180）です。 */
	float GetRemainingTurnYaw(float CurrentYaw) const;

	/**
	 * 決めた回転方向（TurnSign）に沿って、旋回速度の分だけ旋回先へ向きを進めます。逆回りで近道し直しません。
	 * 残り0.5度未満なら旋回先のYawにそろえて到達とします。状態は変えません（向きの適用は呼び出し側）。
	 */
	FBoarEscapeRotationStep StepRotation(float CurrentYaw, float RateDegreesPerSecond, float DeltaSeconds) const;

	/** 今の段階で向きを変える速度（度/秒）です。向きを変えない段階（減速・加速・None、踏ん張り中に向きを保つ設定の踏ん張り）は未設定です。 */
	TOptional<float> GetPhaseRotationRate(const FBoarEscapeTurnSettings& Settings) const;

	/** 段階の経過秒数と旋回の到達（bTurnReached：このフレームの旋回で到達した）から、次に行う切り替えを決めます。状態は変えません。 */
	EBoarEscapeTurnStep EvaluateTurnStep(bool bTurnReached, const FBoarEscapeTurnSettings& Settings) const;

	// ---- 控えた逃走への再開 ----
	/**
	 * 控えた逃走へ戻れるかを判断し、戻れるなら維持方向・旋回方向・方向維持を再開します（控えは必ず取り出し、相手は更新します）。
	 * 「同じ逃走か」は抜けてからの時間だけでなく、相手と、逃げ切って終えていないかでも判断します。
	 * @param Now ゲーム時間（秒）。Worldが無いときは負の値を渡します（Unavailable）。
	 * @param Location ResumedCommitのとき、方向維持の距離を測り直す起点です。
	 * @return ContinueTurnとRestartCommitは、段階の切り替え・停止・方向維持の開始を呼び出し側が行います。
	 */
	FBoarEscapeResumeDecision BeginResume(double Now, const AActor* Threat, bool bCaptured, float CurrentYaw, const FVector& Location,
	                                      const FBoarEscapeTurnSettings& Settings);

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
