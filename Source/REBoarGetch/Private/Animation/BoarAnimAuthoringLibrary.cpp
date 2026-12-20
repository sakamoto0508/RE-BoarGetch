#include "Animation/BoarAnimAuthoringLibrary.h"

#include "Animation/AnimSequence.h"
#include "Animation/BlendSpace.h"

#if WITH_EDITOR
#include "AnimGraphNode_Base.h"
#include "Animation/AnimBlueprint.h"
#include "EdGraph/EdGraph.h"
#include "Kismet2/BlueprintEditorUtils.h"
#endif

#if WITH_EDITOR
bool UBoarAnimAuthoringLibrary::ResampleBlendSpace(UBlendSpace* BlendSpace)
{
	if (!BlendSpace)
	{
		return false;
	}
	BlendSpace->Modify();
	BlendSpace->ResampleData();
	BlendSpace->MarkPackageDirty();
	return true;
}

FString UBoarAnimAuthoringLibrary::DescribeBlendWeights(UBlendSpace* BlendSpace, float X)
{
	if (!BlendSpace)
	{
		return TEXT("None");
	}
	TArray<FBlendSampleData> Samples;
	int32 TriangulationIndex = 0;
	BlendSpace->GetSamplesFromBlendInput(FVector(X, 0.0, 0.0), Samples, TriangulationIndex, false);
	TArray<FString> Parts;
	for (const FBlendSampleData& Sample : Samples)
	{
		const FBlendSample& Data = BlendSpace->GetBlendSample(Sample.SampleDataIndex);
		Parts.Add(FString::Printf(TEXT("%s=%.3f"), Data.Animation ? *Data.Animation->GetName() : TEXT("None"), Sample.TotalWeight));
	}
	return FString::Join(Parts, TEXT(", "));
}

UEdGraphNode* UBoarAnimAuthoringLibrary::AddAnimGraphNode(UAnimBlueprint* AnimBlueprint, const FString& GraphName, UClass* NodeClass,
	FVector2D Position)
{
	if (!AnimBlueprint || !NodeClass || !NodeClass->IsChildOf(UAnimGraphNode_Base::StaticClass()))
	{
		return nullptr;
	}
	TArray<UEdGraph*> Graphs;
	AnimBlueprint->GetAllGraphs(Graphs);
	UEdGraph* const* Found = Graphs.FindByPredicate([&GraphName](const UEdGraph* Graph) { return Graph && Graph->GetName() == GraphName; });
	if (!Found)
	{
		return nullptr;
	}
	UEdGraph* Graph = *Found;
	Graph->Modify();
	// FGraphNodeCreator と同じ順序（追加 → GUID → 配置後の初期化 → Pin作成）で作る。
	UEdGraphNode* Node = NewObject<UEdGraphNode>(Graph, NodeClass, NAME_None, RF_Transactional);
	Graph->AddNode(Node, false, false);
	Node->CreateNewGuid();
	Node->PostPlacedNewNode();
	Node->AllocateDefaultPins();
	Node->NodePosX = FMath::RoundToInt(Position.X);
	Node->NodePosY = FMath::RoundToInt(Position.Y);
	FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(AnimBlueprint);
	return Node;
}

bool UBoarAnimAuthoringLibrary::SetAnimNodePinVisible(UEdGraphNode* Node, FName PropertyName, bool bVisible)
{
	UAnimGraphNode_Base* AnimNode = Cast<UAnimGraphNode_Base>(Node);
	if (!AnimNode)
	{
		return false;
	}
	FOptionalPinFromProperty* Pin = AnimNode->ShowPinForProperties.FindByPredicate(
		[PropertyName](const FOptionalPinFromProperty& Candidate) { return Candidate.PropertyName == PropertyName; });
	if (!Pin || !Pin->bCanToggleVisibility)
	{
		return false;
	}
	AnimNode->Modify();
	Pin->bShowPin = bVisible;
	AnimNode->ReconstructNode();
	if (UBlueprint* Blueprint = FBlueprintEditorUtils::FindBlueprintForNode(AnimNode))
	{
		FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(Blueprint);
	}
	return true;
}

namespace BoarAnimAuthoring
{
	/** AnimGraphNode が持つ FAnimNode_* の値（"Node" プロパティ）を探します。 */
	FStructProperty* FindNodeProperty(const UAnimGraphNode_Base* AnimNode)
	{
		return AnimNode ? CastField<FStructProperty>(AnimNode->GetClass()->FindPropertyByName(TEXT("Node"))) : nullptr;
	}
}

bool UBoarAnimAuthoringLibrary::ImportAnimNodeText(UEdGraphNode* Node, const FString& NodeText)
{
	UAnimGraphNode_Base* AnimNode = Cast<UAnimGraphNode_Base>(Node);
	FStructProperty* Property = BoarAnimAuthoring::FindNodeProperty(AnimNode);
	if (!Property)
	{
		return false;
	}
	AnimNode->Modify();
	void* Value = Property->ContainerPtrToValuePtr<void>(AnimNode);
	if (!Property->ImportText_Direct(*NodeText, Value, AnimNode, PPF_None))
	{
		return false;
	}
	AnimNode->ReconstructNode();
	if (UBlueprint* Blueprint = FBlueprintEditorUtils::FindBlueprintForNode(AnimNode))
	{
		FBlueprintEditorUtils::MarkBlueprintAsModified(Blueprint);
	}
	return true;
}

FString UBoarAnimAuthoringLibrary::ExportAnimNodeText(UEdGraphNode* Node)
{
	const UAnimGraphNode_Base* AnimNode = Cast<UAnimGraphNode_Base>(Node);
	const FStructProperty* Property = BoarAnimAuthoring::FindNodeProperty(AnimNode);
	if (!Property)
	{
		return FString();
	}
	FString Text;
	Property->ExportTextItem_Direct(Text, Property->ContainerPtrToValuePtr<void>(AnimNode), nullptr, nullptr, PPF_None);
	return Text;
}

TArray<FString> UBoarAnimAuthoringLibrary::GetAnimGraphNames(UAnimBlueprint* AnimBlueprint)
{
	TArray<FString> Names;
	if (!AnimBlueprint)
	{
		return Names;
	}
	TArray<UEdGraph*> Graphs;
	AnimBlueprint->GetAllGraphs(Graphs);
	for (const UEdGraph* Graph : Graphs)
	{
		if (Graph)
		{
			Names.Add(Graph->GetName());
		}
	}
	return Names;
}

TArray<UEdGraphNode*> UBoarAnimAuthoringLibrary::GetAnimGraphNodes(UAnimBlueprint* AnimBlueprint, const FString& GraphName)
{
	TArray<UEdGraphNode*> Nodes;
	if (!AnimBlueprint)
	{
		return Nodes;
	}
	TArray<UEdGraph*> Graphs;
	AnimBlueprint->GetAllGraphs(Graphs);
	for (const UEdGraph* Graph : Graphs)
	{
		if (Graph && Graph->GetName() == GraphName)
		{
			Nodes.Append(Graph->Nodes);
			break;
		}
	}
	return Nodes;
}

bool UBoarAnimAuthoringLibrary::SetBlendSpaceSampleAnimation(UBlendSpace* BlendSpace, int32 SampleIndex, UAnimSequence* Animation)
{
	if (!BlendSpace || !Animation || !BlendSpace->IsValidBlendSampleIndex(SampleIndex))
	{
		return false;
	}
	BlendSpace->Modify();
	if (!BlendSpace->ReplaceSampleAnimation(SampleIndex, Animation))
	{
		return false;
	}
	BlendSpace->ValidateSampleData();
	BlendSpace->PostEditChange();
	BlendSpace->MarkPackageDirty();
	return true;
}
#endif
