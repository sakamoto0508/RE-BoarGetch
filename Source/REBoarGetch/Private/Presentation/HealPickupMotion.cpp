#include "Presentation/HealPickupMotion.h"

namespace HealPickupMotion
{
	/** 1回転の角度（degree）。 */
	constexpr float FullTurnDegrees = 360.f;

	/** 止まる側へ減速する補間。飛び出しの勢いを最初に出す。 */
	float EaseOut(float Alpha)
	{
		const float Inverse = 1.f - Alpha;
		return 1.f - Inverse * Inverse;
	}

	/** 加速する補間。吸い込みを最後に一気に終える。 */
	float EaseIn(float Alpha)
	{
		return Alpha * Alpha;
	}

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
	Pose.Scale = FMath::Lerp(Motion.StartScale, 1.f, EaseOut(FMath::Min(Alpha * 2.f, 1.f)));
	return Pose;
}

FHealPickupIdleState FHealPickupMotion::Advance(const FHealPickupIdleState& State, float DeltaTime, const FHealPickupIdleMotion& Motion)
{
	using namespace HealPickupMotion;
	FHealPickupIdleState Next;
	Next.SpinDegrees = FMath::Fmod(State.SpinDegrees + Motion.SpinDegreesPerSecond * DeltaTime, FullTurnDegrees);
	if (Next.SpinDegrees < 0.f)
	{
		Next.SpinDegrees += FullTurnDegrees;
	}
	Next.BobPhase = FMath::Frac(State.BobPhase + DeltaTime / SafeTime(Motion.BobPeriod));
	Next.GlowPhase = FMath::Frac(State.GlowPhase + DeltaTime / SafeTime(Motion.GlowPulsePeriod));
	return Next;
}

float FHealPickupMotion::GetBobOffset(const FHealPickupIdleState& State, const FHealPickupIdleMotion& Motion)
{
	return Motion.BobAmplitude * FMath::Sin(UE_TWO_PI * State.BobPhase);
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
	Pose.Travel = EaseIn(Alpha);
	Pose.Scale = 1.f - EaseIn(Alpha);
	// 取得の瞬間に最も明るく、吸い込まれるにつれて基準へ戻す。
	Pose.GlowScale = FMath::Lerp(Motion.GlowBoost, 1.f, Alpha);
	return Pose;
}
