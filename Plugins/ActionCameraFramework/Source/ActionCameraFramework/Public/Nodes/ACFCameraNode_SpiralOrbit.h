#pragma once

#include "CoreMinimal.h"
#include "ACFCameraNode.h"
#include "ACFCameraNode_SpiralOrbit.generated.h"

class UCurveFloat;

/** 軌道がどこから始まるか（螺旋の角度 0。注視点から見て）。 */
UENUM(BlueprintType)
enum class EACFCameraSpiralStart : uint8
{
	/** プレイヤーの視点の後ろ: Control Rotation の Yaw（ゲームプレイのカメラの側）。既定。 */
	ControlRotation,
	/** 注視点から見て、追従の対象（攻撃側・プレイヤー）が立っている側。 */
	FollowTarget,
	/** ワールドの Yaw が Start Angle Offset。 */
	World,
};

/** 螺旋の評価した点1つ（ゲームのデバッグの描画や、収まるかの確認にも使う）。 */
USTRUCT(BlueprintType)
struct ACTIONCAMERAFRAMEWORK_API FACFCameraSpiralSample
{
	GENERATED_BODY()

	/** 軌道の進み具合 0..1（時間 / Duration。範囲に収める）。 */
	UPROPERTY(BlueprintReadOnly, Category = "Spiral Orbit") float Progress = 0.f;
	/** 開始から進んだ角度（degree。0..Rotation Degrees）。 */
	UPROPERTY(BlueprintReadOnly, Category = "Spiral Orbit") float AngleTravelled = 0.f;
	/** 注視点から見たカメラのワールドの Yaw。 */
	UPROPERTY(BlueprintReadOnly, Category = "Spiral Orbit") float Yaw = 0.f;
	UPROPERTY(BlueprintReadOnly, Category = "Spiral Orbit") float Radius = 0.f;
	/** 注視点からのカメラの高さ。 */
	UPROPERTY(BlueprintReadOnly, Category = "Spiral Orbit") float Height = 0.f;
	UPROPERTY(BlueprintReadOnly, Category = "Spiral Orbit") FVector Location = FVector::ZeroVector;
	UPROPERTY(BlueprintReadOnly, Category = "Spiral Orbit") FVector LookAt = FVector::ZeroVector;
};

/** Spiral Orbit の実行時の状態（要求ごと）。 */
USTRUCT()
struct ACTIONCAMERAFRAMEWORK_API FACFCameraSpiralOrbitState
{
	GENERATED_BODY()

	/** 軌道を始めたか。 */
	bool bStarted = false;
	/** 軌道を始めてからの秒数。 */
	float Elapsed = 0.f;
	/** 開始時の Yaw（degree）。 */
	float StartYaw = 0.f;
	/** Damping 後の注視点（ワールド座標）。 */
	FVector Focus = FVector::ZeroVector;
	/** 注視の対象。寿命は延ばさない。 */
	TWeakObjectPtr<const AActor> FocusActor;
	/** 最後に評価した点（Duration の後はこれを保つ）。 */
	FACFCameraSpiralSample Last;
};

/**
 * Body + 狙い: カメラは注視点の周りを回り（その場で回るのではなく、位置がその周りの円の上を進む）、上がりながら注視点を見続ける。
 * 1回の評価 = 連続した螺旋の1点:
 *
 *   Angle(t)  = Start + Direction * RotationDegrees * AngleCurve(t / Duration)
 *   Radius(t) = Lerp(RadiusStart, RadiusEnd, RadiusCurve(t / Duration))
 *   Height(t) = Lerp(HeightStart, HeightEnd, HeightCurve(t / Duration))
 *   Location  = Focus + (cos Angle * Radius, sin Angle * Radius, Height),  Rotation = Focus + Look At Offset を見る、Roll 0
 *
 * 時間は要求のカメラの時間（ゲームと一緒に Pause し、要求が有効になったときに始まる）。Duration の後は、要求が終わるまで最後の点を
 * 保つ。注視点は Look At Target（無ければ Follow Target）+ Focus Offset: 被写体が消えるかもしれないときは軽い代理の Actor を渡す
 * （失った対象は最後の注視点を保つ）。注視点を Rig のピボットとして公開するので、理想の円が塞がれていると、Collision ノードは
 * カメラを壁の中ではなく被写体の方へ引き寄せる。
 */
UCLASS(meta = (DisplayName = "Spiral Orbit"))
class ACTIONCAMERAFRAMEWORK_API UACFCameraNode_SpiralOrbit : public UACFCameraNode
{
	GENERATED_BODY()

public:
	/** 注視の対象の位置に足すオフセット（ワールド空間）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Focus")
	FVector FocusOffset = FVector::ZeroVector;

	/** 注視の対象が動いたときの注視点の Damping（0 = 固い）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Focus", meta = (ClampMin = "0.0", UIMax = "1.0", Units = s))
	float FocusDampingTime = 0.12f;

	/** 公転を開始する水平角の基準です。Control Rotation は操作方向、Follow Target は中心から見た追従対象の方向、World は固定のワールド角です。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Orbit")
	EACFCameraSpiralStart StartMode = EACFCameraSpiralStart::ControlRotation;

	/** 開始の Yaw に足す角度（degree）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Orbit", meta = (Units = deg))
	float StartAngleOffset = 0.f;

	/** 螺旋全体で公転する角度（度）です。360で1周、180で半周です。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Orbit", meta = (ClampMin = "0.0", UIMax = "720.0", Units = deg))
	float RotationDegrees = 360.f;

	/** +1 = 上から見て反時計回り、-1 = 時計回り。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Orbit", meta = (ClampMin = "-1", ClampMax = "1"))
	int32 Direction = 1;

	/** 螺旋の開始から終了までの秒数です。同じ回転角で短くすると速く回ります。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Orbit", meta = (ClampMin = "0.05", UIMax = "5.0", Units = s))
	float Duration = 1.6f;

	/** 公転開始時の中心からの水平距離（cm）です。大きいほど引きの画から始まります。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Path", meta = (ClampMin = "10.0", Units = cm))
	float RadiusStart = 300.f;

	/** 公転終了時の中心からの水平距離（cm）です。開始値より大きくすると公転しながら引きます。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Path", meta = (ClampMin = "10.0", Units = cm))
	float RadiusEnd = 340.f;

	/** 開始時の注視点からのカメラの高さ（負 = 被写体より少し下でもよい）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Path", meta = (Units = cm))
	float HeightStart = 10.f;

	/** 公転終了時の中心からの高さ（cm）です。開始値より大きくすると公転しながら上昇します。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Path", meta = (Units = cm))
	float HeightEnd = 260.f;

	/** 正規化した時間に対する角度の進み具合（0..1 -> 0..1）。空ならイーズインアウト（Angle Ease Exponent）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Curves")
	TObjectPtr<UCurveFloat> AngleCurve = nullptr;

	/** Angle Curve が空のときの、組み込みの角度のイーズインアウトの指数（1 = 一定の速さ）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Curves", meta = (ClampMin = "1.0", UIMax = "4.0"))
	float AngleEaseExponent = 1.6f;

	/** 正規化した時間に対する高さの進み具合（0..1 -> 0..1）。空なら Smooth Step。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Curves")
	TObjectPtr<UCurveFloat> HeightCurve = nullptr;

	/** 正規化した時間に対する半径の進み具合（0..1 -> 0..1）。空なら線形。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Curves")
	TObjectPtr<UCurveFloat> RadiusCurve = nullptr;

	/** カメラは Focus + これを見る（例: 被写体の中心より少し上）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Focus")
	FVector LookAtOffset = FVector::ZeroVector;

	/** オンにすると公転中の画角に下の Field Of View を使います。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Lens", meta = (InlineEditConditionToggle))
	bool bOverrideFieldOfView = true;

	/** 公転中の水平画角（度）です。大きいほど広い範囲が映ります。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Lens", meta = (EditCondition = "bOverrideFieldOfView", UIMin = "5.0", UIMax = "170", ClampMin = "0.001", ClampMax = "360.0", Units = deg))
	float FieldOfView = 70.f;

	virtual EACFCameraNodeStage GetStage() const override { return EACFCameraNodeStage::Body; }
	virtual const UScriptStruct* GetRuntimeStateType() const override { return FACFCameraSpiralOrbitState::StaticStruct(); }
	virtual void OnActivated(const FACFCameraNodeContext& Context, FInstancedStruct* RuntimeState) const override;
	virtual void ResetInterpolation(FInstancedStruct* RuntimeState) const override;
	virtual void Evaluate(const FACFCameraNodeContext& Context, FACFCameraPose& InOutPose, FInstancedStruct* RuntimeState) const override;

	/** 指定した注視点と開始の Yaw に対する、Time 秒の螺旋の点（純粋な関数。デバッグの描画と収まるかの確認用）。 */
	UFUNCTION(BlueprintPure, Category = "Action Camera|Spiral Orbit")
	FACFCameraSpiralSample SampleSpiral(const FVector& Focus, float StartYaw, float Time) const;
};
