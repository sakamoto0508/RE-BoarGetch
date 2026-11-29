#pragma once

#include "CoreMinimal.h"
#include "StructUtils/InstancedStruct.h"
#include "ACFCameraTypes.h"
#include "ACFCameraRigInstance.generated.h"

class UACFCameraNode;
class UACFCameraPreset;
struct FACFCameraNodeContext;

/**
 * UACFCameraPreset の実行時の相方: カメラの要求ごとに1つ。
 *
 * プリセットとそのノードを変わらず共有できるように、ノードごとの変わる状態（Damping の履歴、軌道の角度など）を持つ。状態の
 * バッファは Initialize() で1回だけ確保し、フレームごとの Evaluate() は確保しない。
 *
 * ノードは段ごとに動く: Body -> Aim（Evaluate）、PostBlend（EvaluatePostBlend。Director がブレンド後の最終の姿勢に対して1回呼ぶ）。
 * 段の中では配列の順を保つ。
 */
USTRUCT()
struct ACTIONCAMERAFRAMEWORK_API FACFCameraRigInstance
{
	GENERATED_BODY()

	void Initialize(const UACFCameraPreset* InPreset);
	bool IsInitialized() const { return Preset != nullptr; }
	const UACFCameraPreset* GetPreset() const { return Preset; }

	/** 要求が有効なカメラになるたびに呼ばれる。 */
	void Activate(const FACFCameraNodeContext& Context);

	/** Body + Aim の段。InOutPose は初期値（上流の UE の姿勢）として入り、Rig の出力として出る。 */
	void Evaluate(const FACFCameraNodeContext& Context, FACFCameraPose& InOutPose);

	/** ブレンド後の最終の姿勢に対する PostBlend の段。プリセットにそのノードが無ければ false を返す。 */
	bool EvaluatePostBlend(const FACFCameraNodeContext& Context, FACFCameraPose& InOutPose);

	bool HasPostBlendNodes() const { return PostBlendCount > 0; }

	/** テレポート・強いカット: 全てのノードが補間の履歴を捨てる。 */
	void ResetInterpolation();

	/**
	 * 実行時の調整: 次の評価から、何も初期化し直したり有効にし直したりせずに NewPreset で評価する。NewPreset のノードの並びが同じ
	 * （数と実行時の状態の型が同じ。例: 今のプリセットのコピー）なら、ノードの状態はノードの枠ごとに保つ: Damping の履歴、軌道の角度、
	 * Lock-On、Collision の距離はそのまま続く。並びが違えば false を返す（一致しない枠は新しい状態になる）。
	 */
	bool RebindPreset(const UACFCameraPreset* NewPreset);

	/** 有効な全てのノードを、その実行時の状態とともに巡る（例: 実行時の命令を渡すため）。 */
	void ForEachNode(TFunctionRef<void(const UACFCameraNode& Node, FInstancedStruct* State)> Visitor);

	/** GetStageOrder() はこれを超えると収める（段が常に先に来る）。 */
	static constexpr int32 MaxStageOrder = 400000;

	/** ノードの評価の順: 段、次に GetStageOrder()。安定した並べ替えで、同点は配列の順を保つ。null = 0。 */
	static int64 GetEvaluationSortKey(const UACFCameraNode* Node);

private:
	/** NodeStates と順番を、プリセットの今のノードの一覧に合わせる。編集の後でだけ確保する。 */
	void SyncStatesWithPreset();
	void RunNodes(const FACFCameraNodeContext& Context, FACFCameraPose& InOutPose, int32 Begin, int32 End);

	/** 評価しているプリセット（共有され、変わらない）。 */
	UPROPERTY()
	TObjectPtr<const UACFCameraPreset> Preset = nullptr;

	/** Preset->Nodes と並ぶ、ノードごとの実行時の状態。状態を持たないノードの要素は空。 */
	UPROPERTY()
	TArray<FInstancedStruct> NodeStates;

	/** 段で（安定して）並べたノードの位置。[0, PreBlendCount) = Body + Aim、残り = PostBlend。 */
	TArray<int32> Order;
	/** Order の順のノード（プリセットの編集を検出するため）。寿命は延ばさない。 */
	TArray<TWeakObjectPtr<const UACFCameraNode>> OrderedNodes;
	/** Body + Aim のノードの数。 */
	int32 PreBlendCount = 0;
	/** PostBlend のノードの数。 */
	int32 PostBlendCount = 0;
};
