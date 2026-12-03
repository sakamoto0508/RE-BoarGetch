#include "Boar/BoarEscapeMotion.h"

bool FBoarEscapeMotion::IsPivoting() const
{
	return State.Phase==EBoarEscapeTurnPhase::Decelerate
		|| State.Phase==EBoarEscapeTurnPhase::Brace
		|| State.Phase==EBoarEscapeTurnPhase::Hold;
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

float FBoarEscapeMotion::GetReferenceYawDelta(const FVector& Direction, float CurrentYaw) const
{
	if (Direction.IsNearlyZero())
		return 0.0f;
	// 維持方向があればそれを基準にする。Actorの正面は経路の曲がりや向き追従で揺れるため、
	// 小さな方向変更を積み重ねて大きな切り返しを回避できてしまう。
	const float ReferenceYaw = State.bHasHeading ? State.Heading.Rotation().Yaw : CurrentYaw;
	return FRotator::NormalizeAxis(Direction.Rotation().Yaw - ReferenceYaw);
}


