#include "Boar/StateTree/BoarAttackPlayerTask.h"

#include "Boar/BoarBase.h"

#include "StateTreeExecutionContext.h"

EStateTreeRunStatus FStateTreeBoarAttackPlayerTask::EnterState(FStateTreeExecutionContext& Context,
	const FStateTreeTransitionResult& Transition) const
{
	(void)Transition;

	FInstanceDataType& InstanceData = Context.GetInstanceData(*this);
	ABoarBase* Boar = Cast<ABoarBase>(InstanceData.NPC.Get());
	if (!IsValid(Boar) || Boar->IsCaptured())
		return EStateTreeRunStatus::Failed;

	// Global Senseが同フレームで更新した認識結果から攻撃対象を確定する。
	InstanceData.TargetPlayer = Boar->GetPerceivedPlayer();

	// StateTreeから直接このStateへ入っても、追跡側と同じ射程・Cooldown条件を守る。
	if (!Boar->CanStartPlayerAttack())
		return EStateTreeRunStatus::Failed;

	FBoarAttackUtilities::BeginAttack(*Boar, InstanceData.Attack, InstanceData.SavedMovement);
	return EStateTreeRunStatus::Running;
}

EStateTreeRunStatus FStateTreeBoarAttackPlayerTask::Tick(
	FStateTreeExecutionContext& Context, float DeltaTime) const
{
	return TickAttack(Context.GetInstanceData(*this), DeltaTime);
}

EStateTreeRunStatus FStateTreeBoarAttackPlayerTask::TickAttack(
	FInstanceDataType& InstanceData, float DeltaTime) const
{
	ABoarBase* Boar = Cast<ABoarBase>(InstanceData.NPC.Get());
	if (!IsValid(Boar) || Boar->IsCaptured())
	{
		FinishAttack(InstanceData, Boar);
		return EStateTreeRunStatus::Failed;
	}

	if (!InstanceData.Attack.IsActive())
		return EStateTreeRunStatus::Failed;

	// 予兆中は開始時の対象を使い、後退時だけ最新の認識に切り替える。硬直中は旋回しない。
	const EBoarChargeAttackPhase Phase = InstanceData.Attack.GetPhase();
	const APawn* Target = nullptr;
	if (Phase == EBoarChargeAttackPhase::Telegraph)
	{
		Target = InstanceData.TargetPlayer.Get();
		if (!IsValid(Target))
		{
			FinishAttack(InstanceData, Boar);
			return EStateTreeRunStatus::Failed;
		}
	}
	else if (Phase == EBoarChargeAttackPhase::Retreat)
	{
		Target = Boar->GetPerceivedPlayer();
	}

	const FVector Direction = IsValid(Target)
		? (Target->GetActorLocation() - Boar->GetActorLocation()).GetSafeNormal2D() : FVector::ZeroVector;
	const EBoarAttackStep Result = FBoarAttackUtilities::TickAttack(*Boar, InstanceData.Attack,
		InstanceData.SavedMovement, DeltaTime, Direction);

	// 硬直の終了を待たず、突進終了の通知直後から数える。
	if (Result == EBoarAttackStep::RetreatStarted && IsValid(Boar))
		Boar->StartPlayerAttackCooldown();

	return Result == EBoarAttackStep::Completed ? EStateTreeRunStatus::Succeeded : EStateTreeRunStatus::Running;
}

void FStateTreeBoarAttackPlayerTask::ExitState(
	FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	(void)Transition;
	FInstanceDataType& InstanceData = Context.GetInstanceData(*this);
	FinishAttack(InstanceData, Cast<ABoarBase>(InstanceData.NPC.Get()));
}

void FStateTreeBoarAttackPlayerTask::FinishAttack(FInstanceDataType& InstanceData, ABoarBase* Boar) const
{
	// 予兆・突進の中断時だけ補う。後退中や硬直中のExitでCooldownを延長しない。
	if (FBoarAttackUtilities::FinishAttack(Boar, InstanceData.Attack, InstanceData.SavedMovement) && IsValid(Boar))
		Boar->StartPlayerAttackCooldown();
}
