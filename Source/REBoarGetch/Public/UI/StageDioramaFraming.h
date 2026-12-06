#pragma once

#include "CoreMinimal.h"

/** ジオラマが鉛直軸まわりに一周するあいだに占める円柱の範囲（プレビューActorのローカル座標、cm）。 */
struct FStageDioramaTurntableVolume
{
	/** 回転軸の位置（XY）。全部品を囲む箱の中心で、見た目の中心として使う。 */
	FVector2D AxisCenter = FVector2D::ZeroVector;
	/** 回転軸から最も遠い点までの水平距離（cm）。 */
	float Radius = 0.f;
	/** 全部品の下端の高さ（cm）。 */
	float MinZ = 0.f;
	/** 全部品の上端の高さ（cm）。 */
	float MaxZ = 0.f;
};

/** 回転するジオラマを収めるカメラの配置（プレビューActorのローカル座標、cm）。 */
struct FStageDioramaCameraPlacement
{
	/** カメラの位置（cm）。 */
	FVector Location = FVector::ZeroVector;
	/** カメラの向き。Pitchが負で見下ろす。 */
	FRotator Rotation = FRotator::ZeroRotator;
};

/**
 * Stage選択ジオラマのカメラ距離と注視点の計算です。WorldもActorも持ちません。
 * どの回転角でも画面からはみ出さないよう、部品の外形点から回転で掃く円柱を求め、その円柱全体を透視投影の画角へ収めます。
 * 生成時に一度だけ呼ぶ前提で、毎Tickの再計算はしません。
 */
struct REBOARGETCH_API FStageDioramaFraming
{
	/**
	 * 部品の外形点（Actorローカル、cm。各部品のBoundsの8隅を部品のTransformで変換したものなど）から、回転軸と回転で掃く円柱を求めます。
	 * 点が無ければ既定値（全て0）を返します。
	 */
	static FStageDioramaTurntableVolume ComputeTurntableVolume(TConstArrayView<FVector> LocalPoints);

	/**
	 * 円柱全体が画面に収まり、画面上の上下の中心が指定の高さに来るカメラ配置を返します。
	 * @param PitchDegrees 見下ろす角度（degree、正の値で下向き）。
	 * @param YawDegrees カメラが向く水平方向（degree）。
	 * @param HorizontalFOVDegrees 水平画角（degree、SceneCaptureのFOVAngleと同じ定義）。
	 * @param AspectRatio 撮影先の幅÷高さ。
	 * @param FillRatio 画面の端からの余白を除いた範囲（画面の半幅・半高に対する割合、0～1）。ジオラマはこの内側に収まる。
	 * @param CenterHeight ジオラマの上下の中心を置く高さ（画面の上端0・下端1、0.5で中央）。
	 */
	static FStageDioramaCameraPlacement Fit(const FStageDioramaTurntableVolume& Volume, float PitchDegrees, float YawDegrees,
		float HorizontalFOVDegrees, float AspectRatio, float FillRatio, float CenterHeight = .5f);

	/** 円柱を近似する外接多角形の頂点数。画面内判定はこの多角形の頂点で行います。 */
	static constexpr int32 RimSamples = 32;
};
