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

/**
 * 通常カメラの位置から勝利カメラの開始位置への移動（注視点を中心に回り込む円弧）です。
 * 位置は注視点からのオフセット（ワールド座標、cm）で持ち、水平の向き（Yaw）・水平距離・高さをそれぞれ補間します。
 */
struct FStageClearCameraApproach
{
	/** 回り込みの中心（勝利カメラの注視点、ワールド座標）。 */
	FVector FocusPoint = FVector::ZeroVector;
	/** 移動開始時のカメラの、注視点からのオフセット（cm）。 */
	FVector StartOffset = FVector::ZeroVector;
	/** 移動終了時（勝利カメラの開始位置）の、注視点からのオフセット（cm）。 */
	FVector EndOffset = FVector::ZeroVector;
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
	static constexpr int32 CameraCandidateCount = 7;

	//-------------------------------------------------
	// 勝利カメラ
	//-------------------------------------------------

	/** 試す向き（プレイヤーの正面からのYaw）です。斜め前の片側→反対側→それぞれさらに外側→真正面→最後に両側の真横寄りの順。 */
	static TStaticArray<float, CameraCandidateCount> GetCameraYawCandidates(float YawOffset);

	/**
	 * 候補の向きの評価です。最終位置まで通る割合に、現在のカメラから開始位置までが通るなら加点します。
	 * StartFractionは開始位置が経路上のどこか（割合）で、開始位置より手前で塞がれる向き（カメラが遮蔽物の中・向こうに置かれる）は大きく減点します。
	 */
	static float ScoreCameraCandidate(float ClearFraction, bool bBlendPathBlocked, float StartFraction = 0.f);

	/** 今までの最良よりはっきり良い評価か（僅差なら先に試した向きを残す）です。 */
	static bool IsBetterCameraScore(float Score, float BestScore);

	/** 最終位置まで通らない向きのとき、後退量をどこまで縮めるかの割合（0〜1、近距離側は維持）です。 */
	static float GetRetreatScale(float Distance, float Height, float RetreatDistance, float RetreatHeight, float ClearFraction);

	/** 後退の進み具合（0〜1）でのカメラ位置です。 */
	static FVector GetCameraLocation(const FStageClearCameraLayout& Layout, float Retreat);

	/** 経過割合から後退の進み具合です。CurveがあればCurve、無ければEase In-Out。 */
	static float EvaluateRetreat(float T, const UCurveFloat* Curve, float EaseExponent);

	/**
	 * 回り込みの進み具合（0〜1）でのカメラ位置です。向きは近い側へ回り（最大180度）、水平距離と高さは直線補間します。
	 * 直線補間と違い、開始と終了の間で注視点（プレイヤー）へ近づかないため、背後から正面へ回るときにプレイヤーの横をかすめません。
	 */
	static FVector GetApproachLocation(const FStageClearCameraApproach& Approach, float Alpha);

	/**
	 * StartからEndへの線分が、最初にいずれかの箱へ入る位置の割合（0〜1）です。どの箱にも入らなければ1。
	 * Startを内側に含む箱は無視します（カメラ用の当たり判定を持たない檻など、Traceでは分からない遮蔽物に使います）。
	 */
	static float GetBoxBlockFraction(TArrayView<const FBox> Boxes, const FVector& Start, const FVector& End);

	/** 経過割合（0〜1、範囲外はClamp）から回り込みの進み具合です（Ease In-Out）。 */
	static float EvaluateApproach(float T, float EaseExponent);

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
	// 初回Clear報酬コインの降下
	//-------------------------------------------------

	/**
	 * 降下の開始位置です。ToCameraは到達点から勝利カメラへの向き（水平成分だけを使う）、OffsetはX：カメラ側、Y：画面の右、Z：上（cm）。
	 * OutSwayAxisへ画面の右方向（ワールドの水平単位ベクトル）を返します。ToCameraが水平成分を持たなければワールドX軸を使います。
	 */
	static FVector GetRewardCoinStart(const FVector& Target, const FVector& ToCamera, const FVector& Offset, FVector& OutSwayAxis);

	/** 経過割合（0〜1、範囲外はClamp）から降下の進み具合（0〜1）です。CurveがあればCurve、無ければEase In（終盤ほど速い吸い寄せ）。 */
	static float EvaluateRewardCoinDrop(float T, const UCurveFloat* Curve, float EaseExponent);

	/**
	 * 降下中の位置です。StartからTarget（毎フレームのPlayer位置）へProgressで寄せ、経過割合Tに応じて画面の横へSwayAmplitudeだけふくらませます。
	 * ふくらみはT=0とT=1で0なので、出現位置と到達点は変わりません。
	 */
	static FVector GetRewardCoinLocation(const FVector& Start, const FVector& Target, const FVector& SwayAxis, float T, float Progress,
	                                     float SwayAmplitude);

	/** 出現からAge秒の大きさ（0〜1、Ease Out）。Durationが0以下なら最初から等倍です。 */
	static float GetRewardCoinAppearScale(float Age, float Duration);

	//-------------------------------------------------
	// アニメーション
	//-------------------------------------------------

	/** 勝利Montageを止める位置です（終端からBlend Out＋余裕の分だけ手前）。 */
	static float GetMontageHoldPosition(float PlayLength, float BlendOutTime);

	/** Montageが使えないときの代替ジャンプの高さです（Delay後に一度だけ跳ねる）。 */
	static float GetFallbackJumpHeight(float Age, float Delay, float Height);
};
