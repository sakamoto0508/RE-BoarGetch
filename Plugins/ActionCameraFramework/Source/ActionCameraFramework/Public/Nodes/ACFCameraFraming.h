#pragma once

#include "CoreMinimal.h"
#include "ACFCameraFraming.generated.h"

/**
 * 対象を画面のどこに映すか。画面の座標は正規化され、解像度・FOV・縦横比に依存しない: (0, 0) が中央、X = +0.5 が右端、Y = +0.5 が上端。
 * ゾーンの大きさは画面に対する割合（1 = 幅・高さ全体）。
 *
 *  - Dead Zone の中   : 補正しない
 *  - Soft Zone の中   : Damping つきで Dead Zone の方へ補正する
 *  - Soft Zone の外   : 許さない（このフレームで強く補正する）
 */
USTRUCT(BlueprintType)
struct ACTIONCAMERAFRAMEWORK_API FACFCameraScreenComposition
{
	GENERATED_BODY()

	/** 画面内で被写体を置く位置です。(0, 0) は画面中央、X が +0.5 で右端、Y が +0.5 で上端です。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Composition", meta = (UIMin = "-0.5", UIMax = "0.5"))
	FVector2D ScreenPosition = FVector2D::ZeroVector;

	/** 被写体が動いても補正しない領域の幅と高さです。1 は画面全体の幅または高さに相当します。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Composition", meta = (ClampMin = "0.0", ClampMax = "2.0"))
	FVector2D DeadZoneSize = FVector2D(0.1f, 0.1f);

	/** 少なくとも Dead Zone 以上でなければならない（そうでなければ自動で広げる）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Composition", meta = (ClampMin = "0.0", ClampMax = "2.0"))
	FVector2D SoftZoneSize = FVector2D(0.8f, 0.8f);
};

/** UE の水平 FOV の透視投影（MaintainXFOV）に合わせたピンホールの投影の補助関数。 */
namespace ACFFraming
{
	/** 視野角の半分の tan（水平・垂直）。 */
	struct FLens
	{
		/** 水平の視野角の半分の tan。 */
		double TanHalfH = 1.0;
		/** 垂直の視野角の半分の tan。 */
		double TanHalfV = 1.0;
	};

	/**
	 * 姿勢の FOV のレンズ。HorizontalFovScale（FACFCameraEvaluationContext）は姿勢の FOV を描画されるものに対応させる: 水平の半分の
	 * tan は tan(FOV / 2) * HorizontalFovScale、垂直のものはそれを視点の縦横比で割ったもの。
	 */
	ACTIONCAMERAFRAMEWORK_API FLens MakeLens(float HorizontalFovDegrees, float AspectRatio, float HorizontalFovScale = 1.f);

	/**
	 * 視点についてレンダラが実際に使うレンズを、Engine 自身の投影のコード（FMinimalViewInfo::CalculateProjectionMatrixGivenView /
	 * ...GivenViewRectangle）から求める: OutHorizontalFovScale = 描画される水平の半分の tan / tan(姿勢の FOV / 2)（全ての FOV で正確:
	 * どのモードも tan を線形に拡大縮小する）、OutAspectRatio = 投影に使う縦横比。InOutViewSettings はカメラの投影の設定（縦横比、制限、
	 * 軸の制限の上書き、切り抜き、中心のずれ、近いクリップ面）を持ち、その FOV は 90 度の基準で上書きする。Viewport は縦横比を制限する
	 * とき（レターボックス）だけ要り、無ければ矩形をそのまま使う。退化した・正投影の視点では false（従来のレンズのまま）。
	 */
	ACTIONCAMERAFRAMEWORK_API bool ComputeRenderedLens(struct FMinimalViewInfo& InOutViewSettings, int32 AspectRatioAxisConstraint, const FIntRect& ViewRect,
		class FViewport* Viewport, float& OutHorizontalFovScale, float& OutAspectRatio);

	/** WorldPoint を投影する。カメラの面の後ろ（または上）にあれば false。 */
	ACTIONCAMERAFRAMEWORK_API bool Project(const FVector& CameraLocation, const FRotator& CameraRotation, const FLens& Lens, const FVector& WorldPoint, FVector2D& OutScreen, double& OutDepth);

	/** Dead / Soft Zone の処理の後の、1つの軸の新しい画面の座標（Alpha = Damping の1歩 0..1）。 */
	ACTIONCAMERAFRAMEWORK_API double ComposeAxis(double Screen, double Desired, double DeadSize, double SoftSize, float Alpha);

	/** Rotation から始めて、WorldPoint を DesiredScreen に置く回転（Roll 0）。繰り返しで求め、数回で収束する。 */
	ACTIONCAMERAFRAMEWORK_API FRotator AimAt(const FRotator& Rotation, const FVector& CameraLocation, const FLens& Lens, const FVector& WorldPoint, const FVector2D& DesiredScreen);
}
