#pragma once

#include "CoreMinimal.h"
#include "Boar/BoarAttackUtilities.h"
#include "Boar/BoarChargeAttackExecutor.h"
#include "StateTreeTaskBase.h"
#include "BoarStateTreeTypes.h"
#include "BoarAttackTask.generated.h"

class ACage;
class APawn;

/** 檻攻撃タスクが外部から受け取る入力データです。 */
USTRUCT()
struct FBoarAttackTaskInstanceData
{
	GENERATED_BODY()

	/** 攻撃を実行するイノシシです。 */
	UPROPERTY(EditAnywhere, Category = "Input")
	TObjectPtr<APawn> NPC;

	/** Global Senseが認識している攻撃対象の檻です。 */
	UPROPERTY(EditAnywhere, Category = "Input")
	TObjectPtr<ACage> TargetCage;

	/** この個体の攻撃進行。StateTreeの入力バインドには公開しません。 */
	FBoarChargeAttackExecutor Attack;

	/** 攻撃中だけ所有する速度と自動回転の控え。 */
	FBoarAttackMovementSnapshot SavedMovement;
};

/** 予兆・直線突進・後退・硬直の順で檻への攻撃を制御するStateTreeタスクです。プレイヤー攻撃（Attack Player）と同じ流れで、後退中も檻の方を向き続けます。 */
USTRUCT(meta=(DisplayName="Attack Cage", Category="Boar"))
struct FStateTreeBoarAttackTask : public FStateTreeTaskCommonBase
{
	GENERATED_BODY()

	/** 攻撃フェーズを毎フレーム進行するようタスクを初期化します。 */
	FStateTreeBoarAttackTask()
	{
		bShouldCallTick = true;
	}

	using FInstanceDataType = FBoarAttackTaskInstanceData;

	/**
	 * インスタンスデータの型を返します。
	 */
	virtual const UStruct* GetInstanceDataType() const override
	{
		return FInstanceDataType::StaticStruct();
	}

	/**
	 * ケージを攻撃するタスク。
	 */
	virtual EStateTreeRunStatus EnterState(FStateTreeExecutionContext& Context,
		const FStateTreeTransitionResult& Transition) const override;

	/** 予兆・突進・後退・硬直を順に更新します。 */
	virtual EStateTreeRunStatus Tick(FStateTreeExecutionContext& Context, float DeltaTime) const override;

	/** 中断時を含めて移動速度を元へ戻します。 */
	virtual void ExitState(FStateTreeExecutionContext& Context,
		const FStateTreeTransitionResult& Transition) const override;

private:
	friend class FBoarCageAttackTest;
	/** 檻の表面に届いた突進だけ、同期通知より先に命中を確定します。 */
	static bool TryHitCage(FInstanceDataType& Data, class ABoarBase& Boar, ACage& Cage);
};
