#include "Presentation/CaptureAudio.h"

#include "Audio/BoarAudioManagerSubsystem.h"
#include "Components/AudioComponent.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"

namespace CaptureAudio
{
	/** 段階の長さが0でも割り算しないための最小秒数。 */
	constexpr float MinDuration = .001f;
}

FCaptureTransferRiseSample FCaptureAudio::GetTransferRiseStart(const FCaptureAudioSettings& Settings)
{
	FCaptureTransferRiseSample Sample;
	Sample.Pitch = FMath::Max(UE_SMALL_NUMBER, Settings.BasePitch);
	Sample.LowPassFrequency = FMath::Max(0.f, Settings.BaseLowPass);
	Sample.Volume = FMath::Max(0.f, Settings.BaseVolume);
	return Sample;
}

FCaptureTransferRiseSample FCaptureAudio::SampleTransferRise(float Age, const FCaptureAudioTimeline& Timeline,
	const FCaptureAudioSettings& Settings)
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
	// 負の差分も調整できるため、合成後に倍率と周波数の下限を適用します。
	Sample.Pitch = FMath::Max(UE_SMALL_NUMBER,
		Settings.BasePitch + Settings.PitchEnvelop * Envelop + Settings.PitchRise * Rise + Settings.PitchCollapse * Collapse);
	Sample.LowPassFrequency = FMath::Max(0.f,
		Settings.BaseLowPass + Settings.LowPassEnvelop * Envelop + Settings.LowPassRise * Rise - Settings.LowPassCollapse * Collapse);
	Sample.Volume = FMath::Max(0.f, (Settings.BaseVolume + Settings.VolumeEnvelop * Envelop + Settings.VolumeRise * Rise) * (1.f - Collapse));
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


static UBoarAudioManagerSubsystem* GetCaptureAudioManager(UObject* WorldContext)
{
	const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	const UGameInstance* Instance = World ? World->GetGameInstance() : nullptr;
	return Instance ? Instance->GetSubsystem<UBoarAudioManagerSubsystem>() : nullptr;
}

static UAudioComponent* SpawnCaptureAudio(UObject* WorldContext, USoundBase* Sound, float Volume, float Pitch = 1.f)
{
	auto* Audio = GetCaptureAudioManager(WorldContext);
	return Audio ? Audio->SpawnSoundEffect2D(WorldContext, Sound, Volume, Pitch) : nullptr;
}

static void StopCaptureVoice(UObject* WorldContext, UAudioComponent* Voice, float FadeOutDuration = 0.f)
{
	if (!IsValid(Voice) || !Voice->IsPlaying())
		return;

	if (auto* Audio = GetCaptureAudioManager(WorldContext))
		Audio->StopManagedSound(Voice, FadeOutDuration);
	else if (FadeOutDuration > 0.0f)
		Voice->FadeOut(FadeOutDuration, 0.0f);
	else
		Voice->Stop();
}

void FCaptureAudioPlayback::Begin(UObject* WorldContext, const UObject* FirstTarget, USoundBase* NetHitSound,
	USoundBase* TransferRiseSound, const FCaptureAudioSettings& Settings)
{
	Stop(WorldContext);

	Progress.Begin(FirstTarget);
	NetHitVoice = SpawnCaptureAudio(WorldContext, NetHitSound, Settings.ImpactVolume,
		FMath::FRandRange(Settings.ImpactPitchMin, Settings.ImpactPitchMax));

	// 軌道が省略されても、同じ実時間で進む転送フェーズに追従する。
	const FCaptureTransferRiseSample Start = FCaptureAudio::GetTransferRiseStart(Settings);
	TransferRiseVoice = SpawnCaptureAudio(WorldContext, TransferRiseSound, Start.Volume, Start.Pitch);
	if (UAudioComponent* Voice = TransferRiseVoice.Get())
	{
		Voice->SetLowPassFilterEnabled(true);
		Voice->SetLowPassFilterFrequency(Start.LowPassFrequency);
	}
}

void FCaptureAudioPlayback::Update(UObject* WorldContext, float RealDelta, const FCaptureAudioTimeline& Timeline,
	const FCaptureAudioSettings& Settings)
{
	Progress.Advance(RealDelta);

	UAudioComponent* Voice = TransferRiseVoice.Get();
	if (!Voice || !Voice->IsPlaying())
		return;

	const FCaptureTransferRiseSample Sample = Progress.Sample(Timeline, Settings);
	Voice->SetPitchMultiplier(Sample.Pitch);
	Voice->SetLowPassFilterFrequency(Sample.LowPassFrequency);

	if (auto* Audio = GetCaptureAudioManager(WorldContext))
	{
		// ユーザー設定を変更した直後も同じ演出倍率が使われるよう、AudioManagerに保持させる。
		Audio->SetManagedSoundEffectVolume(Voice, Sample.Volume);
	}

	if (Progress.IsTransferFinished(Timeline))
	{
		StopCaptureVoice(WorldContext, Voice);
		TransferRiseVoice.Reset();
	}
}

void FCaptureAudioPlayback::PlayConfirmation(UObject* WorldContext, USoundBase* Sound, float Volume)
{
	CaptureConfirmVoice = SpawnCaptureAudio(WorldContext, Sound, Volume);
}

void FCaptureAudioPlayback::Stop(UObject* WorldContext, bool bKeepConfirmedTail)
{
	const auto Stop = [WorldContext](TWeakObjectPtr<UAudioComponent>& Voice)
	{
		StopCaptureVoice(WorldContext, Voice.Get());
		Voice.Reset();
	};

	Stop(NetHitVoice);
	Stop(TransferRiseVoice);

	if (!bKeepConfirmedTail)
	{
		Stop(CaptureConfirmVoice);
	}

	Progress.Reset();
}

void FCaptureAudioPlayback::StartOrbit(UObject* WorldContext, USoundBase* Sound, float Volume,
	float OrbitDuration, float FadeOutDuration)
{
	StopOrbit(WorldContext, false, FadeOutDuration);

	if (!Sound)
		return;

	CaptureOrbitVoice = SpawnCaptureAudio(WorldContext, Sound, Volume);

	// フェードアウトはOrbitの終わりで無音になるように始める。OrbitのPresetが読めないときはフェードせず、Orbitの終了で止める。
	OrbitSoundFadeStart = OrbitDuration > 0.f ? FMath::Max(0.f, OrbitDuration - FadeOutDuration) : TNumericLimits<float>::Max();
	bOrbitSoundFading = false;
}

void FCaptureAudioPlayback::UpdateOrbit(UObject* WorldContext, float OrbitAge, float FadeOutDuration)
{
	UAudioComponent* Voice = CaptureOrbitVoice.Get();
	if (!Voice || bOrbitSoundFading || OrbitAge < OrbitSoundFadeStart)
		return;

	bOrbitSoundFading = true;
	StopCaptureVoice(WorldContext, Voice, FadeOutDuration);
}

void FCaptureAudioPlayback::StopOrbit(UObject* WorldContext, bool bFade, float FadeOutDuration)
{
	if (UAudioComponent* Voice = CaptureOrbitVoice.Get())
	{
		// 自然終了ではフェード中ならそのまま消えるのを待つ。中断はすぐに止める。
		if (!bFade)
		{
			StopCaptureVoice(WorldContext, Voice);
		}
		else if (!bOrbitSoundFading)
		{
			StopCaptureVoice(WorldContext, Voice, FMath::Max(KINDA_SMALL_NUMBER, FadeOutDuration));
		}
	}

	CaptureOrbitVoice.Reset();
	bOrbitSoundFading = false;
}
