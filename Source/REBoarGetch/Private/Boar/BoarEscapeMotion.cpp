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
