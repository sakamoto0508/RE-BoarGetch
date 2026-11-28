#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "ACFCameraTypes.h"
#include "Engine/EngineTypes.h"
#include "ACFCameraConstraintSolver.h"
#include "ACFCameraNode.generated.h"

struct FInstancedStruct;
class AActor;

/**
 * ノードがいつ動くか。Rig はノードを必ず段ごとに評価する（配列の順番は段の中でだけ意味を持つ）ので、プリセットがうっかり
 * 位置を決める前に向きを決めてしまうことはない:
 *
 *   Body      : カメラの位置（Follow、Orbital Follow、Position Composer、Fixed Pose）
 *   Aim       : カメラの回転（Look At、Rotation Composer）
 *   Framing   : 位置と回転が決まった後の構図: 戦闘の距離・肩越し・FOV（Combat Camera。最初に動く）、次に被写体を画面に収める
 *               （Group Framing）。回転は変えない。
 *   PostBlend : 最終の姿勢の補正。要求のブレンドの後に1回だけ動く（Collision）。
 *               こうして、2つのカメラの間のブレンドが壁を通り抜けないようにする。
 */
UENUM(BlueprintType)
enum class EACFCameraNodeStage : uint8
{
	Body,
	Aim,
	Framing,
	PostBlend,
};

#if !UE_BUILD_SHIPPING
/** ノードが評価中に公開するデバッグの情報（Shipping からは外す）。 */
struct FACFCameraRigDebug
{
	/** 追従の対象の位置があるか。 */
	bool bHasFollowTarget = false;
	/** 追従の対象の位置（ワールド座標）。 */
	FVector FollowTarget = FVector::ZeroVector;
	/** 注視の対象の位置があるか。 */
	bool bHasLookAtTarget = false;
	/** 注視の対象の位置（ワールド座標）。 */
	FVector LookAtTarget = FVector::ZeroVector;
	/** 先読みした対象の位置があるか。 */
	bool bHasPrediction = false;
	/** 先読みした対象の位置（ワールド座標）。 */
	FVector PredictedTarget = FVector::ZeroVector;
	/** 軌道の値があるか。 */
	bool bHasOrbit = false;
	/** 軌道の Yaw（degree）。 */
	float OrbitYaw = 0.f;
	/** 軌道の Pitch（degree）。 */
	float OrbitPitch = 0.f;
	/** 軌道の距離（cm）。 */
	float OrbitDistance = 0.f;
	/** 構図の値があるか。 */
	bool bHasComposition = false;
	/** 対象を置く画面上の位置（正規化した座標）。 */
	FVector2D ScreenPosition = FVector2D::ZeroVector;
	/** Dead Zone の大きさ（正規化した座標）。 */
	FVector2D DeadZone = FVector2D::ZeroVector;
	/** Soft Zone の大きさ（正規化した座標）。 */
	FVector2D SoftZone = FVector2D::ZeroVector;
	/** 対象が実際に映っている画面上の位置（正規化した座標）。 */
	FVector2D TargetOnScreen = FVector2D::ZeroVector;
	// Group Framing: 被写体（xyz = 中心、w = 重み付け後の半径）。大きさは固定（フレームごとに確保しない）。
	static constexpr int32 MaxGroupSubjects = 16;
	/** 記録した被写体の数。 */
	int32 NumGroupSubjects = 0;
	/** 被写体（xyz = 中心、w = 重み付け後の半径）。 */
	FVector4 GroupSubjects[MaxGroupSubjects];
	/** グループの値があるか。 */
	bool bHasGroup = false;
	/** グループの中心（ワールド座標）。 */
	FVector GroupCenter = FVector::ZeroVector;
	/** 収めるために前後へ動いた距離（cm）。 */
	float GroupDolly = 0.f;
	/** 収めるために変えた FOV（degree）。 */
	float GroupFovDelta = 0.f;
	/** 構図の範囲の大きさ（正規化した座標）。 */
	FVector2D GroupFramingSize = FVector2D::ZeroVector;
	/** 戦闘の値があるか。 */
	bool bHasCombat = false;
	/** 戦闘中か。 */
	bool bInCombat = false;
	/** 戦闘のプロファイルの今の強さ（0..1）。 */
	float CombatWeight = 0.f;
	/** アームの長さに掛けた倍率。 */
	float CombatDistanceScale = 1.f;
	/** FOV に足した角度（degree）。 */
	float CombatFovOffset = 0.f;
	/** 敵との距離（cm。敵がいなければ -1）。 */
	float CombatRange = -1.f;
	/** Lock-On の値があるか。 */
	bool bHasLockOn = false;
	/** Lock-On の対象を失ったか。 */
	bool bLockOnTargetLost = false;
	/** ロックしている点（ワールド座標）。 */
	FVector LockOnPoint = FVector::ZeroVector;
	/** カメラが注視している点（ワールド座標）。 */
	FVector LockOnFocus = FVector::ZeroVector;
	/** 対象との距離（cm）。 */
	float LockOnRange = 0.f;
	/** Collision の値があるか。 */
	bool bHasCollision = false;
	/** Collision が当たったか。 */
	bool bCollisionHit = false;
	/** Sweep の開始点（ワールド座標）。 */
	FVector CollisionOrigin = FVector::ZeroVector;
	/** 当たった点（ワールド座標）。 */
	FVector CollisionHit = FVector::ZeroVector;
	/** 当たる前に望んでいたカメラの位置（ワールド座標）。 */
	FVector CollisionDesired = FVector::ZeroVector;
	// Orbital Follow の移動の補助（素の値。Debugger が UI の頻度で整形する）。
	bool bHasAssistance = false;
	/** 移動の補助が有効か。 */
	bool bAssistanceEnabled = false;
	/** 止め元が補助を止めているか。 */
	bool bAssistanceSuppressedBySource = false;
	/** 補助が向ける方向の種類。 */
	EACFCameraRecenterHeading AssistanceHeading = EACFCameraRecenterHeading::TargetFacing;
	/** 補助の状態。 */
	EACFCameraAssistanceState AssistanceState = EACFCameraAssistanceState::Disabled;
	/** 補助が回さない理由。 */
	EACFCameraAssistanceReason AssistanceReason = EACFCameraAssistanceReason::NotEnabled;
	/** 補助の目標の Yaw があるか。 */
	bool bHasAssistanceTargetYaw = false;
	/** 補助の目標の Yaw（degree）。 */
	float AssistanceTargetYaw = 0.f;
	/** 対象の水平の速さ（cm/s）。 */
	float AssistanceMovementSpeed = 0.f;
	/** 止めるものが無くなってからの待ち時間（秒）。 */
	float AssistanceWaitTime = 0.f;
	/** Recenter Delay（秒）。 */
	float AssistanceRecenterDelay = 0.f;
	/** 移動し続けている時間（秒）。 */
	float AssistanceMovementTime = 0.f;
	/** Required Movement Duration（秒）。 */
	float AssistanceRequiredMovementTime = 0.f;
	// 手動の入力の強さ（Sensitivity を掛けた後の deg/s）と、それを超えると補助を止めるしきい値。
	bool bHasAssistanceInput = false;
	/** 手動の入力の強さ（deg/s）。 */
	float AssistanceInputActivity = 0.f;
	/** 補助を止める入力の強さのしきい値（deg/s）。 */
	float AssistanceInputThreshold = 0.f;
};
#endif

/**
 * 画面を握っているカメラの Collision ノードが公開する、位置の固い制約。Director は最後のガード（UACFCameraCollisionGuardModifier）の
 * ためにそれを持ち、ガードは UE のカメラとの Weight のブレンドと Camera Shake の後でそれを適用し直す。
 */
struct FACFCameraCollisionConstraint
{
	/** 制約が有効か。 */
	bool bValid = false;
	/** カメラが近づけるピボット（ワールド座標）。 */
	FVector Pivot = FVector::ZeroVector;
	/** 確認に使う球の半径（cm）。 */
	float ProbeRadius = 0.f;
	/** 確認に使う Collision のチャンネル。 */
	ECollisionChannel Channel = ECC_Camera;
	/** 確認で無視する Actor（その評価の間だけ有効）。 */
	TArray<const AActor*, TInlineAllocator<4>> IgnoredActors;
};

/**
 * 1つの Rig の評価のノードの間で共有する作業用のデータ（フレームをまたいでは保存しない）。
 * Body のノードは自分が回る・追従するピボットを公開し、PostBlend の Collision がそこから Sweep できるようにする。
 */
struct FACFCameraRigScratch
{
	/** カメラが付いている安全な点（対象 + ピボットのオフセット。先読み・Damping なし）。 */
	bool bHasPivot = false;
	/** カメラが付いている安全な点（ワールド座標）。 */
	FVector Pivot = FVector::ZeroVector;

	/** ピボットの持ち主の Actor（Collision ノードが望めば、Collision はこれを無視する）。 */
	const AActor* PivotActor = nullptr;

	/**
	 * Lock-On ノードが公開する、ロックした対象のなめらかにした位置（その Lock Target Offset なし）。
	 * Group Framing は Look At の被写体にこれを使い、対象を切り替えたときに構図がカメラと一緒になめらかに動くようにする。
	 */
	bool bHasLockOnTarget = false;
	/** ロックした対象のなめらかにした位置（ワールド座標）。 */
	FVector LockOnTargetLocation = FVector::ZeroVector;

	/**
	 * Group Framing が（その Weight の規則の後で）収めた被写体と、その構図の範囲。Constraint Solver（Collision ノード）のために公開する:
	 * カメラが動かされた後（Deoccluder、Collision）にそれらを確かめ直す。
	 */
	bool bHasFramingSubjects = false;
	/** Group Framing が収めた被写体。 */
	FACFCameraFramingSubjects FramingSubjects;
	/** Group Framing の構図の範囲の大きさ（正規化した座標）。 */
	FVector2D FramingSize = FVector2D(1.0, 1.0);

	/** Collision ノードの Constraint Solver が埋める。 */
	bool bHasSolverReport = false;
	/** Constraint Solver の報告。 */
	FACFCameraSolverReport SolverReport;

	/** Collision ノード（PostBlend）が埋める。 */
	FACFCameraCollisionConstraint Constraint;

#if !UE_BUILD_SHIPPING
	/** ノードが公開したデバッグの情報。 */
	FACFCameraRigDebug Debug;
#endif
};

/** Rig の評価中に全てのノードへ渡す入力（パイプラインの3段目）。 */
struct ACTIONCAMERAFRAMEWORK_API FACFCameraNodeContext
{
	FACFCameraNodeContext(const FACFCameraEvaluationContext& InEvaluation, const FACFCameraRequestParams& InRequest)
		: Evaluation(InEvaluation), Request(InRequest)
	{
	}

	/** このフレームの評価の状況。 */
	const FACFCameraEvaluationContext& Evaluation;
	/** 評価している要求のパラメータ。 */
	const FACFCameraRequestParams& Request;

	/** Body / Aim のノードが書き、同じ Rig の評価の後のノードが読む。 */
	mutable FACFCameraRigScratch Scratch;

	/**
	 * この Rig が画面を握っている要求のものか（有効な要求。ブレンドイン中も）。ブレンドの出ていくカメラと、ブレンドアウト中の解放された
	 * 要求では false: それらは評価され続けるが、カメラの補助はそれらを回さない。Director が設定する。
	 */
	bool bInControl = true;

	float GetDeltaTime() const { return Evaluation.DeltaTime; }
};

/**
 * カメラの Rig の、組み合わせられる1つの手順（Follow、LookAt、Damping、Collision など）。
 *
 * ノードは UACFCameraPreset の Instanced のサブオブジェクトなので、そのプリセットを使う全てのプレイヤーと全ての要求で共有される。
 * ノードは実行時に自分のメンバーに書き込んではいけない。フレームごとに変わるもの（前回の Damping 後の位置、タイマーなど）は、
 * GetRuntimeStateType() が宣言する実行時の状態の構造体に置く。Rig のインスタンスは要求ごとにそのコピーを1つ確保するので、
 * ローカルプレイヤーが状態を共有することはない。
 *
 * ノードは段ごとに（GetStage）、段の中では配列の順に動き、それぞれが前のノードが作った姿勢を詰める。最初のノードは上流の UE の
 * カメラの姿勢を受け取る。ノードは DeltaTime <= 0 のときに状態を進めてはいけない（フレームのガードの約束）。
 */
UCLASS(Abstract, EditInlineNew, DefaultToInstanced, DontCollapseCategories, BlueprintType)
class ACTIONCAMERAFRAMEWORK_API UACFCameraNode : public UObject
{
	GENERATED_BODY()

public:
	/** このノードを評価するかどうかです。オフにすると設定を保持したまま効果を比較できます。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Node")
	bool bEnabled = true;

	virtual EACFCameraNodeStage GetStage() const { return EACFCameraNodeStage::Body; }

	/** 段の中での順番（小さいほうが先。同じなら配列の順）。ノードが自分の段で最初に動く必要があるときに使う。 */
	virtual int32 GetStageOrder() const { return 0; }

	/**
	 * 要求ごとの実行時の状態の構造体の型。ノードが状態を持たなければ null。
	 * 要求を作るときに1回だけ確保し、フレームごとには確保しない。
	 */
	virtual const UScriptStruct* GetRuntimeStateType() const { return nullptr; }

	/** それを持つ要求が有効なカメラになったときに呼ばれる（再び有効になった後も）。 */
	virtual void OnActivated(const FACFCameraNodeContext& Context, FInstancedStruct* RuntimeState) const {}

	/** テレポート・強いカット: 補間の履歴を捨て、次の評価で一気に合わせる。 */
	virtual void ResetInterpolation(FInstancedStruct* RuntimeState) const {}

	/** InOutPose を詰める。GetRuntimeStateType() が null を返すとき、RuntimeState は null。 */
	virtual void Evaluate(const FACFCameraNodeContext& Context, FACFCameraPose& InOutPose, FInstancedStruct* RuntimeState) const {}
};
