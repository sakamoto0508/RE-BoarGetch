#include "Presentation/CaptureTimeControl.h"

ECaptureTimePhase FCaptureTimeControl::GetPhase(float SharedAge, const FCaptureTimeControlSettings& Settings)
{
	if (SharedAge < Settings.HitStopDuration)
		return ECaptureTimePhase::HitStop;
	if (SharedAge < Settings.HitStopDuration + Settings.SlowDuration)
		return ECaptureTimePhase::Slow;
	return ECaptureTimePhase::Normal;
}

FCaptureTimeScale FCaptureTimeControl::GetScale(ECaptureTimePhase Phase, const FCaptureTimeControlSettings& Settings)
{
	if (Phase == ECaptureTimePhase::Normal)
		return FCaptureTimeScale();

	const bool bHitStop = Phase == ECaptureTimePhase::HitStop;
	FCaptureTimeScale Scale;
	Scale.AnimRate = FMath::Clamp(bHitStop ? Settings.HitStopAnimRate : Settings.SlowAnimRate, MinRate, 1.f);
	Scale.MoveScale = Settings.bMatchMovementToAnimation
		? Scale.AnimRate
		: FMath::Clamp(bHitStop ? Settings.HitStopMoveScale : Settings.SlowMoveScale, MinRate, 1.f);
	return Scale;
}
