#pragma once

#include "CoreMinimal.h"

/** 捕獲地点の演出の時刻（命中からの実時間・秒）です。値は捕獲演出Componentの調整値から求めて渡します。 */
struct FCaptureVisualTimeline
{
	/** データ化の開始（Hit Stop＋Slow）。 */
	float DataStart = 0.f;
	/** データ化（Dissolve）の長さ。 */
	float DissolveDuration = 0.f;
	/** 転送完了（上昇しながら吸い込まれる）の長さ。 */
	float FinishDuration = 0.f;

	/** 捕獲が確定する時刻（データ化の開始＋Dissolve＋転送完了）。 */
	float GetTotal() const { return DataStart + DissolveDuration + FinishDuration; }
};

/** 発光（Glow Material）の調整値です。 */
struct FCaptureGlowSettings
{
	/** 命中直後とデータ化開始時の発光色。 */
	FLinearColor StartColor = FLinearColor::White;
	FLinearColor PeakColor = FLinearColor::White;
	/** 命中直後の白いフラッシュの長さ（0ならフラッシュなし）・色・強さ。 */
	float HitFlashDuration = 0.f;
	FLinearColor HitFlashColor = FLinearColor::White;
	float HitFlashGlowAmount = 1.f;
};

/** 発光のある時点の値です（GlowAmount・GlowColor）。 */
struct FCaptureGlowSample
{
	float Amount = 0.f;
	FLinearColor Color = FLinearColor::White;
};

/** リングVFXのある時点の値です。 */
struct FCaptureRingSample
{
	/** VFX Scaleに掛ける倍率。 */
	float ScaleMultiplier = 1.f;
	/** User.Colorの不透明度。 */
	float Alpha = 1.f;
};

/** データ化（DataMaterial・残像Proxy）のある時点の値です。 */
struct FCaptureDataSample
{
	/** DataMaterialのDissolveProgress（1を少し超えて完全に消える）。 */
	float DissolveProgress = 0.f;
	/** DataMaterialのGlowAmount。 */
	float GlowAmount = 1.f;
	/** 転送完了の進行度（0→1）。上昇距離に掛けます。 */
	float RiseProgress = 0.f;
	/** 残像Proxyの横幅の倍率（上昇しながら細くなる）。 */
	float WidthScale = 1.f;
};

/** テレポートVFXに渡すBoarの大きさです。 */
struct FCaptureTeleportShape
{
	/** 足元の位置（VFXの原点）。 */
	FVector Foot = FVector::ZeroVector;
	float Radius = 0.f;
	float Height = 0.f;
};

/**
 * 捕獲演出の見た目（発光・捕獲リング・データ化・テレポート光・Cage受信リング）のカーブです。WorldもActorも持ちません。
 * Material・Niagara・Meshへの適用と、対象の生成・後片付けは捕獲演出Componentが行います。
 */
struct REBOARGETCH_API FCaptureVisual
{
	/** 捕獲リングの出現時の不透明度。 */
	static constexpr float RingAlphaOnSpawn = .82f;
	/** Cage受信リングの出現時の不透明度と、VFX Scaleに対する出現時の倍率。 */
	static constexpr float ReceptionAlpha = .9f;
	static constexpr float ReceptionSpawnScale = .65f;

	/** 命中からの経過秒数での発光です。命中直後は白いフラッシュから通常の発光へ戻し、データ化開始までに最大へ上げます。 */
	static FCaptureGlowSample SampleGlow(float Age, const FCaptureVisualTimeline& Timeline, const FCaptureGlowSettings& Settings);

	/** 命中からの経過秒数での捕獲リングです。広がってから、転送完了に向けて薄くなります。 */
	static FCaptureRingSample SampleRing(float Age, const FCaptureVisualTimeline& Timeline);

	/** データ化の開始からの経過秒数でのデータ化です。 */
	static FCaptureDataSample SampleData(float DataAge, const FCaptureVisualTimeline& Timeline, float EndWidthScale);

	/** Cage受信リングです。広がりながら薄くなります。 */
	static FCaptureRingSample SampleReception(float Age, float Duration);

	/** テレポート光を出す時刻（データ化の少し前）です。 */
	static float GetTeleportStart(const FCaptureVisualTimeline& Timeline, float LeadTime);

	/** テレポートVFXの中での捕獲確定の時刻（テレポート開始から）です。 */
	static float GetTeleportCommitTime(const FCaptureVisualTimeline& Timeline, float TeleportStart);

	/**
	 * テレポートVFXに渡す足元と大きさです。Boundsが無ければ捕獲位置と既定の大きさを使い、小さすぎるBoundsは下限まで広げます。
	 * @param Bounds MeshのBounds（Origin, BoxExtent）。Meshが無ければnullptrです。
	 */
	static FCaptureTeleportShape GetTeleportShape(const FVector& CaptureLocation, const TPair<FVector, FVector>* Bounds);
};
