#pragma once

#include "CoreMinimal.h"
#include "Presentation/CaptureAudioSettings.h"
#include "UObject/ObjectKey.h"

/** 捕獲演出の段階の時刻（命中からの実時間・秒）です。値は捕獲演出Componentの調整値から渡します。 */
struct FCaptureAudioTimeline
{
	/** テレポート（光柱）が始まる時刻。ここまでが包み込み（Envelop）です。 */
	float TeleportStart = 0.0f;
	/** データ化が終わる時刻。ここまでが上昇（Rise）です。 */
	float CollapseStart = 0.0f;
	/** 捕獲が確定する時刻。ここまでが収束（Collapse）で、転送音を止めます。 */
	float End = 0.0f;
};

/** 転送音（Transfer Rise Sound）のある時点の値です。 */
struct FCaptureTransferRiseSample
{
	/** ピッチ倍率。 */
	float Pitch = 1.0f;
	/** Low Pass Filterの周波数（Hz）。 */
	float LowPassFrequency = 0.0f;
	/** 転送演出の音量倍率。音源補正とユーザー音量はAudioManagerが合成する。 */
	float Volume = 0.0f;
};

/**
 * 捕獲音の進行（命中音のピッチ・転送音のエンベロープ・確定音の選択・対象のBoar）です。WorldもActorも持ちません。
 * FCaptureAudioPlaybackが結果を使い、再生・停止・音量更新はAudioManagerへ依頼します。
 */
class REBOARGETCH_API FCaptureAudio
{
public:
	/** 転送音の開始時の値です。 */
	static FCaptureTransferRiseSample GetTransferRiseStart(const FCaptureAudioSettings& Settings);

	/** 命中からの経過秒数での転送音の値です。 */
	static FCaptureTransferRiseSample SampleTransferRise(float Age, const FCaptureAudioTimeline& Timeline, const FCaptureAudioSettings& Settings);

	/** 1回のNetでの捕獲数がしきい値以上なら、通常の確定音の代わりに複数捕獲の確定音を使います。 */
	static bool UseMultiCaptureConfirm(int32 SameUseCaptureCount, int32 MultiCaptureThreshold);

	/** Net 1回分の捕獲音を始めます（前の対象は捨て、経過時間を0に戻します）。 */
	void Begin(const UObject* FirstTarget);

	/** 捕獲音を鳴らしているNetで捕獲した対象を加えます。鳴らしていないときは何もしません。 */
	void AddTarget(const UObject* Target);

	/** 呼び出し側が渡す経過実時間（秒）を加えます。Pause中は呼び出し側で進行を止めます。 */
	void Advance(float RealDelta) { Age += RealDelta; }

	/** 対象を捨てて非アクティブにします。経過時間の初期化は次回のBeginで行います。 */
	void Reset();

	/** 捕獲音を鳴らしている（対象がいる）か。 */
	bool IsActive() const { return !Targets.IsEmpty(); }

	/** 鳴らしている捕獲音の対象か。確定した対象のうち1体でも対象なら確定音を鳴らします。 */
	bool Contains(const UObject* Target) const { return Targets.Contains(FObjectKey(Target)); }

	/** 命中からの経過秒数です。 */
	float GetAge() const { return Age; }

	/** 現在の経過時間での転送音の値です。 */
	FCaptureTransferRiseSample Sample(const FCaptureAudioTimeline& Timeline, const FCaptureAudioSettings& Settings) const
	{
		return SampleTransferRise(Age, Timeline, Settings);
	}

	/** 捕獲確定の時刻を過ぎたか（転送音を止める合図）。 */
	bool IsTransferFinished(const FCaptureAudioTimeline& Timeline) const { return Age >= Timeline.End; }

private:
	/** 同じ網の対象を確定時に照合する識別子。UObjectの寿命は延長しない。 */
	TArray<FObjectKey> Targets;
	/** 最初の命中からの経過実時間（秒）。Beginで0に戻す。 */
	float Age = 0.0f;
};

class UAudioComponent;
class USoundBase;

/** 命中・転送・確定・Orbit音の再生状態。呼び出し元が渡すWorldContextは呼び出し中だけ借ります。 */
class FCaptureAudioPlayback
{
public:
	/** 以前の捕獲音を止め、網1回分を開始します。Orbit音は独立して進みます。 */
	void Begin(UObject* WorldContext, const UObject* FirstTarget, USoundBase* NetHitSound, USoundBase* TransferRiseSound,
		const FCaptureAudioSettings& Settings);
	/** 現在の網の確定音の対象に追加します。 */
	void AddTarget(const UObject* Target) { Progress.AddTarget(Target); }
	/** Pauseを除いた実時間差分（秒）で転送音を進めます。 */
	void Update(UObject* WorldContext, float RealDelta, const FCaptureAudioTimeline& Timeline,
		const FCaptureAudioSettings& Settings);
	/** Stopで命中・転送音を停止した後、呼び出し元が選んだ確定音を再生します。 */
	void PlayConfirmation(UObject* WorldContext, USoundBase* Sound, float Volume);
	/** 捕獲音を止めます。Clearへの引き継ぎでは確定音を自然に終わらせます。 */
	void Stop(UObject* WorldContext, bool bKeepConfirmedTail = false);
	/** 捕獲音の確定対象を追跡しているか。 */
	bool IsActive() const { return Progress.IsActive(); }
	/** 捕獲確定通知の対象が現在の網に属するか。 */
	bool Contains(const UObject* Target) const { return Progress.Contains(Target); }
	/** World TickがStage終了を監視する間、確定音の再生参照が有効かを返します。 */
	bool HasConfirmationVoice() const { return CaptureConfirmVoice.IsValid(); }

	/** 以前のOrbit音を止め、今回の音と減衰の開始時刻（Orbitの実時間・秒）を設定します。 */
	void StartOrbit(UObject* WorldContext, USoundBase* Sound, float Volume, float OrbitDuration, float FadeOutDuration);
	/** Orbit開始からの実時間（秒）に達したら一度だけ減衰を開始します。 */
	void UpdateOrbit(UObject* WorldContext, float OrbitAge, float FadeOutDuration);
	/** 中断では即停止し、自然終了では既に始まった減衰をAudioManagerに任せます。 */
	void StopOrbit(UObject* WorldContext, bool bFade, float FadeOutDuration);

private:
	/** 網1回分の確定対象と経過時間。 */
	FCaptureAudio Progress;
	/** 命中SEの再生参照。音の自然終了による破棄を妨げません。 */
	TWeakObjectPtr<UAudioComponent> NetHitVoice;
	/** 転送SEの音量・ピッチ・フィルターを更新する弱参照。 */
	TWeakObjectPtr<UAudioComponent> TransferRiseVoice;
	/** 正常終了後の余韻にも使う確定SEの弱参照。 */
	TWeakObjectPtr<UAudioComponent> CaptureConfirmVoice;
	/** Orbit終了時に停止または減衰させるループSEの弱参照。 */
	TWeakObjectPtr<UAudioComponent> CaptureOrbitVoice;
	/** Orbit音の減衰開始時刻（Orbit開始からの実時間・秒）。 */
	float OrbitSoundFadeStart = 0.f;
	/** Orbit音の減衰を開始済みか。 */
	bool bOrbitSoundFading = false;
};
