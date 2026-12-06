#include "Cage/CageStatePresentationTimeline.h"

namespace CageStateTimeline
{
	/** 区間[Start, End]のどこにいるかを0～1で返す。長さ0の区間は通過済み（Valueが端以上なら1）として扱う。 */
	float Progress(float Value, float Start, float End)
	{
		if (End - Start <= UE_KINDA_SMALL_NUMBER)
			return Value >= End ? 1.f : 0.f;

		return FMath::Clamp((Value - Start) / (End - Start), 0.f, 1.f);
	}
}

float FCageStatePresentationTimeline::ComputeTimeScale(const FCageStatePresentationTimings& Timings, float RespawnWaitSeconds)
{
	if (RespawnWaitSeconds <= 0.f)
		return 0.f;

	// 破壊演出が終わってから再構築を始める並びを保ったまま、復旧予定時点へ収める。
	const float Needed = FMath::Max(Timings.DissolveEndTime, 0.f) + FMath::Max(Timings.ReconstructLeadTime, 0.f);
	if (Needed <= UE_KINDA_SMALL_NUMBER)
		return 1.f;

	return FMath::Min(1.f, RespawnWaitSeconds / Needed);
}

FCageStatePresentationFrame FCageStatePresentationTimeline::Evaluate(const FCageStatePresentationTimings& Timings,
                                                                     float ElapsedSinceBreak, float RespawnRemaining,
                                                                     float TimeScale)
{
	using CageStateTimeline::Progress;

	const float Scale = FMath::Max(TimeScale, 0.f);

	// Editorで前後関係の崩れた値が入っても、各区間の順序（電気→Burst→消失）を保つ。
	const float RunEnd = FMath::Max(Timings.ElectricRunDuration, 0.f) * Scale;
	const float BurstEnd = FMath::Max(Timings.BurstEndTime, Timings.ElectricRunDuration) * Scale;
	const float DissolveEnd = FMath::Max(Timings.DissolveEndTime, Timings.BurstEndTime) * Scale;

	FCageStatePresentationFrame Frame;
	const float Elapsed = FMath::Max(ElapsedSinceBreak, 0.f);
	const float Dissolve = Progress(Elapsed, BurstEnd, DissolveEnd);

	// 電気は破壊直後から走り始め、Burstの後は消失に合わせて弱まる。
	Frame.ShortCircuit = Elapsed < BurstEnd ? Progress(Elapsed, 0.f, RunEnd) : 1.f - Dissolve;
	Frame.FrameRemain = 1.f - Dissolve;
	Frame.CutEdge = Dissolve > 0.f && Dissolve < 1.f ? 1.f : 0.f;
	Frame.Disabled = Dissolve;
	Frame.Warning = Elapsed >= DissolveEnd ? 1.f : 0.f;

	if (RespawnRemaining < 0.f)
		return Frame;

	const float Lead = FMath::Max(Timings.ReconstructLeadTime, 0.f) * Scale;
	const float HologramLead = FMath::Clamp(Timings.HologramLeadTime, 0.f, Timings.ReconstructLeadTime) * Scale;
	const float BuildLead = FMath::Clamp(Timings.BuildCompleteLeadTime, 0.f, Timings.HologramLeadTime) * Scale;
	if (Lead <= 0.f || RespawnRemaining > Lead)
		return Frame;

	// 復旧予定時点が近づいたら破壊側の見た目より再構築を優先する。残り時間はGameplayのTimerが正本なので、
	// Pause／Stage停止でTimerが止まれば再構築も同じ位置で止まり、見た目だけが先に復旧することはない。
	const float Countdown = Lead - RespawnRemaining;
	Frame = FCageStatePresentationFrame();
	Frame.bReconstructing = true;
	Frame.Reboot = Progress(Countdown, 0.f, Lead - HologramLead);
	Frame.Disabled = 1.f - Frame.Reboot;

	if (RespawnRemaining <= HologramLead)
	{
		const float SinceHologram = HologramLead - RespawnRemaining;
		Frame.Hologram = Progress(SinceHologram, 0.f, FMath::Max(Timings.HologramFadeInTime, 0.f) * Scale);
		Frame.FrameRemain = Progress(SinceHologram, 0.f, HologramLead - BuildLead);
		Frame.CutEdge = Frame.FrameRemain < 1.f ? 1.f : 0.f;
	}
	else
	{
		Frame.FrameRemain = 0.f;
	}

	return Frame;
}
