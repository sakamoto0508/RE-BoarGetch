#pragma once

#include "CoreMinimal.h"
#include "BoarEscapeMotionTypes.generated.h"

/** 逃走開始の旋回と、逃走中の大きな切り返しの段階です。AnimBPはこれを読んで見た目を切り替えます。 */
UENUM(BlueprintType)
enum class EBoarEscapeTurnPhase : uint8
{
	/** 通常の走行です。 */
	None,
	/** 逃走開始時、その場で素早く逃走方向へ向きを変えています。 */
	StartTurn,
	/** 切り返しのため減速しています。 */
	Decelerate,
	/** 停止して踏ん張りながら、切り返し先へ向きを変えています。 */
	Brace,
	/** 踏ん張った姿勢で止まったまま、切り返し先への向き変えを終えます（終わったら加速へ）。 */
	Hold,
	/** 逃走開始・切り返しの後に加速しています。 */
	Accelerate,
};

/** 切り返し（BrakeAndPivot）を始めた理由です。処理は共通で、デバッグと調整の区別にだけ使います。 */
UENUM(BlueprintType)
enum class EBoarEscapePivotReason : uint8
{
	None,
	/** 方向維持時間（N秒）の終わりの再評価で、プレイヤーから離れる方向が維持方向と大きく違う（回り込まれた）。 */
	Reevaluate,
	/** 進路の先が障害物・NavMesh端で、到達可能な別方向へ大きく向きを変える。 */
	NaturalObstacle,
};

/** 逃走中の相手（プレイヤー）を認識しているか、見失ったか、逃げ切ったかの状態です。 */
enum class EBoarEscapeThreatHold : uint8
{
	/** 逃走していない・逃走が始まっていない。 */
	Inactive,
	/** 相手を認識している。 */
	Perceived,
	/** 別の相手を認識している（何もしない）。 */
	Other,
	/** 見失っているが、まだ逃げ切っていない。 */
	Holding,
	/** 逃げ切った（この呼び出しで開始時刻を消した）。 */
	Escaped,
};

/** SuspendEscapeで控えた逃走です。同じ相手の逃走へすぐ戻ったとき（TryResumeEscape）に再開するために使います。 */
struct FBoarSuspendedEscape
{
	/** 再開できる控えがあるか。falseなら他の値は使いません。 */
	bool bValid = false;
	/** 控えた時点の維持方向（水平の単位ベクトル）。 */
	FVector Heading = FVector::ForwardVector;
	/** 控えた時点の方向維持の経過秒数です。旋回中に控えたときは負の値です。 */
	float CommitElapsed = -1.0f;
	/** 控えた時点の旋回・切り返しの段階。 */
	EBoarEscapeTurnPhase Phase = EBoarEscapeTurnPhase::None;
};

/** 旋回を1フレーム進めた結果です（FBoarEscapeMotion::StepRotation）。 */
struct FBoarEscapeRotationStep
{
	/** 進めた後のYaw（度）。到達したときは旋回先のYawそのものです。 */
	float Yaw = 0.0f;
	/** 旋回先に到達したか（残り0.5度以下）。 */
	bool bReached = false;
};

/** 旋回・切り返しの段階を1フレーム進めたときに、呼び出し側が行う切り替えです（FBoarEscapeMotion::EvaluateTurnStep）。 */
enum class EBoarEscapeTurnStep : uint8
{
	/** 今の段階を続ける。 */
	Continue,
	/** 逃走開始の旋回を回り切った（逃走開始の加速へ）。 */
	StartTurnFinished,
	/** 減速を終えた（踏ん張りへ。慣性で滑らないよう止め切る）。 */
	EnterBrace,
	/** 踏ん張りを終えた（止まったままの旋回へ）。 */
	EnterHold,
	/** 切り返しの停止時間を終えた（回り切れなかった分を合わせてから、切り返しの加速へ）。 */
	PivotTurnFinished,
	/** 加速を終えた（通常の走行へ）。 */
	AccelerationFinished,
};

/** 控えた逃走へ戻れるか（FBoarEscapeMotion::BeginResume）の結果です。 */
enum class EBoarEscapeResumeResult : uint8
{
	/** 控えが無い・Worldが無い（ログを出さずに新しい逃走として始める）。 */
	Unavailable,
	/** 旋回・切り返しが無効。 */
	Disabled,
	/** 捕獲済み。 */
	Captured,
	/** 相手がいない・別の相手。 */
	DifferentThreat,
	/** 抜けてから時間が経ちすぎた。 */
	GapTooLong,
	/** 逃げ切って終えた逃走（次は新しい逃走）。 */
	AlreadyEscaped,
	/** 旋回の途中で抜けた：同じ種類の旋回を続ける（ResumePhaseへ入り、止まる）。 */
	ContinueTurn,
	/** 旋回は終わっていた：方向維持を今から始める（走り出しと同じ）。 */
	RestartCommit,
	/** 走行中に抜けた：方向維持の経過秒数を引き継いで再開した。 */
	ResumedCommit,
};

/** FBoarEscapeMotion::BeginResumeの結果です。 */
struct FBoarEscapeResumeDecision
{
	/** 保存した逃走状態から旋回・走行を再開できるかを呼び出し側に伝える判定。 */
	EBoarEscapeResumeResult Result = EBoarEscapeResumeResult::Unavailable;
	/** 逃走Stateを抜けてからの秒数（ログ用）。Worldが無いときは0です。 */
	double Gap = 0.0;
	/** ContinueTurnのとき入る段階（逃走開始の旋回はStartTurn、切り返しは踏ん張りからやり直すのでBrace）。 */
	EBoarEscapeTurnPhase ResumePhase = EBoarEscapeTurnPhase::None;
	/** ContinueTurnのときの残りの角度（度、ログ用）。 */
	float RemainingYaw = 0.0f;

	/** 同じ逃走として再開したか（ContinueTurn・RestartCommit・ResumedCommit）。 */
	bool IsResumed() const
	{
		return Result == EBoarEscapeResumeResult::ContinueTurn || Result == EBoarEscapeResumeResult::RestartCommit
			|| Result == EBoarEscapeResumeResult::ResumedCommit;
	}
};

/** FBoarEscapeMotion::UpdateThreatHoldの結果です。秒数は判定で時刻を消す前の値なので、呼び出し側はこれをログに使います。 */
struct FBoarEscapeThreatHoldResult
{
	/** 呼び出し側が反応すべき状態です（Holdingなら相手を認識し続ける）。 */
	EBoarEscapeThreatHold Outcome = EBoarEscapeThreatHold::Inactive;
	/** このフレームで見失い始めた（ログ用）。OutcomeはHoldingかEscapedと同時に起きます。 */
	bool bJustLost = false;
	/** 見失っていた相手を再認識した（ログ用）。 */
	bool bReacquired = false;
	/** 見失ってからの秒数（ログ用）。見失っていないときは負の値です。 */
	float LostSeconds = -1.0f;
	/** 逃走開始からの秒数（ログ用）。見失っていないときは負の値です。 */
	float SessionSeconds = -1.0f;
};

/**
 * ABoarBaseの逃走モーションの状態です（逃走開始の旋回・大きな切り返し・方向維持・逃げ切り判定）。
 * 判断（いつ・どちらへ逃げるか）はEscape Taskが持ち、ここには段階の進行と移動・向きの制御に必要な値だけを置きます。
 * ResetEscapeMotion（逃走の終了・捕獲・解放）で戻すのは段階・方向・控えなど一部だけです。前回の時刻（LastExitTime・
 * LastPivotEndTime）、逃走の開始時刻・相手、旋回先は、終了直後の再入・再開の判定に使うため残します。
 */
USTRUCT()
struct FBoarEscapeMotionState
{
	GENERATED_BODY()

	// ---- 旋回・切り返しの段階 ----
	/** 現在の旋回・切り返しの段階です。 */
	UPROPERTY(VisibleInstanceOnly, Category = "EscapeTurn")
	EBoarEscapeTurnPhase Phase = EBoarEscapeTurnPhase::None;
	/** 直前の段階です（加速の開始が切り返しの後か、逃走開始の旋回の後かを見た目側で区別するため）。 */
	EBoarEscapeTurnPhase PreviousPhase = EBoarEscapeTurnPhase::None;
	/** 現在の段階に入ってからの経過秒数です。 */
	float PhaseElapsed = 0.0f;
	/** 旋回開始時に固定した目標Yaw（度）です。旋回中に再抽選しません。 */
	float TurnTargetYaw = 0.0f;
	/** 旋回の向き（+1右 / -1左、旋回していないときは0）です。 */
	float TurnSign = 0.0f;
	/** 加速を始める速度割合（0〜1）です（逃走開始と切り返しで異なる）。 */
	float AccelerationStartRatio = 1.0f;
	/** 目標速度まで加速する時間（秒）。 */
	float AccelerationDuration = 0.0f;
	/** 今回の切り返しの旋回速度（度/秒）です。踏ん張り（Brace）の開始時に、残り角度をBrace＋Holdの時間で回り切れる値に決めます。 */
	float PivotTurnRate = 0.0f;

	// ---- 維持方向と方向維持（N秒） ----
	/** 維持している逃走方向（水平の単位ベクトル）です。ResetEscapeMotionで無効にします。 */
	FVector Heading = FVector::ForwardVector;
	/** Headingが設定済みか。 */
	bool bHasHeading = false;
	/** 方向維持の開始時刻（ゲーム時間・秒）です。旋回中は-1です。 */
	double CommitStartTime = -1.0;
	/** 方向維持を始めたワールド座標。 */
	FVector CommitStartLocation = FVector::ZeroVector;

	// ---- 前回の時刻（連続切り返しの抑制・再入の判定） ----
	/** 前回の切り返しを始めた時刻（ゲーム時間・秒）。 */
	double LastPivotTime = -1.0e9;
	/** 前回の切り返し・逃走開始旋回を終えて再加速を始めた時刻です。連続切り返しの抑制（MinPivotInterval）の基準です。 */
	double LastPivotEndTime = -1.0e9;
	/** 前回、逃走Stateを抜けた時刻（ゲーム時間・秒）。 */
	double LastExitTime = -1.0e9;
	/** 直近の切り返しの理由です。 */
	EBoarEscapePivotReason LastPivotReason = EBoarEscapePivotReason::None;

	// ---- 逃走の継続（逃げ切り判定） ----
	/** 今回の逃走を始めた時刻（ゲーム時間・秒）。逃げ切って終えたら負の値です。 */
	double SessionStartTime = -1.0;
	/** 逃走相手を見失った時刻（ゲーム時間・秒）。見えている間は負の値です。 */
	double ThreatLostTime = -1.0;
	/** 逃げている相手です。見失っても直前の相手を保持します（寿命は延ばさない）。 */
	TWeakObjectPtr<const AActor> Threat;
	/** 別Stateへの遷移で控えた逃走です。 */
	FBoarSuspendedEscape Suspended;

	// ---- デバッグ計測（捕獲チャンスが届く距離だったかの検証用） ----
	/** 今回の切り返しの開始時刻（ゲーム時間・秒）。 */
	double PivotStartTime = -1.0;
	/** 切り返し開始時の逃走相手との水平距離（cm）。 */
	float PivotStartThreatDistance = -1.0f;
	/** 切り返し中の逃走相手との最短水平距離（cm）。 */
	float PivotMinThreatDistance = -1.0f;
	/** 切り返しで止まった（踏ん張りを始めた）時刻（ゲーム時間・秒）。 */
	double PivotHeldStartTime = -1.0;
	/** 逃走開始の旋回の発動回数。 */
	int32 StartTurnCount = 0;
	/** 切り返しの発動回数。 */
	int32 PivotCount = 0;
};
