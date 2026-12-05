#pragma once

#include "CoreMinimal.h"

class UCurveFloat;

/** 勝利カメラの配置です。注視点から向き・距離・高さで置き、後退の進み具合に応じて最大後退量まで離します。 */
struct FStageClearCameraLayout
{
	/** 消失地点（開始時に固定した注視点）。 */
	FVector FocusPoint = FVector::ZeroVector;
	/** 注視点からカメラへの水平方向。 */
	FVector Direction = FVector::ForwardVector;
	/** 開始時の注視点からの水平距離（cm）。 */
	float Distance = 0.f;
	/** 開始時の注視点からの高さ（cm）。 */
	float Height = 0.f;
	/** 壁で縮めた後の最大の後退距離（cm）。 */
	float RetreatDistance = 0.f;
	/** 壁で縮めた後の最大の後退高さ（cm）。 */
	float RetreatHeight = 0.f;
};

/** データ化（分解）の見た目です。 */
struct FStageClearDissolveSample
{
	/** DataMaterialのDissolveProgress（最後は1を少し超えて完全に消える）。 */
	float Progress = 0.f;
	/** DataMaterialの発光量（開始時に強く、終了時に1）。 */
	float GlowAmount = 1.f;
};

/**
 * StageClear演出の見た目のカーブと勝利カメラの配置の計算です。WorldもActorも持ちません。
 * 壁の判定（Sweep）・カメラの生成・Mesh/VFXへの適用はStageClear演出のDirectorが行います。
 */
struct REBOARGETCH_API FStageClearPresentationCurves
{
	/** 勝利カメラの向きの候補の数です。 */
	static constexpr int32 CameraCandidateCount = 5;

	//-------------------------------------------------
	// 勝利カメラ
	//-------------------------------------------------

	/** 試す向き（プレイヤーの正面からのYaw）です。斜め前の片側→反対側→それぞれさらに外側→真正面の順。 */
	static TStaticArray<float, CameraCandidateCount> GetCameraYawCandidates(float YawOffset);

	/** 候補の向きの評価です。最終位置まで通る割合に、現在のカメラから開始位置までが通るなら加点します。 */
	static float ScoreCameraCandidate(float ClearFraction, bool bBlendPathBlocked);

	/** 今までの最良よりはっきり良い評価か（僅差なら先に試した向きを残す）です。 */
	static bool IsBetterCameraScore(float Score, float BestScore);

	/** 最終位置まで通らない向きのとき、後退量をどこまで縮めるかの割合（0〜1、近距離側は維持）です。 */
	static float GetRetreatScale(float Distance, float Height, float RetreatDistance, float RetreatHeight, float ClearFraction);

	/** 後退の進み具合（0〜1）でのカメラ位置です。 */
	static FVector GetCameraLocation(const FStageClearCameraLayout& Layout, float Retreat);

	/** 経過割合から後退の進み具合です。CurveがあればCurve、無ければEase In-Out。 */
	static float EvaluateRetreat(float T, const UCurveFloat* Curve, float EaseExponent);

	//-------------------------------------------------
	// 発光・分解・粒子
	//-------------------------------------------------

	/** 分解が始まるまでの発光量です（控えめな発光から1へ）。 */
	static float GetGlowAmount(float Age, float Ramp);

	/** 分解の進み具合での見た目です。 */
	static FStageClearDissolveSample SampleDissolve(float Age, float Duration);

	/** 後退の終わりに粒子を薄くし始める経過時間です。 */
	static float GetParticleFadeStart(float RetreatDuration, float FadeDuration);

	/** 粒子の不透明度です（後退の終わりのFadeDurationで1→0）。 */
	static float GetParticleAlpha(float RetreatAge, float RetreatDuration, float FadeDuration);

	//-------------------------------------------------
	// アニメーション
	//-------------------------------------------------

	/** 勝利Montageを止める位置です（終端からBlend Out＋余裕の分だけ手前）。 */
	static float GetMontageHoldPosition(float PlayLength, float BlendOutTime);

	/** Montageが使えないときの代替ジャンプの高さです（Delay後に一度だけ跳ねる）。 */
	static float GetFallbackJumpHeight(float Age, float Delay, float Height);
};
