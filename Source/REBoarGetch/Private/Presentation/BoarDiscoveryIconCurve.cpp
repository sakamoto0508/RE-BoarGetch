#include "Presentation/BoarDiscoveryIconCurve.h"

namespace
{
	/** 0除算を避けるための、段階の長さの下限（秒）。 */
	constexpr float MinPhaseLength = 1.0e-4f;

	/** 段階の中での進み具合（0～1）。 */
	float PhaseAlpha(float Elapsed, float Start, float End)
	{
		return FMath::Clamp((Elapsed - Start) / FMath::Max(End - Start, MinPhaseLength), 0.f, 1.f);
	}
}

FBoarDiscoveryIconPose FBoarDiscoveryIconCurve::Evaluate(float Elapsed, const FBoarDiscoveryIconTimeline& Timeline)
{
	FBoarDiscoveryIconPose Pose;

	// Editorで前後した時刻を入れられても段階が逆走しないよう、後の段階ほど前の時刻以上に揃える。
	const float Duration = FMath::Max(Timeline.Duration, MinPhaseLength);
	const float PopEnd = FMath::Clamp(Timeline.PopEndTime, 0.f, Duration);
	const float SettleEnd = FMath::Clamp(Timeline.SettleEndTime, PopEnd, Duration);
	const float FadeStart = FMath::Clamp(Timeline.FadeStartTime, SettleEnd, Duration);

	if (Elapsed < 0.f || Elapsed >= Duration)
		return Pose;

	Pose.bVisible = true;
	Pose.Opacity = 1.f;
	Pose.Rise = Timeline.PopRise;
	Pose.Scale = 1.f;

	if (Elapsed < PopEnd)
	{
		// 勢いよく出て頂点で減速する（ease out）。
		const float Alpha = PhaseAlpha(Elapsed, 0.f, PopEnd);
		const float Eased = 1.f - FMath::Square(1.f - Alpha);
		Pose.Scale = FMath::Lerp(Timeline.StartScale, Timeline.PopScale, Eased);
		Pose.Rise = Timeline.PopRise * Eased;
	}
	else if (Elapsed < SettleEnd)
	{
		// 頂点の大きさから、二乗で減衰する余弦で一度だけ少し縮みすぎてから等倍に戻る（軽い弾み）。終点で必ず等倍になる。
		const float Alpha = PhaseAlpha(Elapsed, PopEnd, SettleEnd);
		const float Wave = FMath::Cos(Alpha * UE_TWO_PI * Timeline.SettleBounceCycles);
		Pose.Scale = 1.f + (Timeline.PopScale - 1.f) * Wave * FMath::Square(1.f - Alpha);
	}
	else if (Elapsed >= FadeStart)
	{
		// 縮みは終盤ほど速く（ease in）、透明度は一定の速さで抜く。
		const float Alpha = PhaseAlpha(Elapsed, FadeStart, Duration);
		Pose.Scale = FMath::Lerp(1.f, Timeline.EndScale, FMath::Square(Alpha));
		Pose.Opacity = 1.f - Alpha;
	}

	return Pose;
}

float FBoarDiscoveryIconCurve::GetBoardHalfSize(float IconHeight, float IconAspectRatio,
                                                const FBoarDiscoveryIconTimeline& Timeline)
{
	// 弾みの揺れはPopScaleを超えないため、各段階の端の大きさだけで最大値が決まる。
	const float MaxScale = FMath::Max(FMath::Max(Timeline.PopScale, Timeline.StartScale),
	                                  FMath::Max(1.f, Timeline.EndScale));
	const float Height = IconHeight * MaxScale + Timeline.PopRise;
	const float Width = IconHeight * IconAspectRatio * MaxScale;
	return 0.5f * FMath::Max3(Height, Width, 1.f);
}

FBoarDiscoveryIconRect FBoarDiscoveryIconCurve::GetIconRect(const FBoarDiscoveryIconPose& Pose, float IconHeight,
                                                           float IconAspectRatio, float BoardHalfSize)
{
	const float BoardSize = FMath::Max(2.f * BoardHalfSize, 1.f);
	const float Height = IconHeight * Pose.Scale / BoardSize;
	const float Width = IconHeight * IconAspectRatio * Pose.Scale / BoardSize;

	// 板の下端中央を基準に、持ち上がりの分だけ上（Vが小さい側）へずらして置く。
	FBoarDiscoveryIconRect Rect;
	Rect.V1 = 1.f - Pose.Rise / BoardSize;
	Rect.V0 = Rect.V1 - Height;
	Rect.U0 = 0.5f - 0.5f * Width;
	Rect.U1 = 0.5f + 0.5f * Width;
	return Rect;
}
