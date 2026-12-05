#include "Presentation/CaptureAudio.h"

namespace CaptureAudio
{
	/** 段階の長さが0でも割り算しないための最小秒数。 */
	constexpr float MinDuration = .001f;

	/** 転送音の開始時の音量・ピッチ・Low Pass周波数（Hz）。 */
	constexpr float BaseVolume = .12f;
	constexpr float BasePitch = .78f;
	constexpr float BaseLowPass = 450.f;

	/** 各段階（包み込み Envelop / 上昇 Rise / 収束 Collapse）が転送音へ足す量。 */
	constexpr float PitchEnvelop = .12f;
	constexpr float PitchRise = .53f;
	constexpr float PitchCollapse = .13f;
	constexpr float LowPassEnvelop = 350.f;
	constexpr float LowPassRise = 2600.f;
	constexpr float LowPassCollapse = 650.f;
	constexpr float VolumeEnvelop = .23f;
	constexpr float VolumeRise = .47f;
}

FCaptureTransferRiseSample FCaptureAudio::GetTransferRiseStart()
{
	using namespace CaptureAudio;

	FCaptureTransferRiseSample Sample;
	Sample.Pitch = BasePitch;
	Sample.LowPassFrequency = BaseLowPass;
	Sample.Volume = BaseVolume;
	return Sample;
}

FCaptureTransferRiseSample FCaptureAudio::SampleTransferRise(float Age, const FCaptureAudioTimeline& Timeline)
{
	using namespace CaptureAudio;

	// 3つの段階をそれぞれ0→1の進行度にする。
	// Envelop: 命中〜テレポート開始、Rise: テレポート開始〜データ化終了、Collapse: データ化終了〜捕獲確定。
	const float Envelop = FMath::Clamp(Age / FMath::Max(MinDuration, Timeline.TeleportStart), 0.f, 1.f);
	const float Rise = FMath::SmoothStep(0.f, 1.f, FMath::Clamp(
		(Age - Timeline.TeleportStart) / FMath::Max(MinDuration, Timeline.CollapseStart - Timeline.TeleportStart), 0.f, 1.f));
	const float Collapse = FMath::SmoothStep(0.f, 1.f, FMath::Clamp(
		(Age - Timeline.CollapseStart) / FMath::Max(MinDuration, Timeline.End - Timeline.CollapseStart), 0.f, 1.f));

	FCaptureTransferRiseSample Sample;
	Sample.Pitch = BasePitch + PitchEnvelop * Envelop + PitchRise * Rise + PitchCollapse * Collapse;
	Sample.LowPassFrequency = BaseLowPass + LowPassEnvelop * Envelop + LowPassRise * Rise - LowPassCollapse * Collapse;
	Sample.Volume = (BaseVolume + VolumeEnvelop * Envelop + VolumeRise * Rise) * (1.f - Collapse);
	return Sample;
}

bool FCaptureAudio::UseMultiCaptureConfirm(int32 SameUseCaptureCount, int32 MultiCaptureThreshold)
{
	return SameUseCaptureCount >= MultiCaptureThreshold;
}

void FCaptureAudio::Begin(const UObject* FirstTarget)
{
	Targets.Reset();
	Targets.Add(FObjectKey(FirstTarget));
	Age = 0.0f;
}

void FCaptureAudio::AddTarget(const UObject* Target)
{
	if (IsActive())
	{
		Targets.Add(FObjectKey(Target));
	}
}

void FCaptureAudio::Reset()
{
	Targets.Reset();
}

