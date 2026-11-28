#pragma once

#include "CoreMinimal.h"
#include "ACFCameraNode.h"
#include "Nodes/ACFCameraTargetTracking.h"
#include "ACFCameraNode_LockOn.generated.h"

/** Lock-On ノードの、要求ごとの実行時の状態。 */
USTRUCT()
struct ACTIONCAMERAFRAMEWORK_API FACFCameraLockOnState
{
	GENERATED_BODY()

	/** プレイヤー（Follow Target）: 失ったとき、テレポートの検出、先読み、ピボットの Damping。 */
	FACFCameraTargetTrackingState Tracking;

	/** なめらかにしたロックの点（対象の切り替えや対象の飛びは、カットせずになめらかに移る）。 */
	FVector LockPoint = FVector::ZeroVector;
	/** 前回のロックの目標の点（ワールド座標）。 */
	FVector PreviousLockGoal = FVector::ZeroVector;
	/** 最後に分かっているロックの目標の点（ワールド座標）。 */
	FVector LastKnownLockGoal = FVector::ZeroVector;
	/** ロックの目標の点があるか。 */
	bool bHasLockGoal = false;
	/** ロックの点の状態が初期化済みか。 */
	bool bLockPointInitialized = false;

	/** 目標の軌道の Yaw（degree）。 */
	float GoalYaw = 0.f;
	/** Damping 後の軌道の Yaw（degree）。 */
	float Yaw = 0.f;
	/** Damping 後の軌道の Pitch（degree）。 */
	float Pitch = 0.f;
	/** Damping 後のアームの長さ（cm）。 */
	float ArmLength = 0.f;
	/** Damping 後の FOV（degree）。 */
	float FieldOfView = 0.f;
	/** 状態が初期化済みか。 */
	bool bInitialized = false;
	/** 次の評価で角度・距離を一気に合わせるか（有効化、プレイヤーのテレポート）。 */
	bool bSnap = true;
};

/**
 * Body（+ 既定の回転）: プレイヤー（Follow Target）とロックした対象（Look At Target）のための Lock-On のカメラ。
 *
 *  - カメラは、プレイヤーのピボットの周りを、対象と反対の側で回る: 軌道の Yaw = プレイヤー → 対象の水平の方向、
 *    軌道の Pitch = BasePitch + 対象の高さの角度 * ElevationPitchScale（範囲に収める）。
 *  - 注視点 Lerp(プレイヤーのピボット, 対象, FocusBias) を FocusScreenPosition に置いて狙うので、プレイヤーと対象の両方が
 *    カメラの前に来る。
 *  - アームの長さ（と任意で FOV）は、プレイヤーと対象の距離（Near / Far Range）で決まる。
 *  - 両方が必ず画面に収まるようにするには Group Framing ノード（Follow + Look At の被写体）を、壁には Collision ノードを足す。
 *
 * 責任: ノードは構図だけを作る。対象を選ぶ・優先する・切り替えるのはゲームプレイ: UACFCameraSubsystem::SetCameraLockOnTarget を
 * 呼ぶ（カメラはその後、新しい対象へなめらかに向きを変える）。Lock-On の開始・終了は普通のカメラの要求のブレンド
 * （探索用のカメラより高い優先度でこのプリセットを要求し、解放するとブレンドで戻る）。
 *
 * 安全: 対象が水平に近すぎる → Yaw を保つ（対象がプレイヤーと重なっても回り続けない）。
 * 対象が破棄された → 最後に分かっているロックの点を保つ（自動でブレンドで戻すには bReleaseWhenLookAtTargetLost を使う）。
 * 対象が全く無い → プレイヤーの後ろ。プレイヤーのテレポート → 一気に合わせる。対象の飛び → なめらかに移る。
 */
UCLASS(meta = (DisplayName = "Lock-On"))
class ACTIONCAMERAFRAMEWORK_API UACFCameraNode_LockOn : public UACFCameraNode
{
	GENERATED_BODY()

public:
	// --- Player ------------------------------------------------------------------------------
	/** プレイヤー（Follow Target）からの相対的な軌道の中心。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Player")
	FVector PivotOffset = FVector(0.f, 0.f, 60.f);

	/** 軸ごとのピボットの Damping（CameraYaw の空間を推奨）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Player")
	FACFCameraPositionDamping PivotDamping = FACFCameraPositionDamping::Uniform(0.1f, EACFCameraDampingSpace::CameraYaw);

	/** ロックオン中のターゲットの消失、テレポート、移動の先読みを設定します。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Player")
	FACFCameraTargetMotionSettings TargetMotion;

	// --- ロックの対象 -------------------------------------------------------------------------
	/** ロックした対象からの相対的なロックの点（ワールド空間。例: 胸の高さ）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Lock Target")
	FVector LockTargetOffset = FVector::ZeroVector;

	/** ロックの点の時定数。対象の切り替えと対象のテレポートは、これでなめらかに移る（0 = すぐ）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Lock Target", meta = (ClampMin = "0.0", UIMax = "2.0", Units = s))
	float LockTargetDampingTime = 0.25f;

	/** プレイヤーと対象の水平の距離がこれより小さいと、軌道の Yaw を保つ（向きが決まらないため）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Lock Target", meta = (ClampMin = "1.0", Units = cm))
	float MinHorizontalDistance = 80.f;

	// --- Orbit -------------------------------------------------------------------------------
	/** アームの後の軌道の空間でのオフセット（Y = 肩の側、Z = 上）。プレイヤーを対象との線から外す。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Orbit")
	FVector ShoulderOffset = FVector(0.f, 50.f, 30.f);

	/** 対象がプレイヤーと同じ高さのときの軌道の Pitch（負 = カメラが上から見下ろす）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Orbit", meta = (ClampMin = "-89.0", ClampMax = "89.0", Units = deg))
	float BasePitch = -12.f;

	/** 対象の高さの角度が軌道をどれだけ傾けるか（1 = 全て、0 = 傾けない。背の高いボスではカメラが下がる）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Orbit", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float ElevationPitchScale = 0.5f;

	/** ロックオン中に許可する最小 Pitch（度）です。負の方向に下げると、より強く見下ろせます。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Orbit", meta = (ClampMin = "-89.0", ClampMax = "89.0", Units = deg))
	float PitchMin = -55.f;

	/** ロックオン中に許可する最大 Pitch（度）です。正の方向に上げると、より強く見上げられます。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Orbit", meta = (ClampMin = "-89.0", ClampMax = "89.0", Units = deg))
	float PitchMax = 30.f;

	/** 回転の Damping の時定数（X = Yaw、Y = Pitch）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Orbit", meta = (ClampMin = "0.0", UIMax = "1.0"))
	FVector2D RotationDamping = FVector2D(0.2f, 0.25f);

	// --- 距離による変化 -------------------------------------------------------------------
	/** Near の値を使う、プレイヤーと対象の距離。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Range", meta = (ClampMin = "0.0", Units = cm))
	float NearRange = 200.f;

	/** Far の値を使う、プレイヤーと対象の距離（その間は線形）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Range", meta = (ClampMin = "0.0", Units = cm))
	float FarRange = 2000.f;

	/** ロック対象が近いときのカメラアームの長さ（cm）です。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Range", meta = (ClampMin = "0.0", Units = cm))
	float NearArmLength = 450.f;

	/** ロック対象が遠いときのカメラアームの長さ（cm）です。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Range", meta = (ClampMin = "0.0", Units = cm))
	float FarArmLength = 350.f;

	/** 距離に合わせて視野角も変えるか（変えなければ入ってくる FOV を保つ）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Range", meta = (InlineEditConditionToggle))
	bool bAdjustFieldOfView = false;

	/** ロック対象が近いときの水平画角（度）です。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Range", meta = (EditCondition = "bAdjustFieldOfView", ClampMin = "5.0", ClampMax = "170.0", Units = deg))
	float NearFieldOfView = 90.f;

	/** ロック対象が遠いときの水平画角（度）です。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Range", meta = (EditCondition = "bAdjustFieldOfView", ClampMin = "5.0", ClampMax = "170.0", Units = deg))
	float FarFieldOfView = 75.f;

	/** アームの長さ・FOV の変化の時定数（距離の変化でカメラが前後に脈打たないように）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Range", meta = (ClampMin = "0.0", UIMax = "2.0", Units = s))
	float RangeDampingTime = 0.5f;

	// --- Aim ---------------------------------------------------------------------------------
	/** 狙いの回転を書くか（Rotation Composer のような Aim のノードが回転を持つときはオフにする）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Aim")
	bool bAimAtFocus = true;

	/** プレイヤーのピボット（0）とロックの点（1）の間の注視点。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Aim", meta = (EditCondition = "bAimAtFocus", ClampMin = "0.0", ClampMax = "1.0"))
	float FocusBias = 0.6f;

	/** 注視点が画面のどこに映るか（(0, 0) = 中央。Screen Composition を参照）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Aim", meta = (EditCondition = "bAimAtFocus", UIMin = "-0.5", UIMax = "0.5"))
	FVector2D FocusScreenPosition = FVector2D(0.f, 0.05f);

	/** プレイヤーと対象の距離に対するアームの長さ・FOV（Damping の前）。 */
	void GetRangeValues(float Range, float IncomingFov, float& OutArmLength, float& OutFov) const;

	virtual EACFCameraNodeStage GetStage() const override { return EACFCameraNodeStage::Body; }
	virtual const UScriptStruct* GetRuntimeStateType() const override { return FACFCameraLockOnState::StaticStruct(); }
	virtual void OnActivated(const FACFCameraNodeContext& Context, FInstancedStruct* RuntimeState) const override { ResetInterpolation(RuntimeState); }
	virtual void ResetInterpolation(FInstancedStruct* RuntimeState) const override;
	virtual void Evaluate(const FACFCameraNodeContext& Context, FACFCameraPose& InOutPose, FInstancedStruct* RuntimeState) const override;
};
