#pragma once

#include "CoreMinimal.h"
#include "Boar/BoarAttackUtilities.h"
#include "Boar/BoarChargeAttackExecutor.h"
#include "StateTreeTaskBase.h"
#include "BoarAttackPlayerTask.generated.h"

class ABoarBase;
class APawn;

/** プレイヤー攻撃タスクが外部から受け取る入力データと進行状態です。 */
USTRUCT()
struct FBoarAttackPlayerTaskInstanceData
{
	GENERATED_BODY()

	/** 攻撃を実行するイノシシです。StateTreeのContextから自動で設定されます。 */
	UPROPERTY(EditAnywhere, Category = "Context")
	TObjectPtr<APawn> NPC;

	/** 攻撃開始時にGlobal Senseの認識結果から取得したプレイヤーです。 */
	UPROPERTY()
	TObjectPtr<APawn> TargetPlayer;

	/** この個体の攻撃進行。StateTreeの入力バインドには公開しません。 */
	FBoarChargeAttackExecutor Attack;

	/** 攻撃中だけ所有する速度と自動回転の控え。 */
	FBoarAttackMovementSnapshot SavedMovement;
};

/** 予兆・直線突進・後退・硬直の順でプレイヤーへの攻撃を制御するStateTreeタスクです。 */
USTRUCT(meta=(DisplayName="Attack Player", Category="Boar"))
struct FStateTreeBoarAttackPlayerTask : public FStateTreeTaskCommonBase
{
	GENERATED_BODY()

	/** 攻撃フェーズを毎フレーム進行するようタスクを初期化します。 */
	FStateTreeBoarAttackPlayerTask()
	{
		bShouldCallTick = true;
	}

	using FInstanceDataType = FBoarAttackPlayerTaskInstanceData;

	/** インスタンスデータの型を返します。 */
	virtual const UStruct* GetInstanceDataType() const override
	{
		return FInstanceDataType::StaticStruct();
	}

	/** 移動を止めて攻撃予兆を開始します。 */
	virtual EStateTreeRunStatus EnterState(FStateTreeExecutionContext& Context,
		const FStateTreeTransitionResult& Transition) const override;

	/** 予兆・突進・後退・硬直を順に更新します。 */
	virtual EStateTreeRunStatus Tick(FStateTreeExecutionContext& Context, float DeltaTime) const override;

	/** 捕獲・Stage停止などの中断時を含めて移動速度と接触記録を元へ戻します。 */
	virtual void ExitState(FStateTreeExecutionContext& Context,
		const FStateTreeTransitionResult& Transition) const override;

private:
	friend class FBoarGameplayRegressionTest;
	/** 最新の認識結果で後退方向を決め、終了または中断時にCooldownを管理します。 */
	EStateTreeRunStatus TickAttack(FInstanceDataType& InstanceData, float DeltaTime) const;
	void FinishAttack(FInstanceDataType& InstanceData, ABoarBase* Boar) const;
};
