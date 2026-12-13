#include "Presentation/SpecialCoinMotion.h"
#include "Presentation/BoarEase.h"
#include "Presentation/PickupIdleMotion.h"

namespace SpecialCoinMotion
{
	/** 表裏が入れ替わる角度（degree）。どちらの面も同じ見た目なので、半回転ごとに正面を向く。 */
	constexpr float HalfTurnDegrees = 180.f;

	/** [Start, End) の中での進み具合（0～1）。区間が0秒なら終わったものとして扱う。 */
	float Progress(float Time, float Start, float End)
	{
		return End > Start ? FMath::Clamp((Time - Start) / (End - Start), 0.f, 1.f) : 1.f;
	}
}

FSpecialCoinIdleState FSpecialCoinMotion::Advance(const FSpecialCoinIdleState& State, float DeltaTime,
                                                  const FSpecialCoinIdleMotion& Motion, float SpinMultiplier)
{
	FSpecialCoinIdleState Next;
	Next.SpinDegrees = FPickupIdleMotion::AdvanceSpin(State.SpinDegrees, DeltaTime, Motion.SpinDegreesPerSecond, SpinMultiplier);
	Next.BobPhase = FPickupIdleMotion::AdvancePhase(State.BobPhase, DeltaTime, Motion.BobPeriod);
	return Next;
}

float FSpecialCoinMotion::GetBobOffset(const FSpecialCoinIdleState& State, const FSpecialCoinIdleMotion& Motion)
{
	return FPickupIdleMotion::BobOffset(State.BobPhase, Motion.BobAmplitude);
}

float FSpecialCoinMotion::GetDegreesUntilFacing(float FaceYaw, float ToCameraYaw, float SpinDegreesPerSecond)
{
	using namespace SpecialCoinMotion;
	const float Direction = SpinDegreesPerSecond < 0.f ? -1.f : 1.f;
	const float Remaining = FMath::Fmod((ToCameraYaw - FaceYaw) * Direction, HalfTurnDegrees);
	return Remaining < 0.f ? Remaining + HalfTurnDegrees : Remaining;
}

bool FSpecialCoinMotion::ShouldStartShine(float PreviousDegrees, float CurrentDegrees, float SpinDegreesPerSecond,
                                          const FSpecialCoinShineMotion& Motion)
{
	// 範囲内かどうかではなく「またいだか」で判定する。待ち時間が正面の直前に明けても、途中から光って星だけが横向きで残ることがない。
	const float LeadDegrees = FMath::Abs(SpinDegreesPerSecond) * Motion.SweepDuration * Motion.FacingRatio;
	return PreviousDegrees > LeadDegrees && CurrentDegrees <= LeadDegrees;
}

FSpecialCoinCollectPose FSpecialCoinMotion::EvaluateCollect(float Elapsed, const FSpecialCoinCollectTimeline& Timeline)
{
	using namespace SpecialCoinMotion;
	FSpecialCoinCollectPose Pose;
	const float Duration = FMath::Max(Timeline.Duration, UE_KINDA_SMALL_NUMBER);
	if (Elapsed >= Duration)
	{
		Pose.bFinished = true;
		Pose.Scale = 0.f;
		Pose.Rise = Timeline.RiseHeight;
		Pose.Glow = 1.f;
		return Pose;
	}

	// Editorで前後した時刻を入れられても段階が逆走しないよう、拡大→上昇→縮小の順に詰める。
	const float PopEnd = FMath::Clamp(Timeline.PopEndTime, 0.f, Duration);
	const float RiseEnd = FMath::Clamp(Timeline.RiseEndTime, PopEnd, Duration);
	const float Time = FMath::Max(Elapsed, 0.f);

	if (Time < PopEnd)
	{
		const float Alpha = Progress(Time, 0.f, PopEnd);
		Pose.Scale = FMath::Lerp(1.f, Timeline.PopScale, FBoarEase::Evaluate(EBoarEase::OutQuad, Alpha));
		Pose.Glow = Alpha;
		return Pose;
	}

	Pose.Glow = 1.f;
	if (Time < RiseEnd)
	{
		Pose.Scale = Timeline.PopScale;
		Pose.Rise = Timeline.RiseHeight * FBoarEase::Evaluate(EBoarEase::OutQuad, Progress(Time, PopEnd, RiseEnd));
		return Pose;
	}

	Pose.Rise = Timeline.RiseHeight;
	Pose.Scale = Timeline.PopScale * (1.f - FBoarEase::Evaluate(EBoarEase::InQuad, Progress(Time, RiseEnd, Duration)));
	return Pose;
}
