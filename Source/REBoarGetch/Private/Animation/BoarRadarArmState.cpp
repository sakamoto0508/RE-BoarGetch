#include "Animation/BoarRadarArmState.h"

void FBoarRadarArmState::Update(bool bWantRaised, float DeltaSeconds, float RaiseSeconds, float LowerSeconds)
{
	const float Delta = FMath::Max(0.0f, DeltaSeconds);

	// 向きが変わったら、腕の高さが連続するよう反対側の進み具合へ写す（Raiseの70%地点 ⇔ Lowerの30%地点）。
	// 途中から逆向きのアニメーションを評価するため姿勢の差は残るが、AnimGraph側の短いBlendで埋める。
	switch (Phase)
	{
	case EBoarRadarArmPhase::Lowered:
		if (bWantRaised)
		{
			Phase = EBoarRadarArmPhase::Raising;
			Progress = 0.0f;
		}
		break;
	case EBoarRadarArmPhase::Raising:
		if (!bWantRaised)
		{
			Phase = EBoarRadarArmPhase::Lowering;
			Progress = 1.0f - Progress;
		}
		break;
	case EBoarRadarArmPhase::Holding:
		if (!bWantRaised)
		{
			Phase = EBoarRadarArmPhase::Lowering;
			Progress = 0.0f;
		}
		break;
	case EBoarRadarArmPhase::Lowering:
		if (bWantRaised)
		{
			Phase = EBoarRadarArmPhase::Raising;
			Progress = 1.0f - Progress;
		}
		break;
	}

	if (Phase == EBoarRadarArmPhase::Raising)
	{
		Progress = RaiseSeconds > UE_KINDA_SMALL_NUMBER ? Progress + Delta / RaiseSeconds : 1.0f;
		if (Progress >= 1.0f)
		{
			Phase = EBoarRadarArmPhase::Holding;
			Progress = 1.0f;
		}
	}
	else if (Phase == EBoarRadarArmPhase::Lowering)
	{
		Progress = LowerSeconds > UE_KINDA_SMALL_NUMBER ? Progress + Delta / LowerSeconds : 1.0f;
		if (Progress >= 1.0f)
		{
			Phase = EBoarRadarArmPhase::Lowered;
			Progress = 0.0f;
		}
	}
}

void FBoarRadarArmState::Reset()
{
	Phase = EBoarRadarArmPhase::Lowered;
	Progress = 0.0f;
}

float FBoarRadarArmState::GetLift() const
{
	switch (Phase)
	{
	case EBoarRadarArmPhase::Raising:
		return Progress;
	case EBoarRadarArmPhase::Holding:
		return 1.0f;
	case EBoarRadarArmPhase::Lowering:
		return 1.0f - Progress;
	default:
		return 0.0f;
	}
}

float FBoarRadarArmState::LiftToLayerWeight(float Lift, float BlendLift)
{
	const float ClampedLift = FMath::Clamp(Lift, 0.0f, 1.0f);
	if (BlendLift <= UE_KINDA_SMALL_NUMBER)
	{
		return ClampedLift > 0.0f ? 1.0f : 0.0f;
	}
	return FMath::SmoothStep(0.0f, FMath::Min(BlendLift, 1.0f), ClampedLift);
}
