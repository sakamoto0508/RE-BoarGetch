#pragma once

#include "CoreMinimal.h"
#include "ACFCameraNode.h"
#include "Nodes/ACFCameraFraming.h"
#include "Nodes/ACFCameraNode_LookAt.h"
#include "Nodes/ACFCameraTargetTracking.h"
#include "ACFCameraNode_Composers.generated.h"

/** Rotation Composer の実行時の状態: 入ってくる回転に対する補正。 */
USTRUCT()
struct ACTIONCAMERAFRAMEWORK_API FACFCameraRotationComposerState
{
	GENERATED_BODY()

	/** 対象の追跡の状態。 */
	FACFCameraTargetTrackingState Tracking;
	/** Body の段・上流のカメラから来る回転に足す Yaw / Pitch（degree）。 */
	FVector2D Correction = FVector2D::ZeroVector;
	/** 状態が初期化済みか。 */
	bool bInitialized = false;
};

/**
 * Aim: カメラを回して、対象を画面上の位置に保つ（Dead / Soft Zone、Damping）。
 *
 * 責任の分担: Rotation Composer は回転だけを変える。カメラの位置は Body の段（Orbital Follow、Follow、Fixed Pose）か UE のカメラから
 * 来る。その状態は入ってくる回転の上の補正なので、Orbital Follow と使うと、プレイヤーの軌道の入力はすぐにカメラを回し、構図の補正
 * だけが Damping される（2つがぶつからない）。構図は毎フレーム正規化した画面の空間で計算するので、FOV と縦横比の変化に耐える。
 */
UCLASS(meta = (DisplayName = "Rotation Composer"))
class ACTIONCAMERAFRAMEWORK_API UACFCameraNode_RotationComposer : public UACFCameraNode
{
	GENERATED_BODY()

public:
	/** 画面上の構図に収める注視対象の取得元です。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Rotation Composer")
	EACFCameraLookAtSource TargetSource = EACFCameraLookAtSource::LookAtTarget;

	/** 対象から構図の基準点までのオフセット（cm）です。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Rotation Composer")
	FVector TargetOffset = FVector::ZeroVector;

	/** Target Offset をワールド軸と対象のローカル軸のどちらで指定するかを選びます。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Rotation Composer")
	EACFCameraOffsetSpace OffsetSpace = EACFCameraOffsetSpace::World;

	/** 画面内の目標位置と、対象がそこから動いたときに補正を始める範囲です。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Rotation Composer")
	FACFCameraScreenComposition Composition;

	/** 対象を Dead Zone へ戻す時定数（X = 横、Y = 縦）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Rotation Composer", meta = (ClampMin = "0.0", UIMax = "2.0"))
	FVector2D Damping = FVector2D(0.3f, 0.3f);

	/** ここで先読みすると、カメラは対象が向かう先を狙う。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Rotation Composer")
	FACFCameraTargetMotionSettings TargetMotion;

	virtual EACFCameraNodeStage GetStage() const override { return EACFCameraNodeStage::Aim; }
	virtual const UScriptStruct* GetRuntimeStateType() const override { return FACFCameraRotationComposerState::StaticStruct(); }
	virtual void OnActivated(const FACFCameraNodeContext& Context, FInstancedStruct* RuntimeState) const override { ResetInterpolation(RuntimeState); }
	virtual void ResetInterpolation(FInstancedStruct* RuntimeState) const override;
	virtual void Evaluate(const FACFCameraNodeContext& Context, FACFCameraPose& InOutPose, FInstancedStruct* RuntimeState) const override;
};

/** Position Composer の実行時の状態。 */
USTRUCT()
struct ACTIONCAMERAFRAMEWORK_API FACFCameraPositionComposerState
{
	GENERATED_BODY()

	/** 対象の追跡の状態。 */
	FACFCameraTargetTrackingState Tracking;
	/** Damping 後のカメラの位置（ワールド座標）。 */
	FVector CameraLocation = FVector::ZeroVector;
	/** 状態が初期化済みか。 */
	bool bInitialized = false;
};

/**
 * Body: カメラを視点の平面で動かし、視線の方向に CameraDistance を保って、追従の対象を画面上の位置に保つ（2.5D・横スクロール・
 * 見下ろしの構図）。
 *
 * 責任の分担: Position Composer はカメラの位置を持ち（Follow / Orbital Follow の代わりで、それらの上の層ではない）、回さない。構図に
 * 使う回転は入ってくるもの（Fixed Pose か UE のカメラ）。同じ対象を狙い直す Aim のノードと組み合わせない。プリセットの検証がそれを
 * 警告する。
 */
UCLASS(meta = (DisplayName = "Position Composer"))
class ACTIONCAMERAFRAMEWORK_API UACFCameraNode_PositionComposer : public UACFCameraNode
{
	GENERATED_BODY()

public:
	/** 対象から構図の基準点までのオフセット（cm）です。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Position Composer")
	FVector TargetOffset = FVector::ZeroVector;

	/** Target Offset をワールド軸と対象のローカル軸のどちらで指定するかを選びます。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Position Composer")
	EACFCameraOffsetSpace OffsetSpace = EACFCameraOffsetSpace::World;

	/** カメラから対象までの目標距離（cm）です。大きいほど引きの画になります。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Position Composer", meta = (ClampMin = "1.0", Units = cm))
	float CameraDistance = 800.f;

	/** 画面内の目標位置と、対象がそこから動いたときに補正を始める範囲です。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Position Composer")
	FACFCameraScreenComposition Composition;

	/** 時定数: X = 距離（奥行き）、Y = 画面の横、Z = 画面の縦の補正。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Position Composer", meta = (ClampMin = "0.0", UIMax = "2.0"))
	FVector Damping = FVector(0.3f, 0.3f, 0.3f);

	/** ここで先読みすると、動いている対象の前に空間が多く残る。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Position Composer")
	FACFCameraTargetMotionSettings TargetMotion;

	virtual EACFCameraNodeStage GetStage() const override { return EACFCameraNodeStage::Body; }
	virtual const UScriptStruct* GetRuntimeStateType() const override { return FACFCameraPositionComposerState::StaticStruct(); }
	virtual void OnActivated(const FACFCameraNodeContext& Context, FInstancedStruct* RuntimeState) const override { ResetInterpolation(RuntimeState); }
	virtual void ResetInterpolation(FInstancedStruct* RuntimeState) const override;
	virtual void Evaluate(const FACFCameraNodeContext& Context, FACFCameraPose& InOutPose, FInstancedStruct* RuntimeState) const override;
};
