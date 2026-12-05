#include "Presentation/CaptureTimeControl.h"

TOptional<float> FPresentationAnimRate::Apply(float CurrentRate, float Scale)
{
	if (bOwnershipLost)
		return {};

	if (!bApplied)
	{
		// 初回: 元の倍率を控える。
		OriginalRate = CurrentRate;
	}
	else if (!FMath::IsNearlyEqual(CurrentRate, AppliedRate))
	{
		// 自分が設定した値から変わっている = 他の処理が倍率を変えた。以後は触らない。
		bOwnershipLost = true;
		bApplied = false;
		return {};
	}

	AppliedRate = OriginalRate * Scale;
	bApplied = true;
	return AppliedRate;
}

TOptional<float> FPresentationAnimRate::Restore(float CurrentRate)
{
	const bool bStillOurs = bApplied && FMath::IsNearlyEqual(CurrentRate, AppliedRate);
	bApplied = false;
	return bStillOurs ? TOptional<float>(OriginalRate) : TOptional<float>();
}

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
