#pragma once

#include "CoreMinimal.h"
#include "ACFCameraNode.h"
#include "Nodes/ACFCameraTargetTracking.h"
#include "ACFCameraNode_LookAt.generated.h"

/** Aim のノードが、要求のどの対象を狙うか。 */
UENUM(BlueprintType)
enum class EACFCameraLookAtSource : uint8
{
	LookAtTarget,
	/** 追従の対象を狙う（対象が1つの簡単な追いかけるカメラでよく使う）。 */
	FollowTarget,
	/**
	 * 要求の Target Group の重み付きの中心を狙う。中心はテレポートの検出をしない（メンバーの追加・削除で飛び、代わりに Damping で
	 * なめらかにする）。
	 */
	TargetGroup,
};

/**
 * Aim: カメラを回して対象の点をまっすぐ見る（Roll なし）。Damping は回転ではなく狙いの点に掛けるので、フレームレートに依存せず、
 * 行き過ぎない。対象を Dead / Soft Zone つきで画面上の位置に置きたいときは、代わりに Rotation Composer を使う。
 */
UCLASS(meta = (DisplayName = "Look At"))
class ACTIONCAMERAFRAMEWORK_API UACFCameraNode_LookAt : public UACFCameraNode
{
	GENERATED_BODY()

public:
	/** どの対象を注視するかを選びます。Look At Target はリクエストの注視対象、Follow Target は追従対象です。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Look At")
	EACFCameraLookAtSource TargetSource = EACFCameraLookAtSource::LookAtTarget;

	/** 対象からの相対的な狙いの点（例: 足ではなく胸の高さ）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Look At")
	FVector TargetOffset = FVector::ZeroVector;

	/** Target Offset の基準です。World はワールド軸、Target Local は対象の回転に合わせた軸です。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Look At")
	EACFCameraOffsetSpace OffsetSpace = EACFCameraOffsetSpace::World;

	/** 狙いの点の時定数（秒。0 = 固い）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Look At", meta = (ClampMin = "0.0", UIMax = "2.0", Units = s))
	float DampingTime = 0.f;

	/** 注視対象の消失、テレポート、移動方向の先読みを調整します。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Look At")
	FACFCameraTargetMotionSettings TargetMotion;

	virtual EACFCameraNodeStage GetStage() const override { return EACFCameraNodeStage::Aim; }
	virtual const UScriptStruct* GetRuntimeStateType() const override { return FACFCameraTargetTrackingState::StaticStruct(); }
	virtual void OnActivated(const FACFCameraNodeContext& Context, FInstancedStruct* RuntimeState) const override { ResetInterpolation(RuntimeState); }
	virtual void ResetInterpolation(FInstancedStruct* RuntimeState) const override;
	virtual void Evaluate(const FACFCameraNodeContext& Context, FACFCameraPose& InOutPose, FInstancedStruct* RuntimeState) const override;
};
