#pragma once

#include "CoreMinimal.h"
#include "ACFCameraNode.h"
#include "ACFCameraNode_Combat.generated.h"

/** Combat Camera ノードの、要求ごとの実行時の状態（Damping した出力）。 */
USTRUCT()
struct ACTIONCAMERAFRAMEWORK_API FACFCameraCombatNodeState
{
	GENERATED_BODY()

	/** 敵との距離による Near / Far の割合（0 = Near、1 = Far）。 */
	float RangeAlpha = 1.f;
	/** Damping 後のアームの長さの倍率。 */
	float DistanceScale = 1.f;
	/** Damping 後の FOV のオフセット（degree）。 */
	float FovOffset = 0.f;
	/** Damping 後の肩越しのオフセット（カメラ空間、cm）。 */
	FVector Shoulder = FVector::ZeroVector;
	/** 敵との距離（cm）。 */
	float Range = 0.f;
	/** 距離の規則に使う敵がいるか。 */
	bool bHasEnemy = false;
	/** 状態が初期化済みか。 */
	bool bInitialized = false;
};

/**
 * Framing（Framing の段で最初に、Group Framing より前に動く）: Body / Aim が作ったカメラ（普通の戦闘なら Orbital Follow、Lock-On の
 * 戦闘なら Lock-On）の上に、戦闘の構図を作る。
 *
 *  - Rig のピボットの周りのアームの長さ x DistanceScale（プレイヤーと敵の距離、Near / Far から）
 *  - FOV + FieldOfViewOffset
 *  - カメラ空間での肩越しのオフセット
 * 全て戦闘の Weight（戦闘の外は 0、戦闘中は Intensity）を掛け、Damping する（Enter / Exit の時間）。
 *
 * 戦闘の状態はゲームプレイから来る（UACFCameraSubsystem::SetCombatState）。このノードはプレイヤーが戦っているかを決めない。
 * その後の Group Framing はやはり被写体を画面に保ち、エフェクトは上に重なり、Collision・Constraint Solver は最終の姿勢に対して後で動く。
 */
UCLASS(meta = (DisplayName = "Combat Camera"))
class ACTIONCAMERAFRAMEWORK_API UACFCameraNode_Combat : public UACFCameraNode
{
	GENERATED_BODY()

public:
	/** 戦闘の状態が上書きしない限り使う（FACFCameraCombatState::bOverrideProfile）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Combat")
	FACFCameraCombatProfile Profile;

	/** 戦闘に入る・強さが上がるときの時定数。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Combat", meta = (ClampMin = "0.0", Units = s))
	float EnterTime = 0.35f;

	/** 戦闘から出るときの時定数。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Combat", meta = (ClampMin = "0.0", Units = s))
	float ExitTime = 0.8f;

	/** 敵との距離の割合の時定数（敵が出入りしてもカメラが脈打たない）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Combat", meta = (ClampMin = "0.0", Units = s))
	float RangeDampingTime = 0.5f;

	virtual EACFCameraNodeStage GetStage() const override { return EACFCameraNodeStage::Framing; }
	virtual int32 GetStageOrder() const override { return -100; }
	virtual const UScriptStruct* GetRuntimeStateType() const override { return FACFCameraCombatNodeState::StaticStruct(); }
	virtual void OnActivated(const FACFCameraNodeContext& Context, FInstancedStruct* RuntimeState) const override { ResetInterpolation(RuntimeState); }
	virtual void ResetInterpolation(FInstancedStruct* RuntimeState) const override;
	virtual void Evaluate(const FACFCameraNodeContext& Context, FACFCameraPose& InOutPose, FInstancedStruct* RuntimeState) const override;
};
