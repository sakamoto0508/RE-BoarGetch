#pragma once

#include "CoreMinimal.h"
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
	/** 音量。Master・Sound Effect音量を掛ける前の値です。 */
	float Volume = 0.0f;
};

/**
 * 捕獲音の進行（命中音のピッチ・転送音のエンベロープ・確定音の選択・対象のBoar）です。WorldもActorも持ちません。
 * 音の再生・停止・Audio Componentへの適用は捕獲演出Componentが行います。
 */
class REBOARGETCH_API FCaptureAudio
{
public:
	/** 命中音のピッチの揺らぎ幅（毎回少しだけ変えて単調にしない）。 */
	static constexpr float ImpactPitchMin = 0.97f;
	static constexpr float ImpactPitchMax = 1.03f;

	/** 転送音の開始時の値です。 */
	static FCaptureTransferRiseSample GetTransferRiseStart();

	/** 命中からの経過秒数での転送音の値です。 */
	static FCaptureTransferRiseSample SampleTransferRise(float Age, const FCaptureAudioTimeline& Timeline);

	/** 1回のNetでの捕獲数がしきい値以上なら、通常の確定音の代わりに複数捕獲の確定音を使います。 */
	static bool UseMultiCaptureConfirm(int32 SameUseCaptureCount, int32 MultiCaptureThreshold);

	/** Net 1回分の捕獲音を始めます（前の対象は捨て、経過時間を0に戻します）。 */
	void Begin(const UObject* FirstTarget);

	/** 捕獲音を鳴らしているNetで捕獲した対象を加えます。鳴らしていないときは何もしません。 */
	void AddTarget(const UObject* Target);

	/** 経過時間を進めます。 */
	void Advance(float RealDelta) { Age += RealDelta; }

	/** 対象を捨てて止まった状態にします。 */
	void Reset();

	/** 捕獲音を鳴らしている（対象がいる）か。 */
	bool IsActive() const { return !Targets.IsEmpty(); }

	/** 鳴らしている捕獲音の対象か。確定した対象のうち1体でも対象なら確定音を鳴らします。 */
	bool Contains(const UObject* Target) const { return Targets.Contains(FObjectKey(Target)); }

	/** 命中からの経過秒数です。 */
	float GetAge() const { return Age; }

	/** 現在の経過時間での転送音の値です。 */
	FCaptureTransferRiseSample Sample(const FCaptureAudioTimeline& Timeline) const { return SampleTransferRise(Age, Timeline); }

	/** 捕獲確定の時刻を過ぎたか（転送音を止める合図）。 */
	bool IsTransferFinished(const FCaptureAudioTimeline& Timeline) const { return Age >= Timeline.End; }

private:
	TArray<FObjectKey> Targets;
	float Age = 0.0f;
};
