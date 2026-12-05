#include "Boar/BoarEscapeMotion.h"
#include "Boar/BoarDataAsset.h"

namespace
{
	/** 切り返しの旋回時間の下限（秒）。0に近いと角速度が発散するため。 */
	constexpr float MinPivotTurnTime = 0.05f;
}

bool FBoarEscapeMotion::IsPivoting() const
{
	return State.Phase == EBoarEscapeTurnPhase::Decelerate
		|| State.Phase == EBoarEscapeTurnPhase::Brace
		|| State.Phase == EBoarEscapeTurnPhase::Hold;
}

bool FBoarEscapeMotion::IsMovementHeld() const
{
	return State.Phase == EBoarEscapeTurnPhase::StartTurn
		|| State.Phase == EBoarEscapeTurnPhase::Brace
		|| State.Phase == EBoarEscapeTurnPhase::Hold;
}

float FBoarEscapeMotion::GetTurnDirection() const
{
	return (IsPivoting() || State.Phase == EBoarEscapeTurnPhase::StartTurn)
		       ? State.TurnSign
		       : 0.0f;
}

float FBoarEscapeMotion::GetTurnRate(const FBoarEscapeTurnSettings& Settings) const
{
	switch (State.Phase)
	{
	case EBoarEscapeTurnPhase::StartTurn:
		return Settings.StartTurnRateDegreesPerSecond;
	case EBoarEscapeTurnPhase::Brace:
		return Settings.bHoldHeadingDuringBrace
			       ? 0.0f
			       : State.PivotTurnRate;
	case EBoarEscapeTurnPhase::Hold:
		return State.PivotTurnRate;
	default: return 0.0f;
	}
}

float FBoarEscapeMotion::GetSpeedScale(const FBoarEscapeTurnSettings& Settings) const
{
	switch (State.Phase)
	{
	case EBoarEscapeTurnPhase::Decelerate:
		return Settings.DecelerateDuration > 0.0f
			       ? 1.0f - FMath::Clamp(State.PhaseElapsed / Settings.DecelerateDuration, 0.0f, 1.0f)
			       : 0.0f;

	case EBoarEscapeTurnPhase::StartTurn:
	case EBoarEscapeTurnPhase::Brace:
	case EBoarEscapeTurnPhase::Hold:
		return 0.0f;
	case EBoarEscapeTurnPhase::Accelerate:
		return State.AccelerationDuration > 0.0f
			       ? FMath::Lerp(State.AccelerationStartRatio, 1.0f,
			                     FMath::Clamp(State.PhaseElapsed / State.AccelerationDuration, 0.0f, 1.0f))
			       : 1.0f;

	default:
		return 1.0f;
	}
}

float FBoarEscapeMotion::GetCommitElapsed(double Now) const
{
	return (State.CommitStartTime >= 0.0)
		       ? static_cast<float>(Now - State.CommitStartTime)
		       : -1.0f;
}

float FBoarEscapeMotion::GetCommitRemaining(double Now, const FBoarEscapeTurnSettings& Settings) const
{
	const float Elapsed = GetCommitElapsed(Now);
	return Elapsed < 0.0f ? -1.0f : FMath::Max(0.0f, Settings.DirectionCommitDuration - Elapsed);
}

bool FBoarEscapeMotion::IsCommitExpired(double Now, const FBoarEscapeTurnSettings& Settings) const
{
	const float Elapsed = GetCommitElapsed(Now);
	return Elapsed >= 0.0f && Elapsed >= Settings.DirectionCommitDuration;
}

float FBoarEscapeMotion::GetCommitDistance(const FVector& CurrentLocation) const
{
	return State.CommitStartTime >= 0.0
		       ? FVector::Dist2D(CurrentLocation, State.CommitStartLocation)
		       : -1.0f;
}

bool FBoarEscapeMotion::IsPivotCoolingDown(double Now, const FBoarEscapeTurnSettings& Settings) const
{
	return Now - State.LastPivotEndTime < Settings.MinPivotInterval;
}

float FBoarEscapeMotion::GetReferenceYawDelta(const FVector& Direction, float CurrentYaw) const
{
	if (Direction.IsNearlyZero())
		return 0.0f;
	// 維持方向があればそれを基準にする。Actorの正面は経路の曲がりや向き追従で揺れるため、
	// 小さな方向変更を積み重ねて大きな切り返しを回避できてしまう。
	const float ReferenceYaw = State.bHasHeading ? State.Heading.Rotation().Yaw : CurrentYaw;
	return FRotator::NormalizeAxis(Direction.Rotation().Yaw - ReferenceYaw);
}

void FBoarEscapeMotion::SetHeading(const FVector& Direction)
{
	const FVector Flat = Direction.GetSafeNormal2D();
	if (Flat.IsNearlyZero())
		return;

	State.Heading = Flat;
	State.bHasHeading = true;
}

void FBoarEscapeMotion::StartCommit(double Now, const FVector& Location, bool bFromTurnEnd)
{
	State.CommitStartTime = Now;
	State.CommitStartLocation = Location;
	// 旋回を終えて走り出した時刻を連続切り返しの抑制の基準にする（逃走開始・切り返しの両方）。
	// 止まらずに方向だけ確定し直した場合（障害物復帰・再評価）は抑制の基準を動かさない。
	if (bFromTurnEnd)
	{
		State.LastPivotEndTime = Now;
	}
}

bool FBoarEscapeMotion::Reset()
{
	const bool bWasActive = State.Phase != EBoarEscapeTurnPhase::None;
	State.PreviousPhase = State.Phase;
	State.Phase = EBoarEscapeTurnPhase::None;
	State.PhaseElapsed = 0.0f;
	State.TurnSign = 0.0f;
	State.bHasHeading = false;
	State.Suspended.bValid = false;
	State.CommitStartTime = -1.0;
	State.PivotStartTime = -1.0;
	State.PivotTurnRate = 0.0f;
	return bWasActive;
}

FBoarSuspendedEscape FBoarEscapeMotion::MakeSuspended(double Now, const FBoarEscapeTurnSettings& Settings) const
{
	FBoarSuspendedEscape Out;
	Out.bValid = Settings.bEnabled && State.bHasHeading;
	Out.Heading = State.Heading;
	Out.CommitElapsed = GetCommitElapsed(Now);
	Out.Phase = State.Phase;
	return Out;
}

void FBoarEscapeMotion::SetSuspended(const FBoarSuspendedEscape& Suspended)
{
	State.Suspended = Suspended;
}

FBoarSuspendedEscape FBoarEscapeMotion::ConsumeSuspended()
{
	const FBoarSuspendedEscape Suspended = State.Suspended;
	State.Suspended.bValid = false;
	return Suspended;
}

void FBoarEscapeMotion::ResumeCommit(double Now, const FVector& Location, float CommitElapsed)
{
	StartCommit(Now, Location, false);
	State.CommitStartTime = Now - FMath::Max(0.0f, CommitElapsed);
}

FBoarEscapeThreatHoldResult FBoarEscapeMotion::UpdateThreatHold(double Now, bool bActive, bool bThreatPerceived,
	bool bOtherPerceived, const FBoarEscapeTurnSettings& Settings)
{
	FBoarEscapeThreatHoldResult Result;
	if (!bActive || !Settings.bEnabled || State.SessionStartTime < 0.0)
	{
		State.ThreatLostTime = -1.0;
		return Result;
	}

	if (bThreatPerceived)
	{
		// 通常の認識（視界・記憶範囲）で捉えている：見失い時間を戻す。
		Result.Outcome = EBoarEscapeThreatHold::Perceived;
		if (State.ThreatLostTime >= 0.0)
		{
			Result.bReacquired = true;
			Result.LostSeconds = static_cast<float>(Now - State.ThreatLostTime);
		}
		State.ThreatLostTime = -1.0;
		return Result;
	}

	if (bOtherPerceived)
	{
		Result.Outcome = EBoarEscapeThreatHold::Other;
		return Result;
	}

	// 見失った最初のフレームも、そのまま逃げ切りの判定まで進める（同じフレームでHoldingかEscapedになる）。
	if (State.ThreatLostTime < 0.0)
	{
		State.ThreatLostTime = Now;
		Result.bJustLost = true;
	}

	const double LostSeconds = Now - State.ThreatLostTime;
	const double SessionSeconds = Now - State.SessionStartTime;
	Result.LostSeconds = static_cast<float>(LostSeconds);
	Result.SessionSeconds = static_cast<float>(SessionSeconds);

	if (SessionSeconds < Settings.EscapeMinDuration || LostSeconds < Settings.EscapeLoseDuration)
	{
		// まだ逃げ切っていない：見えていなくても同じ相手から逃げ続ける。
		Result.Outcome = EBoarEscapeThreatHold::Holding;
		return Result;
	}

	Result.Outcome = EBoarEscapeThreatHold::Escaped;
	State.SessionStartTime = -1.0;
	State.ThreatLostTime = -1.0;
	return Result;
}

bool FBoarEscapeMotion::SetPhase(EBoarEscapeTurnPhase NewPhase, double Now, float CurrentYaw,
                                 const FBoarEscapeTurnSettings& Settings)
{
	const bool bChanged = State.Phase != NewPhase;
	if (bChanged)
		State.PreviousPhase = State.Phase;

	State.Phase = NewPhase;
	State.PhaseElapsed = 0.0f;

	if (NewPhase == EBoarEscapeTurnPhase::Brace)
	{
		// 切り返しで止まった時刻（デバッグ計測）。踏ん張りからやり直す再開では最初の値を残す。
		if (State.PivotStartTime >= 0.0 && State.PivotHeldStartTime < 0.0)
			State.PivotHeldStartTime = Now;

		// 旋回に使える時間で、残りの角度を回り切る速度にする（再開時も残り角度から決め直す）。
		// 踏ん張り中に向きを変えない設定では、踏ん張りの後の停止時間だけで回る（停止時間・旋回を終える時刻は同じ）。
		float RemainingYaw = FRotator::NormalizeAxis(State.TurnTargetYaw - CurrentYaw) * State.TurnSign;
		if (RemainingYaw < 0.0f)
			RemainingYaw += 360.0f;

		const float TurnTime = Settings.bHoldHeadingDuringBrace
			                       ? Settings.PivotStopDuration - FMath::Min(Settings.BraceDuration, Settings.PivotStopDuration)
			                       : Settings.PivotStopDuration;
		State.PivotTurnRate = RemainingYaw / FMath::Max(TurnTime, MinPivotTurnTime);
	}

	if (NewPhase == EBoarEscapeTurnPhase::None)
		State.TurnSign = 0.0f;

	return bChanged;
}

void FBoarEscapeMotion::AdvancePhase(float DeltaSeconds)
{
	State.PhaseElapsed += DeltaSeconds;
}

void FBoarEscapeMotion::SetAcceleration(float StartRatio, float Duration)
{
	State.AccelerationStartRatio = StartRatio;
	State.AccelerationDuration = Duration;
}

void FBoarEscapeMotion::BeginSession(double Now)
{
	// 逃走の継続時間（最短時間・逃げ切り判定）はここから数える。同じ逃走への再入では数え直さない。
	State.SessionStartTime = Now;
	State.ThreatLostTime = -1.0;
}

void FBoarEscapeMotion::BeginStartTurn(float TargetYaw, float YawDelta)
{
	State.TurnTargetYaw = TargetYaw;
	State.TurnSign = YawDelta >= 0.0f ? 1.0f : -1.0f;
	++State.StartTurnCount;
}

void FBoarEscapeMotion::BeginPivot(double Now, float TargetYaw, float YawDelta, EBoarEscapePivotReason Reason,
                                   float ThreatDistance)
{
	// 旋回先と回転方向はここで固定し、旋回中にプレイヤーが動いても引き直さない。
	State.TurnTargetYaw = TargetYaw;
	State.TurnSign = YawDelta >= 0.0f ? 1.0f : -1.0f;
	State.LastPivotTime = Now;
	State.LastPivotReason = Reason;
	++State.PivotCount;

	// 旋回速度は踏ん張り（Brace）の開始時に、その時点の残り角度から決める（SetPhase）。
	State.PivotTurnRate = 0.0f;

	// デバッグ：捕獲チャンスが届く距離で起きたかを後で比べられるよう、開始時の距離を残す。
	State.PivotStartTime = Now;
	State.PivotHeldStartTime = -1.0;
	State.PivotStartThreatDistance = ThreatDistance;
	State.PivotMinThreatDistance = ThreatDistance;

	// 方向維持（N秒）は旋回を終えて走り出してから始め直す。
	State.CommitStartTime = -1.0;
}

void FBoarEscapeMotion::SetTurnDirection(float YawDelta)
{
	State.TurnSign = YawDelta >= 0.0f ? 1.0f : -1.0f;
}

void FBoarEscapeMotion::MarkExit(double Now)
{
	State.LastExitTime = Now;
}

void FBoarEscapeMotion::SetThreat(const AActor* Threat)
{
	if (Threat != nullptr)
		State.Threat = Threat;
}

void FBoarEscapeMotion::TrackPivotThreatDistance(float ThreatDistance)
{
	if (State.PivotStartTime < 0.0 || ThreatDistance < 0.0f)
		return;

	if (State.PivotMinThreatDistance < 0.0f || ThreatDistance < State.PivotMinThreatDistance)
		State.PivotMinThreatDistance = ThreatDistance;
}

void FBoarEscapeMotion::EndPivotTiming()
{
	State.PivotStartTime = -1.0;
}

bool FBoarEscapeMotion::IsTurnInProgress() const
{
	return State.Phase != EBoarEscapeTurnPhase::None && State.Phase != EBoarEscapeTurnPhase::Accelerate;
}

float FBoarEscapeMotion::GetRemainingTurnYaw(float CurrentYaw) const
{
	return FRotator::NormalizeAxis(State.TurnTargetYaw - CurrentYaw);
}

FBoarEscapeRotationStep FBoarEscapeMotion::StepRotation(float CurrentYaw, float RateDegreesPerSecond, float DeltaSeconds) const
{
	// 固定した回転方向に沿った残り角度。逆回りで近道し直さないよう0〜360で測る。
	float Remaining = GetRemainingTurnYaw(CurrentYaw) * State.TurnSign;
	if (Remaining < 0.0f)
		Remaining += 360.0f;

	FBoarEscapeRotationStep Step;

	// 残り0.5度未満（360度付近も含む）なら到達したとみなし、目標の向きへそろえる。
	constexpr float ArrivedToleranceDeg = 0.5f;
	if (Remaining <= ArrivedToleranceDeg || Remaining >= 360.0f - ArrivedToleranceDeg)
	{
		Step.Yaw = State.TurnTargetYaw;
		Step.bReached = true;
		return Step;
	}

	const float Delta = FMath::Min(RateDegreesPerSecond * DeltaSeconds, Remaining);
	Step.Yaw = CurrentYaw + Delta * State.TurnSign;
	Step.bReached = Remaining - Delta <= ArrivedToleranceDeg;
	return Step;
}

TOptional<float> FBoarEscapeMotion::GetPhaseRotationRate(const FBoarEscapeTurnSettings& Settings) const
{
	switch (State.Phase)
	{
	case EBoarEscapeTurnPhase::StartTurn:
		return Settings.StartTurnRateDegreesPerSecond;
	case EBoarEscapeTurnPhase::Brace:
		// 前脚を突っ張って止まる間は向きを変えない（bHoldHeadingDuringBrace）。無効時は踏ん張りながら向きを変える。
		if (Settings.bHoldHeadingDuringBrace)
			return {};
		return State.PivotTurnRate;
	case EBoarEscapeTurnPhase::Hold:
		return State.PivotTurnRate;
	default:
		return {};
	}
}

EBoarEscapeTurnStep FBoarEscapeMotion::EvaluateTurnStep(bool bTurnReached, const FBoarEscapeTurnSettings& Settings) const
{
	switch (State.Phase)
	{
	case EBoarEscapeTurnPhase::StartTurn:
		return bTurnReached ? EBoarEscapeTurnStep::StartTurnFinished : EBoarEscapeTurnStep::Continue;
	case EBoarEscapeTurnPhase::Decelerate:
		return State.PhaseElapsed >= Settings.DecelerateDuration ? EBoarEscapeTurnStep::EnterBrace : EBoarEscapeTurnStep::Continue;
	case EBoarEscapeTurnPhase::Brace:
		return State.PhaseElapsed >= FMath::Min(Settings.BraceDuration, Settings.PivotStopDuration)
			       ? EBoarEscapeTurnStep::EnterHold
			       : EBoarEscapeTurnStep::Continue;
	case EBoarEscapeTurnPhase::Hold:
		// 回り切ったかではなく停止時間で走り出す（回り切れなかった分は呼び出し側が合わせ切る）。
		return State.PhaseElapsed >= FMath::Max(Settings.PivotStopDuration - Settings.BraceDuration, 0.0f)
			       ? EBoarEscapeTurnStep::PivotTurnFinished
			       : EBoarEscapeTurnStep::Continue;
	case EBoarEscapeTurnPhase::Accelerate:
		return State.PhaseElapsed >= State.AccelerationDuration
			       ? EBoarEscapeTurnStep::AccelerationFinished
			       : EBoarEscapeTurnStep::Continue;
	default:
		return EBoarEscapeTurnStep::Continue;
	}
}

FBoarEscapeResumeDecision FBoarEscapeMotion::BeginResume(double Now, const AActor* Threat, bool bCaptured, float CurrentYaw,
                                                         const FVector& Location, const FBoarEscapeTurnSettings& Settings)
{
	const FBoarSuspendedEscape Suspended = ConsumeSuspended();
	const AActor* PreviousThreat = State.Threat.Get();
	SetThreat(Threat);

	FBoarEscapeResumeDecision Decision;
	if (!Suspended.bValid || Now < 0.0)
		return Decision;

	// 「同じ逃走か」は時間だけでなく、抜けた理由（控えは別Stateへの遷移でだけ作る）と相手でも判断する。
	Decision.Gap = GetSecondsSinceExit(Now);

	if (!Settings.bEnabled)
		Decision.Result = EBoarEscapeResumeResult::Disabled;
	else if (bCaptured)
		Decision.Result = EBoarEscapeResumeResult::Captured;
	else if (Threat == nullptr || PreviousThreat != Threat)
		Decision.Result = EBoarEscapeResumeResult::DifferentThreat;
	else if (Decision.Gap > Settings.ContinueEscapeGraceDuration)
		Decision.Result = EBoarEscapeResumeResult::GapTooLong;
	else if (State.SessionStartTime < 0.0)
		Decision.Result = EBoarEscapeResumeResult::AlreadyEscaped;
	else
		Decision.Result = EBoarEscapeResumeResult::Unavailable; // 下で再開の仕方を決める

	if (Decision.Result != EBoarEscapeResumeResult::Unavailable)
		return Decision;

	SetHeading(Suspended.Heading);
	const float Delta = GetRemainingTurnYaw(CurrentYaw);
	constexpr float TurnRemainingToleranceDeg = 0.5f;

	switch (Suspended.Phase)
	{
	case EBoarEscapeTurnPhase::StartTurn:
	case EBoarEscapeTurnPhase::Decelerate:
	case EBoarEscapeTurnPhase::Brace:
	case EBoarEscapeTurnPhase::Hold:
		if (FMath::Abs(Delta) > TurnRemainingToleranceDeg)
		{
			// 旋回の途中で抜けた：旋回先は固定したまま、同じ種類の旋回を続ける。
			// 切り返しはMontage・停止を作り直すため踏ん張りからやり直す（減速は済んでいる）。逃走開始の旋回をやり直すことはない。
			SetTurnDirection(Delta);
			Decision.Result = EBoarEscapeResumeResult::ContinueTurn;
			Decision.ResumePhase = Suspended.Phase == EBoarEscapeTurnPhase::StartTurn
				                       ? EBoarEscapeTurnPhase::StartTurn
				                       : EBoarEscapeTurnPhase::Brace;
			Decision.RemainingYaw = Delta;
			return Decision;
		}

		// 旋回は終わっていた：走り出しと同じく方向維持をここから始める。
		Decision.Result = EBoarEscapeResumeResult::RestartCommit;
		return Decision;
	default:
		// 走行中に抜けた：方向維持の経過秒数を引き継ぐ（別State中の時間は数えない）。
		ResumeCommit(Now, Location, Suspended.CommitElapsed);
		Decision.Result = EBoarEscapeResumeResult::ResumedCommit;
		return Decision;
	}
}
