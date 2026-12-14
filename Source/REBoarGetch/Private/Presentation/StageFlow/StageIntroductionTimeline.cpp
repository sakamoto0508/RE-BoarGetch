#include "Presentation/StageFlow/StageIntroductionTimeline.h"

#include "Curves/CurveFloat.h"

namespace StageIntroductionTimeline
{
	/** 0除算を防ぎ、短い設定でも区間に時間を確保する下限（秒）。 */
	constexpr float MinSegmentDuration = .05f;

	/** 転送の区切りの間隔の下限（割合）。区切りが重なった設定でも0除算にしない。 */
	constexpr float MinTransferWindow = .01f;

	/** カーブ未設定時のEase In/Outの指数。 */
	constexpr float DefaultEaseExponent = 2.f;
}

void FStageIntroductionTimeline::AddSegment(EStageIntroductionPhase Phase, int32 ShotIndex, float Duration)
{
	FStageIntroductionSegment& Segment = Segments.AddDefaulted_GetRef();
	Segment.Phase = Phase;
	Segment.ShotIndex = ShotIndex;
	Segment.StartTime = TotalDuration;
	Segment.Duration = FMath::Max(StageIntroductionTimeline::MinSegmentDuration, Duration);
	TotalDuration += Segment.Duration;
}

FStageIntroductionTimeline FStageIntroductionTimeline::Build(const FStageIntroductionModeSettings& Mode,
	float OverviewShotDuration, TConstArrayView<float> LandmarkShotDurations)
{
	FStageIntroductionTimeline Timeline;

	if (Mode.bPlayOverview && OverviewShotDuration > 0.f)
		Timeline.AddSegment(EStageIntroductionPhase::Overview, 0, OverviewShotDuration * Mode.OverviewTimeScale);

	const int32 LandmarkCount = FMath::Min(FMath::Max(Mode.MaxLandmarkShots, 0), LandmarkShotDurations.Num());
	for (int32 ShotIndex = 0; ShotIndex < LandmarkCount; ++ShotIndex)
		Timeline.AddSegment(EStageIntroductionPhase::Landmark, ShotIndex, LandmarkShotDurations[ShotIndex]);

	Timeline.AddSegment(EStageIntroductionPhase::Transfer, INDEX_NONE, Mode.TransferDuration);
	Timeline.AddSegment(EStageIntroductionPhase::CameraReturn, INDEX_NONE, Mode.CameraReturnDuration);
	return Timeline;
}

EStageIntroductionMode FStageIntroductionTimeline::ResolveMode(bool bRetryRequested, bool bStageCleared)
{
	// Retryはクリア済みStageでも起こるため、短い演出を優先する。
	if (bRetryRequested)
		return EStageIntroductionMode::Retry;

	return bStageCleared ? EStageIntroductionMode::Replay : EStageIntroductionMode::FirstVisit;
}

FStageIntroductionTransferTiming FStageIntroductionTimeline::ResolveTransferTiming(const FStageIntroductionTransferTiming& Timing)
{
	using namespace StageIntroductionTimeline;

	// 区切りは Form < Solidify < 1 の順に揃える（BPで値を入れ替えても演出が逆再生にならないように）。
	FStageIntroductionTransferTiming ResolvedTiming;
	ResolvedTiming.FormStart = FMath::Clamp(Timing.FormStart, 0.f, 1.f - 2.f * MinTransferWindow);
	ResolvedTiming.SolidifyStart = FMath::Clamp(Timing.SolidifyStart, ResolvedTiming.FormStart + MinTransferWindow, 1.f - MinTransferWindow);
	return ResolvedTiming;
}

FStageIntroductionTransferSample FStageIntroductionTimeline::SampleTransfer(const FStageIntroductionTransferTiming& Timing,
	float TransferAlpha)
{
	const FStageIntroductionTransferTiming ResolvedTiming = ResolveTransferTiming(Timing);
	const float FormStart = ResolvedTiming.FormStart;
	const float SolidifyStart = ResolvedTiming.SolidifyStart;
	const float ClampedAlpha = FMath::Clamp(TransferAlpha, 0.f, 1.f);

	FStageIntroductionTransferSample Sample;
	Sample.FormProgress = FMath::Clamp((ClampedAlpha - FormStart) / (SolidifyStart - FormStart), 0.f, 1.f);
	Sample.SolidifyAlpha = FMath::Clamp((ClampedAlpha - SolidifyStart) / (1.f - SolidifyStart), 0.f, 1.f);
	return Sample;
}

float FStageIntroductionTimeline::EaseShotAlpha(float Alpha, const UCurveFloat* Curve)
{
	const float ClampedAlpha = FMath::Clamp(Alpha, 0.f, 1.f);
	const float Eased = Curve
		? Curve->GetFloatValue(ClampedAlpha)
		: FMath::InterpEaseInOut(0.f, 1.f, ClampedAlpha, StageIntroductionTimeline::DefaultEaseExponent);
	return FMath::Clamp(Eased, 0.f, 1.f);
}

FStageIntroductionSample FStageIntroductionTimeline::Sample(float Time) const
{
	const float ElapsedTime = FMath::Max(0.f, Time);

	for (int32 SegmentIndex = 0; SegmentIndex < Segments.Num(); ++SegmentIndex)
	{
		const FStageIntroductionSegment& Segment = Segments[SegmentIndex];
		if (ElapsedTime < Segment.StartTime + Segment.Duration)
		{
			FStageIntroductionSample Sample;
			Sample.Phase = Segment.Phase;
			Sample.SegmentIndex = SegmentIndex;
			Sample.ShotIndex = Segment.ShotIndex;
			Sample.Alpha = FMath::Clamp((ElapsedTime - Segment.StartTime) / Segment.Duration, 0.f, 1.f);
			return Sample;
		}
	}

	FStageIntroductionSample FinishedSample;
	FinishedSample.SegmentIndex = Segments.Num();
	return FinishedSample;
}

float FStageIntroductionTimeline::GetPhaseStartTime(EStageIntroductionPhase Phase) const
{
	for (const FStageIntroductionSegment& Segment : Segments)
	{
		if (Segment.Phase == Phase)
			return Segment.StartTime;
	}

	return -1.f;
}
