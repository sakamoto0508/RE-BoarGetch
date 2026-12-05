#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "BoarAnimAuthoringLibrary.generated.h"

class UBlendSpace;

// Editor専用：BlendSpaceをPythonから組み直すための関数です。ゲーム実行時には含まれません。
// Pythonでサンプル（位置・アニメーション）を差し替えただけでは、実行時に使う区間データが古いまま残るため、
// 差し替えの後にResampleBlendSpaceで作り直し、DescribeBlendWeightsで重みを確かめます。
/** EditorでBlendSpaceのサンプルを組み直す。 */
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
#endif
};
