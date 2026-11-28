#pragma once

#include "CoreMinimal.h"
#include "ACFCameraTypes.h"
#include "UObject/ObjectKey.h"
#include "ACFCameraTargetGroup.generated.h"

/** 要求の Follow / Look At の対象から取る追加の被写体（グループの設定は要らない）。 */
USTRUCT(BlueprintType)
struct ACTIONCAMERAFRAMEWORK_API FACFCameraFramingSubjectSettings
{
	GENERATED_BODY()

	/** この対象をグループ構図の計算に含めるかどうかです。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Subject")
	bool bInclude = false;

	/** 解決した対象からのワールド空間でのオフセット。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Subject", meta = (EditCondition = "bInclude"))
	FVector Offset = FVector::ZeroVector;

	/** この対象がグループの中心と収める範囲に与える重みです。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Subject", meta = (EditCondition = "bInclude", ClampMin = "0.0", UIMax = "4.0"))
	float Weight = 1.f;

	/** 画面内に収める対象の半径（cm）です。大きいほど対象の周囲に余白を取ります。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Subject", meta = (EditCondition = "bInclude", ClampMin = "0.0", Units = cm))
	float Radius = 60.f;
};

/** 画面に保つ、解決した球1つ。 */
struct FACFCameraFramingSubject
{
	/** 球の中心（ワールド座標）。 */
	FVector Location = FVector::ZeroVector;
	/** 球の半径（cm）。 */
	float Radius = 0.f;
	/** 重要度。 */
	float Weight = 0.f;
	/** 持ち主の Actor（自分の見通しのトレースでは無視する）。null でもよい。 */
	const AActor* Actor = nullptr;
	/**
	 * アドレスの再利用をまたいで残る Actor の識別情報（オブジェクトのインデックス + シリアル番号）。生きている Actor を解決したところで
	 * SetActor で設定する。Constraint Solver は、設定されていればこれで、無ければ Actor のアドレス（識別だけ）で照合する。
	 */
	FObjectKey ActorKey;
	/** プレイヤー（Follow Target）: Constraint Solver で見えることの優先度が一番高い。 */
	bool bIsPlayer = false;

	/** InActor は生きている Actor（または null）でなければならない。 */
	void SetActor(const AActor* InActor)
	{
		Actor = InActor;
		ActorKey = InActor ? FObjectKey(InActor) : FObjectKey();
	}
};

/** スタックのバッファ: 16 個までの被写体ならヒープに触れない（それより多くてもよいが、そのときは確保する）。 */
using FACFCameraFramingSubjects = TArray<FACFCameraFramingSubject, TInlineAllocator<16>>;

namespace ACFTargetGroup
{
	/**
	 * Group の生きている重み付きの（Weight > 0）メンバーと、任意の Follow / Look At の被写体を Out に解決する。破棄されたメンバーは
	 * 飛ばす（Director もそれをグループから外す）。LookAtLocationOverride は Look At の対象の位置を置き換える（Lock-On ノードの
	 * なめらかにした点）。
	 */
	ACTIONCAMERAFRAMEWORK_API void GatherSubjects(const FACFCameraRequestParams& Request, bool bIncludeGroup,
		const FACFCameraFramingSubjectSettings& FollowSubject, const FACFCameraFramingSubjectSettings& LookAtSubject, FACFCameraFramingSubjects& Out,
		const FVector* LookAtLocationOverride = nullptr);

	/** 被写体の位置の重み付きの平均。被写体が無ければ false。 */
	ACTIONCAMERAFRAMEWORK_API bool ComputeCenter(const FACFCameraFramingSubjects& Subjects, FVector& OutCenter, float& OutMaxWeight);

	/** 要求の対象グループの重み付きの中心（狙いの元「Target Group」）。生きているメンバーが無ければ false。 */
	ACTIONCAMERAFRAMEWORK_API bool ComputeGroupCenter(const FACFCameraTargetGroup& Group, FVector& OutCenter);
}
