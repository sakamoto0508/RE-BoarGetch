#include "ACFCameraRigInstance.h"
#include "ACFCameraNode.h"
#include "ACFCameraPreset.h"
#include "Algo/StableSort.h"
#include "ACFCameraProfiler.h"
#include "ACFCameraHealth.h"

namespace ACFRigHealth
{
	/**
	 * ノードが有効な姿勢を無効にした。無効な成分を捨て（ノードより前の姿勢を保つ: 成分ごとに「ノードの出力を拒否する」）、位置・回転が
	 * 無効だったらノードの補間の状態をリセットする（その Damping の履歴に無効な値が残っているかもしれず、リセットしないと戻らない）。
	 */
	static void RejectInvalidNodeOutput(const UACFCameraNode& Node, FInstancedStruct* State, const FACFCameraPose& Before, FACFCameraPose& InOutPose)
	{
		const bool bLocation = !ACFCameraValidation::IsFinite(InOutPose.Location);
		const bool bRotation = !ACFCameraValidation::IsFinite(InOutPose.Rotation);
		const bool bFov = !ACFCameraValidation::IsValidFov(InOutPose.FieldOfView);
		if (bLocation)
		{
			InOutPose.Location = Before.Location;
		}
		if (bRotation)
		{
			InOutPose.Rotation = Before.Rotation;
		}
		if (bFov)
		{
			InOutPose.FieldOfView = Before.FieldOfView;
		}
		if (bLocation || bRotation)
		{
			Node.ResetInterpolation(State);
		}
		const TCHAR* Parameter = bLocation ? (bRotation ? TEXT("location + rotation") : TEXT("location")) : (bRotation ? TEXT("rotation") : TEXT("field of view"));
		FACFCameraHealth::ReportActive(EACFCameraHealthIssue::InvalidNodeOutput, Node.GetClass()->GetFName(), Parameter,
			(bLocation || bRotation) ? TEXT("node output dropped for the invalid components, node interpolation reset") : TEXT("node field of view dropped"));
	}
}

void FACFCameraRigInstance::Initialize(const UACFCameraPreset* InPreset)
{
	Preset = InPreset;
	NodeStates.Reset();
	Order.Reset();
	OrderedNodes.Reset();
	SyncStatesWithPreset();
}

void FACFCameraRigInstance::SyncStatesWithPreset()
{
	if (!Preset)
	{
		NodeStates.Reset();
		Order.Reset();
		OrderedNodes.Reset();
		PreBlendCount = PostBlendCount = 0;
		return;
	}

	// ふつうはポインタの比較だけ。要求が生きている間にプリセットが編集されたとき（例: PIE での調整）だけ確保し直すので、ノードが
	// 違う型の状態を見ることはない。
	const TArray<TObjectPtr<UACFCameraNode>>& Nodes = Preset->Nodes;
	bool bOrderDirty = NodeStates.Num() != Nodes.Num() || OrderedNodes.Num() != Nodes.Num();
	if (NodeStates.Num() != Nodes.Num())
	{
		NodeStates.SetNum(Nodes.Num());
	}
	for (int32 Index = 0; Index < Nodes.Num(); ++Index)
	{
		const UACFCameraNode* Node = Nodes[Index];
		const UScriptStruct* Wanted = Node ? Node->GetRuntimeStateType() : nullptr;
		FInstancedStruct& State = NodeStates[Index];
		if (State.GetScriptStruct() != Wanted)
		{
			if (Wanted)
			{
				State.InitializeAs(Wanted);
			}
			else
			{
				State.Reset();
			}
			bOrderDirty = true;
		}
		if (!bOrderDirty && Order.IsValidIndex(Index) && OrderedNodes[Index].Get() != Nodes[Order[Index]])
		{
			bOrderDirty = true;
		}
	}
	if (!bOrderDirty)
	{
		return;
	}

	Order.Reset(Nodes.Num());
	for (int32 Index = 0; Index < Nodes.Num(); ++Index)
	{
		Order.Add(Index);
	}
	auto StageOf = [&Nodes](int32 Index) -> int64
	{
		return GetEvaluationSortKey(Nodes[Index]);
	};
	Algo::StableSortBy(Order, StageOf);
	OrderedNodes.Reset(Nodes.Num());
	PreBlendCount = 0;
	for (const int32 Index : Order)
	{
		OrderedNodes.Add(Nodes[Index].Get());
		if (!Nodes[Index] || Nodes[Index]->GetStage() != EACFCameraNodeStage::PostBlend)
		{
			++PreBlendCount;
		}
	}
	PostBlendCount = Order.Num() - PreBlendCount;
}

void FACFCameraRigInstance::RunNodes(const FACFCameraNodeContext& Context, FACFCameraPose& InOutPose, int32 Begin, int32 End)
{
	const TArray<TObjectPtr<UACFCameraNode>>& Nodes = Preset->Nodes;
#if ACF_WITH_PROFILER
	// 全てのノードを、ノードを動かす唯一のループであるここで計る。そのため新しいノードのクラスには計測のコードが要らない。
	FACFCameraProfiler* const Profiler = FACFCameraProfiler::GetActive();
#endif
	// 有効な姿勢を無効にしたノードだけを責める（無効な入力の姿勢は Director が扱う）。
	bool bPoseValid = ACFCameraValidation::IsValidPose(InOutPose);
	for (int32 Position = Begin; Position < End; ++Position)
	{
		const int32 Index = Order[Position];
		const UACFCameraNode* Node = Nodes[Index];
		if (Node && Node->bEnabled)
		{
			FInstancedStruct& State = NodeStates[Index];
			// Unreal Insights: ノードのクラスごとにイベントを1つ（CPU のトレースのチャンネルがオンの間だけ出す）。
			TRACE_CPUPROFILER_EVENT_SCOPE_TEXT(Node->GetClass()->GetFName());
#if ACF_WITH_PROFILER
			const uint64 Start = Profiler ? FPlatformTime::Cycles64() : 0;
#endif
			const FACFCameraPose Before = InOutPose;
			Node->Evaluate(Context, InOutPose, State.IsValid() ? &State : nullptr);
			if (bPoseValid && !ACFCameraValidation::IsValidPose(InOutPose))
			{
				ACFRigHealth::RejectInvalidNodeOutput(*Node, State.IsValid() ? &State : nullptr, Before, InOutPose);
			}
			else if (!bPoseValid)
			{
				bPoseValid = ACFCameraValidation::IsValidPose(InOutPose); // ノードは無効な入力から有効な姿勢を作ることがある
			}
#if ACF_WITH_PROFILER
			if (Profiler)
			{
				Profiler->AddNode(Node->GetClass()->GetFName(), static_cast<uint8>(Node->GetStage()), FPlatformTime::Cycles64() - Start);
			}
#endif
		}
	}
}

void FACFCameraRigInstance::Activate(const FACFCameraNodeContext& Context)
{
	SyncStatesWithPreset();
	if (!Preset)
	{
		return;
	}
	for (int32 Index = 0; Index < Preset->Nodes.Num(); ++Index)
	{
		const UACFCameraNode* Node = Preset->Nodes[Index];
		if (Node && Node->bEnabled)
		{
			FInstancedStruct& State = NodeStates[Index];
			Node->OnActivated(Context, State.IsValid() ? &State : nullptr);
		}
	}
}

void FACFCameraRigInstance::Evaluate(const FACFCameraNodeContext& Context, FACFCameraPose& InOutPose)
{
	SyncStatesWithPreset();
	if (Preset)
	{
		RunNodes(Context, InOutPose, 0, PreBlendCount);
	}
}

bool FACFCameraRigInstance::EvaluatePostBlend(const FACFCameraNodeContext& Context, FACFCameraPose& InOutPose)
{
	SyncStatesWithPreset();
	if (!Preset || PostBlendCount == 0)
	{
		return false;
	}
	RunNodes(Context, InOutPose, PreBlendCount, Order.Num());
	return true;
}

void FACFCameraRigInstance::ResetInterpolation()
{
	ForEachNode([](const UACFCameraNode& Node, FInstancedStruct* State) { Node.ResetInterpolation(State); });
}

bool FACFCameraRigInstance::RebindPreset(const UACFCameraPreset* NewPreset)
{
	bool bSameLayout = NewPreset != nullptr && Preset != nullptr && NewPreset->Nodes.Num() == NodeStates.Num();
	for (int32 Index = 0; bSameLayout && Index < NewPreset->Nodes.Num(); ++Index)
	{
		const UACFCameraNode* Node = NewPreset->Nodes[Index];
		bSameLayout = NodeStates[Index].GetScriptStruct() == (Node ? Node->GetRuntimeStateType() : nullptr);
	}
	Preset = NewPreset;
	SyncStatesWithPreset(); // 並びは同じ: 評価の順番だけ作り直し（ノードのポインタが変わった）、状態は保つ
	return bSameLayout;
}

int64 FACFCameraRigInstance::GetEvaluationSortKey(const UACFCameraNode* Node)
{
	return Node ? static_cast<int64>(Node->GetStage()) * 1000000 + FMath::Clamp(Node->GetStageOrder(), -MaxStageOrder, MaxStageOrder) : 0;
}

void FACFCameraRigInstance::ForEachNode(TFunctionRef<void(const UACFCameraNode& Node, FInstancedStruct* State)> Visitor)
{
	SyncStatesWithPreset();
	if (!Preset)
	{
		return;
	}
	for (int32 Index = 0; Index < Preset->Nodes.Num(); ++Index)
	{
		if (const UACFCameraNode* Node = Preset->Nodes[Index]; Node && Node->bEnabled)
		{
			FInstancedStruct& State = NodeStates[Index];
			Visitor(*Node, State.IsValid() ? &State : nullptr);
		}
	}
}
