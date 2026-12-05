#pragma once

#include "CoreMinimal.h"

class UCurveFloat;

/** GameOverのダウンカメラの進み具合（どちらも0〜1）です。 */
struct FGameOverCameraSample
{
	/** 後退の進み具合。SpringArmの長さ・FOV・Yawの回り込みに使います。 */
	float Retreat = 0.f;
	/** 持ち上げの進み具合。Pitch・SocketOffset・注視点への寄せに使います。 */
	float Rise = 0.f;
};

/**
 * GameOver演出の見た目のカーブと向きの計算です。WorldもActorも持ちません。
 * 経過時間と調整値を受け取って値を返すだけで、Mesh・Widget・カメラへの適用はGameOver演出のDirectorが行います。
 */
struct REBOARGETCH_API FGameOverPresentationCurves
{
	/** ガジェットの発光が最大になるまでの時間（秒）。 */
	static constexpr float GlowRiseTime = .07f;

	//-------------------------------------------------
	// ガジェットの電源が落ちる発光
	//-------------------------------------------------

	/** 発光が消えきったか（元のOverlayへ戻す頃合い）です。 */
	static bool IsGadgetGlowFinished(float Age, float Decay);

	/** 短く立ち上がってから減衰し、後半は明滅する発光量（0〜1）です。 */
	static float GetGadgetGlowAmount(float Age, float Decay);

	//-------------------------------------------------
	// 画面効果
	//-------------------------------------------------

	/** HUDの不透明度です（1→0）。 */
	static float GetHUDOpacity(float Age, float Duration);

	/** 赤いフラッシュの不透明度です（2乗カーブで素早く消える）。 */
	static float GetFlashAlpha(float Peak, float Age, float Duration);

	/** 警告表示の濃さです（Ease In-Outで0→1）。 */
	static float GetWarningAlpha(float Age, float FadeIn);

	/** デジタルノイズの強さです（直線で0へ。時間を過ぎたら0）。 */
	static float GetNoiseAmount(float Intensity, float Age, float Duration);

	/** 画面の暗転のBlend Weightです（Ease In-Outで0→1）。 */
	static float GetDarkenWeight(float Age, float FadeIn);

	//-------------------------------------------------
	// 周囲のBoarの跳ね返り
	//-------------------------------------------------

	/**
	 * 跳ね返す水平方向です。プレイヤーから離れる向きで、重なっていればプレイヤーの後ろへ。
	 * カメラとプレイヤーの間にいるBoarは、ダウンの見え方を遮らないよう横へ逃がします。
	 * @param ToCamera プレイヤーからカメラへの水平方向（カメラが無ければ零）。
	 */
	static FVector GetKnockbackDirection(const FVector& PlayerLocation, const FVector& BoarLocation, const FVector& PlayerForward,
		const FVector& ToCamera);

	/** 水平に押し出しながら小さく跳ねる位置です。Progressは跳ね返りの進み具合（0〜1）。 */
	static FVector GetKnockbackLocation(const FVector& Start, const FVector& Offset, float Hop, float Progress);

	//-------------------------------------------------
	// ダウンカメラ
	//-------------------------------------------------

	/** 後退と持ち上げの進み具合です。後退はCurveがあればCurve、無ければEase Outで進めます。 */
	static FGameOverCameraSample SampleCamera(float Age, float Duration, float RiseDuration, const UCurveFloat* Curve,
		float EaseExponent);

	/** 演出開始時のControl Rotationから、見下ろしへ持ち上げつつわずかに回り込んだ向きです。 */
	static FRotator GetCameraRotation(const FRotator& Start, float EndPitch, float YawDrift, const FGameOverCameraSample& Sample);
};
