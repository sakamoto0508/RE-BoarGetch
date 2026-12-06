#include "Presentation/StageIntroductionTimeline.h"

#include "Curves/CurveFloat.h"

namespace StageIntroductionTimeline
{
	/** 0除算と、1フレームで終わってしまう区間を避けるための区間の下限（秒）。 */
	constexpr float MinSegmentDuration = .05f;

	/** 転送の区切りの間隔の下限（割合）。区切りが重なった設定でも0除算にしない。 */
	constexpr float MinTransferWindow = .01f;

	/** カーブ未設定時のEase In/Outの指数。 */
	constexpr float DefaultEaseExponent = 2.f;
}

void FStageIntroductionTimeline::AddSegment(EStageIntroductionPhase Phase, int32 ShotIndex, float Duration)
{
	FStageIntroductionSegment& S = Segments.AddDefaulted_GetRef();
	S.Phase = Phase;
	S.ShotIndex = ShotIndex;
	S.StartTime = TotalDuration;
	S.Duration = FMath::Max(StageIntroductionTimeline::MinSegmentDuration, Duration);
	TotalDuration += S.Duration;
}

FStageIntroductionTimeline FStageIntroductionTimeline::Build(const FStageIntroductionModeSettings& Mode,
	float OverviewShotDuration, TConstArrayView<float> LandmarkShotDurations)
{
	FStageIntroductionTimeline Timeline;

	if (Mode.bPlayOverview && OverviewShotDuration > 0.f)
		Timeline.AddSegment(EStageIntroductionPhase::Overview, 0, OverviewShotDuration * Mode.OverviewTimeScale);

	const int32 LandmarkCount = FMath::Min(FMath::Max(Mode.MaxLandmarkShots, 0), LandmarkShotDurations.Num());
	for (int32 I = 0; I < LandmarkCount; ++I)
		Timeline.AddSegment(EStageIntroductionPhase::Landmark, I, LandmarkShotDurations[I]);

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

FStageIntroductionTransferSample FStageIntroductionTimeline::SampleTransfer(const FStageIntroductionTransferTiming& Timing,
	float TransferAlpha)
{
	using namespace StageIntroductionTimeline;

	// 区切りは Form < Solidify < 1 の順に揃える（BPで値を入れ替えても演出が逆再生にならないように）。
	const float Form = FMath::Clamp(Timing.FormStart, 0.f, 1.f - 2.f * MinTransferWindow);
	const float Solidify = FMath::Clamp(Timing.SolidifyStart, Form + MinTransferWindow, 1.f - MinTransferWindow);
	const float A = FMath::Clamp(TransferAlpha, 0.f, 1.f);

	FStageIntroductionTransferSample Out;
	Out.FormProgress = FMath::Clamp((A - Form) / (Solidify - Form), 0.f, 1.f);
	Out.SolidifyAlpha = FMath::Clamp((A - Solidify) / (1.f - Solidify), 0.f, 1.f);
	return Out;
}

float FStageIntroductionTimeline::EaseShotAlpha(float Alpha, const UCurveFloat* Curve)
{
	const float A = FMath::Clamp(Alpha, 0.f, 1.f);
	const float Eased = Curve
		? Curve->GetFloatValue(A)
		: FMath::InterpEaseInOut(0.f, 1.f, A, StageIntroductionTimeline::DefaultEaseExponent);
	return FMath::Clamp(Eased, 0.f, 1.f);
}

FStageIntroductionSample FStageIntroductionTimeline::Sample(float Time) const
{
	const float T = FMath::Max(0.f, Time);

	for (int32 I = 0; I < Segments.Num(); ++I)
	{
		const FStageIntroductionSegment& S = Segments[I];
		if (T < S.StartTime + S.Duration)
		{
			FStageIntroductionSample Out;
			Out.Phase = S.Phase;
			Out.SegmentIndex = I;
			Out.ShotIndex = S.ShotIndex;
			Out.Alpha = FMath::Clamp((T - S.StartTime) / S.Duration, 0.f, 1.f);
			return Out;
		}
	}

	FStageIntroductionSample Done;
	Done.Phase = EStageIntroductionPhase::Finished;
	Done.SegmentIndex = Segments.Num();
	return Done;
}

float FStageIntroductionTimeline::GetPhaseStartTime(EStageIntroductionPhase Phase) const
{
	for (const FStageIntroductionSegment& S : Segments)
	{
		if (S.Phase == Phase)
			return S.StartTime;
	}

	return -1.f;
}
