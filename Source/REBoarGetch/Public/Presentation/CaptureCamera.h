#pragma once

#include "CoreMinimal.h"
#include "Nodes/ACFCameraNode_SpiralOrbit.h"

/**
 * 捕獲演出のカメラの計算（注視点・Orbitの開始角・Orbitの事前確認の判定・FOV Punch In）です。WorldもActorも持ちません。
 * Boarの大きさ・Playerの向き・Sweepの結果は捕獲演出Componentが集めて渡し、FOVの適用はFCaptureCameraPunchInが行います。
 */
struct REBOARGETCH_API FCaptureCamera
{
	/** FOV Punch Inで視界を狭める際の視野角の下限（度）。 */
	static constexpr float MinFieldOfView = 5.f;
	/** FOV Punch Inの結果を制限する視野角の上限（度）。 */
	static constexpr float MaxFieldOfView = 170.f;

	/** Orbitの事前確認で軌道上を調べる最少の点数。 */
	static constexpr int32 MinOrbitProbeSamples = 4;

	/** 足元(0)〜頭頂(1)のうちHeightRatioの高さにある、Boundsの中心の真上・真下の点です。 */
	static FVector GetFocusFromBounds(const FVector& Origin, const FVector& BoxExtent, float HeightRatio);

	/** 複数の注視点の中心です（空ならゼロ）。 */
	static FVector GetGroupCenter(TConstArrayView<FVector> Points);

	/**
	 * UACFCameraNode_SpiralOrbitの開始角と同じ規則で、Orbitを始めるYawを求めます（デバッグ表示と事前確認を実際の軌道と一致させるため）。
	 * @param StartAngleOffset 開始Yawへの加算値（度）。開始基準が求まらない場合はこの値を返します。
	 * @param ControlYaw Control RotationのYaw（度）。Player Controllerが無ければ未設定です。
	 * @param PawnLocation PlayerのPawnのワールド座標（cm）。Pawnが無ければnullptrです。
	 * @param Focus Orbitの中心となるワールド座標（cm）。
	 */
	static float GetOrbitStartYaw(EACFCameraSpiralStart StartMode, float StartAngleOffset,
		TOptional<float> ControlYaw, const FVector* PawnLocation, const FVector& Focus);

	/** 事前確認で調べる点の数です（設定値が少なすぎても最少の点数は調べます）。 */
	static int32 GetProbeSampleCount(int32 ConfiguredSamples);

	/** 事前確認のI番目の点の時刻です（軌道を等分した各区間の中央）。 */
	static float GetProbeSampleTime(int32 Index, int32 SampleCount, float OrbitDuration);

	/** 注視点からカメラ位置へのSweepが、必要な余白より手前で当たったら塞がっている点です。 */
	static bool IsProbeBlocked(bool bHit, float HitDistance, float CameraDistance, float MinClearanceRatio);

	/** 塞がった点の割合が上限以下ならOrbitを再生します。 */
	static bool IsOrbitFeasible(int32 BlockedCount, int32 SampleCount, float MaxBlockedFraction);

	/** ACFが無いときのFOV Punch In：Sinカーブで一度狭めてから元の視野角へ戻します。 */
	static float GetPunchInFieldOfView(float OriginalFOV, float ZoomAmount, float Age, float Duration);
};

/** Orbit中に実際に描画されたカメラ位置を、注視点基準の円柱座標で測った記録です（ログ・デバッグ用）。 */
struct REBOARGETCH_API FCaptureOrbitMeasure
{
	/** 注視点の周りを移動した角度の合計（度）。Yawは巻き戻して累積します。 */
	float Degrees = 0.f;
	/** 注視点からの高さの最小値（cm）。初回の計測までfloatの最大値を保持する。 */
	float MinHeight = TNumericLimits<float>::Max();
	/** 注視点からの高さの最大値（cm）。初回の計測までfloatの最小値を保持する。 */
	float MaxHeight = TNumericLimits<float>::Lowest();

	/** 測り直します。 */
	void Reset();

	/** 注視点からカメラ位置への差を1回分記録します。 */
	void AddCameraOffset(const FVector& Offset);

	/** 測っていなければ0の、高さの最小・最大です（終了ログ用）。 */
	float GetMinHeightOrZero() const { return bHasSample ? MinHeight : 0.f; }
	float GetMaxHeightOrZero() const { return bHasSample ? MaxHeight : 0.f; }

private:
	/** 前のサンプルのYaw（度）。±180度をまたいでも最短角を積算するために保持する。 */
	float PrevYaw = 0.f;
	/** 最初のサンプルを基準として記録済みか。初回は角度を積算しない。 */
	bool bHasSample = false;
};

class UCameraComponent;

/** ACF Camera Effectを使えないときのFOV Punch In。カメラの寿命は延長しません。 */
class FCaptureCameraPunchIn
{
public:
	/** 共有演出開始時に、カメラが有効なら復元用にFOVを控えます。 */
	void Begin(UCameraComponent* InCamera);
	/** 経過実時間と長さ（秒）から視野角（度）を更新します。Pause解除後は同じカメラで再開します。 */
	void Update(float ZoomAmount, float RealAge, float Duration);
	/** 最後に設定したFOVが残っているときだけ復元します。繰り返し呼べます。 */
	void Restore();

private:
	/** FOVを変更するカメラの弱参照。 */
	TWeakObjectPtr<UCameraComponent> Camera;
	/** 演出開始時のFOV（度）。 */
	float OriginalFOV = 0.f;
	/** 最後に適用したFOV（度）。 */
	float AppliedFOV = 0.f;
	/** この共有演出が現在FOVを所有しているか。 */
	bool bOwnCamera = false;
};
