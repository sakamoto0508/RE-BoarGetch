#include "Boar/StateTree/BoarAttackTask.h"

#include "Boar/BoarBase.h"
#include "Cage/Cage.h"

#include "StateTreeExecutionContext.h"

namespace BoarAttackCage
{
	/** 檻への水平方向。檻が無効なら零ベクトルを返す。 */
	FVector GetDirectionToCage(const ABoarBase* Boar, const ACage* Cage)
	{
		if (!IsValid(Cage) || Cage->GetIsCageDestroyed())
			return FVector::ZeroVector;

		return (Cage->GetActorLocation() - Boar->GetActorLocation()).GetSafeNormal2D();
	}
}

EStateTreeRunStatus FStateTreeBoarAttackTask::EnterState(FStateTreeExecutionContext& Context,
	const FStateTreeTransitionResult& Transition) const
{
	(void)Transition;

	FInstanceDataType& InstanceData = Context.GetInstanceData(*this);
	ABoarBase* Boar = Cast<ABoarBase>(InstanceData.NPC.Get());
	ACage* Cage = InstanceData.TargetCage.Get();

	if (!IsValid(Cage) || Cage->GetIsCageDestroyed())
		return EStateTreeRunStatus::Failed;

	if (!IsValid(Boar) || Boar->IsCaptured())
		return EStateTreeRunStatus::Failed;

	FBoarAttackUtilities::BeginAttack(*Boar, InstanceData.Attack, InstanceData.SavedMovement);
	return EStateTreeRunStatus::Running;
}

EStateTreeRunStatus FStateTreeBoarAttackTask::Tick(
	FStateTreeExecutionContext& Context, float DeltaTime) const
{
	FInstanceDataType& Data = Context.GetInstanceData(*this);
	ABoarBase* Boar = Cast<ABoarBase>(Data.NPC.Get());
	ACage* Cage = Data.TargetCage.Get();
	if (!IsValid(Boar) || Boar->IsCaptured() || !Data.Attack.IsActive())
	{
		FBoarAttackUtilities::FinishAttack(Boar, Data.Attack, Data.SavedMovement);
		return EStateTreeRunStatus::Failed;
	}

	const FVector ToCage = BoarAttackCage::GetDirectionToCage(Boar, Cage);
	const bool bLost = ToCage.IsNearlyZero();
	const EBoarChargeAttackPhase Phase = Data.Attack.GetPhase();
	// プレイヤーと違い、檻方向を決められない予兆は取りやめる。突進中なら後退する。
	if (Phase == EBoarChargeAttackPhase::Telegraph && bLost)
	{
		FBoarAttackUtilities::FinishAttack(Boar, Data.Attack, Data.SavedMovement);
		return EStateTreeRunStatus::Failed;
	}

	bool bHit = false;
	if (Phase == EBoarChargeAttackPhase::Charge && !bLost)
	{
		// HP通知・破壊によるStateTree停止後に古いInstanceDataへ書き戻さない。
		const auto Ref = Context.GetInstanceDataStructRef(*this);
		bHit = TryHitCage(Data, *Boar, *Cage);
		if (bHit)
		{
			if (Ref.GetPtr() != &Data || !Data.Attack.IsActive())
				return EStateTreeRunStatus::Failed;
			if (!IsValid(Boar) || Boar->IsCaptured())
			{
				FBoarAttackUtilities::FinishAttack(Boar, Data.Attack, Data.SavedMovement);
				return EStateTreeRunStatus::Failed;
			}
		}
	}

	// 硬直中も檻を視野に残すため、方向を渡し続ける。
	const EBoarAttackStep Result = FBoarAttackUtilities::TickAttack(*Boar, Data.Attack, Data.SavedMovement,
		DeltaTime, ToCage, bLost || bHit);
	return Result == EBoarAttackStep::Completed ? EStateTreeRunStatus::Succeeded : EStateTreeRunStatus::Running;
}

bool FStateTreeBoarAttackTask::TryHitCage(FInstanceDataType& Data, ABoarBase& Boar, ACage& Cage)
{
	// 中心距離では大きな檻に届かないため、Pawnが接触する表面までの距離で判定する。
	const FVector Origin = Boar.GetActorLocation();
	FVector ClosestPoint = Origin;
	const float Distance = Cage.ActorGetDistanceToCollision(Origin, ECC_Pawn, ClosestPoint);
	// Sweepで接触位置より手前に停止し、壁に当たっても表面距離が上限をわずかに超えることがある。
	const bool bInRange = Distance >= 0.f && Distance <= Boar.GetChargeImpactDistance();
	if ((!bInRange && !Boar.HasChargeHitCage(Cage)) || !Data.Attack.ClaimImpact())
		return false;

	// 破壊通知中にTaskが終了してもVFXへ渡す方向を失わないよう、値で控える。
	const FVector Direction = Data.Attack.GetChargeDirection();
	Cage.ApplyAttackDamage(Boar.GetCageAttackDamage(), Distance > 0.f ? ClosestPoint : Origin, Direction);
	return true;
}

void FStateTreeBoarAttackTask::ExitState(FStateTreeExecutionContext& Context,
	const FStateTreeTransitionResult& Transition) const
{
	FInstanceDataType& Data = Context.GetInstanceData(*this);
	FBoarAttackUtilities::FinishAttack(Cast<ABoarBase>(Data.NPC.Get()), Data.Attack, Data.SavedMovement);
}
