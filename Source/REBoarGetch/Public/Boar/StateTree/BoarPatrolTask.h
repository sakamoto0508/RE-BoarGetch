#pragma once

#include "CoreMinimal.h"
#include "StateTreeTaskBase.h"
#include "BoarStateTreeTypes.h"
#include "BoarPatrolTask.generated.h"

/** イノシシが次に向かう巡回地点をNavMesh上から選ぶStateTreeタスクです。 */
USTRUCT(meta=(DisplayName="Boar Patrol", Category="Boar"))
struct FStateTreeBoarPatrolTask : public FStateTreeTaskCommonBase
{
	GENERATED_BODY()

	using FInstanceDataType = FBoarStateTreeInstanceData;

	/** 現在地を中心に、NavMesh上の徘徊地点を探す半径（cm）。 */
	UPROPERTY(EditAnywhere, Category = "Boar|Patrol", meta = (ClampMin = "0.0", Units = "cm"))
	float PatrolRadius = 1000.0f;

	/** ボアのカプセル半径に加え、檻の当たり判定の外周から確保する水平距離（cm）。 */
	UPROPERTY(EditAnywhere, Category = "Boar|Patrol", meta = (ClampMin = "0.0", Units = "cm"))
	float CageClearanceCm = 50.0f;

	/** 檻の近くで徘徊地点の再抽選が続く場合に、1回のState開始で試す候補数の上限。 */
	UPROPERTY(EditAnywhere, Category = "Boar|Patrol", meta = (ClampMin = "1"))
	int32 MaxPatrolLocationAttempts = 8;

	/** このタスクが使用する共有インスタンスデータ型を返します。 */
	virtual const UStruct* GetInstanceDataType() const override
	{
		return FInstanceDataType::StaticStruct();
	}

	/** NavMesh上から到達可能な徘徊地点をランダムに選択するタスクです。 */
	virtual EStateTreeRunStatus EnterState(FStateTreeExecutionContext& Context,
		const FStateTreeTransitionResult& Transition) const override;
};
