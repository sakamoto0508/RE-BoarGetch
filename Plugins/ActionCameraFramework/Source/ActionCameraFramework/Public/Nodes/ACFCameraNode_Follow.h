#pragma once

#include "CoreMinimal.h"
#include "ACFCameraNode.h"
#include "Nodes/ACFCameraTargetTracking.h"
#include "ACFCameraNode_Follow.generated.h"

/**
 * Body: カメラを要求の FollowTarget + オフセットへ動かす（任意で軸ごとに Damping）。位置だけで、回転は Aim のノード（LookAt、
 * Rotation Composer）か上流のカメラに任せる。FollowTarget が無ければ何もしない。プレイヤーが操作するカメラには Orbital Follow、
 * 画面空間の構図には Position Composer を使う。有効にする Body の位置のノードは1つだけにする。
 */
UCLASS(meta = (DisplayName = "Follow"))
class ACTIONCAMERAFRAMEWORK_API UACFCameraNode_Follow : public UACFCameraNode
{
	GENERATED_BODY()

public:
	/** 追従対象からカメラまでのオフセット（cm）です。基準軸は Offset Space で選びます。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Follow")
	FVector Offset = FVector(-300.f, 0.f, 150.f);

	/** オフセットの基準です。Target Local は対象の回転に追従し、World はワールド軸に固定します。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Follow")
	EACFCameraOffsetSpace OffsetSpace = EACFCameraOffsetSpace::TargetLocal;

	/** 軸ごとの時定数。一定速度の対象は、各軸で Velocity * Time だけ遅れて追われる。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Follow")
	FACFCameraPositionDamping Damping;

	/** 対象を失ったとき、テレポートの検出、先読み（カメラは予測した位置を先回りする）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Follow")
	FACFCameraTargetMotionSettings TargetMotion;

	virtual EACFCameraNodeStage GetStage() const override { return EACFCameraNodeStage::Body; }
	virtual const UScriptStruct* GetRuntimeStateType() const override { return FACFCameraTargetTrackingState::StaticStruct(); }
	virtual void OnActivated(const FACFCameraNodeContext& Context, FInstancedStruct* RuntimeState) const override { ResetInterpolation(RuntimeState); }
	virtual void ResetInterpolation(FInstancedStruct* RuntimeState) const override;
	virtual void Evaluate(const FACFCameraNodeContext& Context, FACFCameraPose& InOutPose, FInstancedStruct* RuntimeState) const override;
};
