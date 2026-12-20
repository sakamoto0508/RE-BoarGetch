#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "BoarAnimAuthoringLibrary.generated.h"

class UAnimBlueprint;
class UBlendSpace;
class UEdGraphNode;

// Editor専用：BlendSpace と Animation Blueprint の AnimGraph をPythonから組み直すための関数です。ゲーム実行時には含まれません。
// Pythonでサンプル（位置・アニメーション）を差し替えただけでは、実行時に使う区間データが古いまま残るため、
// 差し替えの後にResampleBlendSpaceで作り直し、DescribeBlendWeightsで重みを確かめます。
/** EditorでBlendSpaceのサンプルやAnimGraphのNodeを組み直す。 */
UCLASS()
class REBOARGETCH_API UBoarAnimAuthoringLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
#if WITH_EDITOR
	/** サンプル配列から実行時の区間データを作り直します（UBlendSpace::ResampleData）。保存は呼び出し側で行います。 */
	UFUNCTION(BlueprintCallable, Category = "REBoarGetch|Editor|Animation")
	static bool ResampleBlendSpace(UBlendSpace* BlendSpace);

	/** 入力X（1D）で混ざるサンプルを「アニメーション名=重み」の形で返します。確認用です。 */
	UFUNCTION(BlueprintCallable, Category = "REBoarGetch|Editor|Animation")
	static FString DescribeBlendWeights(UBlendSpace* BlendSpace, float X);

	/**
	 * Animation Blueprint の名前で指定したGraph（AnimGraph・State の中など）へ、AnimGraphのNodeを1つ追加します。
	 * Pythonの BlueprintGraphEditor では AnimGraph のNodeを作れないため用意しています。接続・Compile・保存は呼び出し側で行います。
	 * @return 追加したNode。Graphが見つからない・Classが不正なら nullptr。
	 */
	UFUNCTION(BlueprintCallable, Category = "REBoarGetch|Editor|Animation")
	static UEdGraphNode* AddAnimGraphNode(UAnimBlueprint* AnimBlueprint, const FString& GraphName, UClass* NodeClass, FVector2D Position);

	/**
	 * AnimGraphのNodeのプロパティをPinとして表示する／しないを切り替え、Nodeを作り直します（Pinの接続は作り直しても残ります）。
	 * @return 指定のプロパティがPinにできるものならtrue。
	 */
	UFUNCTION(BlueprintCallable, Category = "REBoarGetch|Editor|Animation")
	static bool SetAnimNodePinVisible(UEdGraphNode* Node, FName PropertyName, bool bVisible);

	/** AnimGraphのNodeの設定（FAnimNode_* の値）を、UE の Text 形式（export_text と同じ）で上書きしてNodeを作り直します。 */
	UFUNCTION(BlueprintCallable, Category = "REBoarGetch|Editor|Animation")
	static bool ImportAnimNodeText(UEdGraphNode* Node, const FString& NodeText);

	/** AnimGraphのNodeの設定（FAnimNode_* の値）を Text 形式で返します。 */
	UFUNCTION(BlueprintCallable, Category = "REBoarGetch|Editor|Animation")
	static FString ExportAnimNodeText(UEdGraphNode* Node);

	/** Animation Blueprint の全Graph（State Machine・State・Transition の中も含む）の名前を返します。 */
	UFUNCTION(BlueprintCallable, Category = "REBoarGetch|Editor|Animation")
	static TArray<FString> GetAnimGraphNames(UAnimBlueprint* AnimBlueprint);

	/** 名前で指定したGraph（State の中など）のNodeを返します。見つからなければ空です。 */
	UFUNCTION(BlueprintCallable, Category = "REBoarGetch|Editor|Animation")
	static TArray<UEdGraphNode*> GetAnimGraphNodes(UAnimBlueprint* AnimBlueprint, const FString& GraphName);

	/**
	 * BlendSpace のサンプル（SampleIndex 番目）のアニメーションを差し替えます。位置・再生倍率はそのままです。
	 * Python から sample_data を書き換えても保存されないため用意しています。保存は呼び出し側で行います。
	 */
	UFUNCTION(BlueprintCallable, Category = "REBoarGetch|Editor|Animation")
	static bool SetBlendSpaceSampleAnimation(UBlendSpace* BlendSpace, int32 SampleIndex, UAnimSequence* Animation);
#endif
};
