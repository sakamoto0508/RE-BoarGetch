#include "Presentation/HealPickupMotion.h"
#include "Presentation/BoarEase.h"
#include "Presentation/PickupIdleMotion.h"

namespace HealPickupMotion
{
	/** 0除算を避けるための時間の下限。調整値側でもClampしているが、Pure C++として自分でも防ぐ。 */
	float SafeTime(float Seconds)
	{
		return FMath::Max(Seconds, UE_KINDA_SMALL_NUMBER);
	}
}

FHealPickupAppearPose FHealPickupMotion::EvaluateAppear(float Elapsed, const FHealPickupAppearMotion& Motion)
{
	using namespace HealPickupMotion;
	FHealPickupAppearPose Pose;
	const float Alpha = FMath::Clamp(Elapsed / SafeTime(Motion.Duration), 0.f, 1.f);
	if (Alpha >= 1.f)
	{
		Pose.bFinished = true;
		return Pose;
	}

	// 始点から終点への直線に、両端で0になる放物線を足す。頂点は終点より少し上で、そこから待機位置へ落ち着く。
	Pose.Offset = FMath::Lerp(-Motion.StartDepth, 0.f, Alpha) + 4.f * Motion.BounceHeight * Alpha * (1.f - Alpha);
	// 大きさは前半で等倍へ戻し、上昇中に「現れた」ことを見せる。
	Pose.Scale = FMath::Lerp(Motion.StartScale, 1.f, FBoarEase::Evaluate(EBoarEase::OutQuad, FMath::Min(Alpha * 2.f, 1.f)));
	return Pose;
}

FHealPickupIdleState FHealPickupMotion::Advance(const FHealPickupIdleState& State, float DeltaTime, const FHealPickupIdleMotion& Motion)
{
	FHealPickupIdleState Next;
	Next.SpinDegrees = FPickupIdleMotion::AdvanceSpin(State.SpinDegrees, DeltaTime, Motion.SpinDegreesPerSecond);
	Next.BobPhase = FPickupIdleMotion::AdvancePhase(State.BobPhase, DeltaTime, Motion.BobPeriod);
	Next.GlowPhase = FPickupIdleMotion::AdvancePhase(State.GlowPhase, DeltaTime, Motion.GlowPulsePeriod);
	return Next;
}

float FHealPickupMotion::GetBobOffset(const FHealPickupIdleState& State, const FHealPickupIdleMotion& Motion)
{
	return FPickupIdleMotion::BobOffset(State.BobPhase, Motion.BobAmplitude);
}

float FHealPickupMotion::GetGlowScale(const FHealPickupIdleState& State, const FHealPickupIdleMotion& Motion)
{
	return 1.f + Motion.GlowPulseAmount * FMath::Sin(UE_TWO_PI * State.GlowPhase);
}

FHealPickupCollectPose FHealPickupMotion::EvaluateCollect(float Elapsed, const FHealPickupCollectMotion& Motion)
{
	using namespace HealPickupMotion;
	FHealPickupCollectPose Pose;
	const float Alpha = FMath::Clamp(Elapsed / SafeTime(Motion.Duration), 0.f, 1.f);
	Pose.bFinished = Alpha >= 1.f;
	Pose.Travel = FBoarEase::Evaluate(EBoarEase::InQuad, Alpha);
	Pose.Scale = 1.f - Pose.Travel;
	// 取得の瞬間に最も明るく、吸い込まれるにつれて基準へ戻す。
	Pose.GlowScale = FMath::Lerp(Motion.GlowBoost, 1.f, Alpha);
	return Pose;
}
