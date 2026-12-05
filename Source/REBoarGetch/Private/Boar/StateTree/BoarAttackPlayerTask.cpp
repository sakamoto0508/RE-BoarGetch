#include "Boar/StateTree/BoarAttackPlayerTask.h"

#include "Boar/BoarBase.h"

#include "StateTreeExecutionContext.h"

EStateTreeRunStatus FStateTreeBoarAttackPlayerTask::EnterState(FStateTreeExecutionContext& Context,
	const FStateTreeTransitionResult& Transition) const
{
	(void)Transition;

	FInstanceDataType& InstanceData = Context.GetInstanceData(*this);
	ABoarBase* Boar = Cast<ABoarBase>(InstanceData.NPC.Get());
	if (Boar == nullptr || Boar->IsCaptured())
		return EStateTreeRunStatus::Failed;

	// Global Senseが同フレームで更新した認識結果から攻撃対象を確定する。
	InstanceData.TargetPlayer = Boar->GetPerceivedPlayer();

	// StateTreeから直接このStateへ入っても、追跡側と同じ射程・Cooldown条件を守る。
	if (!Boar->CanStartPlayerAttack())
		return EStateTreeRunStatus::Failed;

	InstanceData.ChargeDirection = Boar->GetActorForwardVector().GetSafeNormal2D();
	InstanceData.bCleanupCompleted = false;

	// 攻撃終了時に必ず戻せるよう、変更前の速度と回転設定を保存してから追跡移動を停止する。
	FBoarAttackUtilities::SaveAndStopMovement(*Boar, InstanceData.SavedMovement);

	BeginTelegraph(InstanceData, Boar);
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
	if (Boar == nullptr || Boar->IsCaptured())
	{
		FinishAttack(InstanceData, Boar);
		return EStateTreeRunStatus::Failed;
	}

	const float SafeDeltaTime = FMath::Max(DeltaTime, 0.0f);
	InstanceData.PhaseElapsedTime += SafeDeltaTime;

	switch (InstanceData.Phase)
	{
	case EBoarChargeAttackPhase::Telegraph:
	{
		// 予兆中はその場に留まり、旋回速度の範囲でプレイヤーへ向き直る。
		const APawn* Player = InstanceData.TargetPlayer.Get();
		if (Player == nullptr)
		{
			FinishAttack(InstanceData, Boar);
			return EStateTreeRunStatus::Failed;
		}

		const FVector ToPlayer = (Player->GetActorLocation() - Boar->GetActorLocation()).GetSafeNormal2D();
		FBoarAttackUtilities::TurnTowards(*Boar, ToPlayer, SafeDeltaTime);

		if (InstanceData.PhaseElapsedTime < Boar->GetAttackTelegraphDuration())
		{
			return EStateTreeRunStatus::Running;
		}

		// 予兆終了時点のプレイヤー位置から突進方向を決め、以後は追尾しない。
		if (!ToPlayer.IsNearlyZero())
		{
			InstanceData.ChargeDirection = ToPlayer;
		}

		InstanceData.Phase = EBoarChargeAttackPhase::Charge;
		InstanceData.PhaseElapsedTime = 0.0f;
		FBoarAttackUtilities::StartCharge(*Boar, InstanceData.ChargeDirection, InstanceData.SavedMovement);
		return EStateTreeRunStatus::Running;
	}

	case EBoarChargeAttackPhase::Charge:
		// プレイヤー・壁などへの接触、または最大継続時間で突進を終了する。
		if (!Boar->HasChargeBlockingHit() && InstanceData.PhaseElapsedTime < Boar->GetChargeMaxDuration())
		{
			Boar->AddMovementInput(InstanceData.ChargeDirection, 1.0f);
			return EStateTreeRunStatus::Running;
		}

		BeginRetreat(InstanceData, Boar);
		return EStateTreeRunStatus::Running;

	case EBoarChargeAttackPhase::Retreat:
	{
		// プレイヤーの方を向いたまま、プレイヤーから離れる方向へ所定距離だけ後退する。
		// 見失っている場合は突進方向の逆へ下がる。
		APawn* Player = Boar->GetPerceivedPlayer();
		const FVector ToPlayer = Player
			? (Player->GetActorLocation() - Boar->GetActorLocation()).GetSafeNormal2D()
			: FVector::ZeroVector;

		const FVector RetreatDirection = ToPlayer.IsNearlyZero() ? -InstanceData.ChargeDirection : -ToPlayer;
		const FVector FaceDirection = ToPlayer.IsNearlyZero() ? InstanceData.ChargeDirection : ToPlayer;
		FBoarAttackUtilities::TurnTowards(*Boar, FaceDirection, SafeDeltaTime);

		// 壁などで後退できない場合に止まり続けないよう、想定時間を超えたら打ち切る。
		const float RetreatTimeLimit = FBoarAttackUtilities::GetRetreatTimeLimit(
			Boar->GetAttackRetreatDistance(), Boar->GetAttackRetreatSpeed());
		if (FBoarAttackUtilities::ShouldKeepRetreating(InstanceData.RetreatStartLocation, Boar->GetActorLocation(),
				Boar->GetAttackRetreatDistance(), InstanceData.PhaseElapsedTime, RetreatTimeLimit))
		{
			Boar->AddMovementInput(RetreatDirection, 1.0f);
			return EStateTreeRunStatus::Running;
		}

		FBoarAttackUtilities::RestoreRotation(*Boar, InstanceData.SavedMovement);
		FBoarAttackUtilities::StopAndRestoreSpeed(*Boar, InstanceData.SavedMovement);

		// 認識が続いていても必ず硬直を挟む。ここから直接予兆へ戻すと
		// Chase側の射程・Cooldown判定を迂回するため、完了後はStateTreeへ判断を返す。
		BeginRecovery(InstanceData, Boar);
		return EStateTreeRunStatus::Running;
	}

	case EBoarChargeAttackPhase::Recovery:
		// 硬直終了後はStateTreeへ制御を返し、Senseの最新結果で追跡・檻・巡回を再判断させる。
		if (InstanceData.PhaseElapsedTime < Boar->GetAttackRecoveryDuration())
		{
			return EStateTreeRunStatus::Running;
		}

		FinishAttack(InstanceData, Boar);
		return EStateTreeRunStatus::Succeeded;

	default:
		break;
	}

	FinishAttack(InstanceData, Boar);
	return EStateTreeRunStatus::Failed;
}

void FStateTreeBoarAttackPlayerTask::ExitState(
	FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	(void)Transition;
	FInstanceDataType& InstanceData = Context.GetInstanceData(*this);
	FinishAttack(InstanceData, Cast<ABoarBase>(InstanceData.NPC.Get()));
}

void FStateTreeBoarAttackPlayerTask::BeginRetreat(
	FInstanceDataType& InstanceData, ABoarBase* Boar) const
{
	InstanceData.Phase = EBoarChargeAttackPhase::Retreat;
	InstanceData.PhaseElapsedTime = 0.0f;
	InstanceData.bChargeFinishedNotified = true;
	FBoarAttackUtilities::StartRetreat(*Boar, InstanceData.SavedMovement);
	InstanceData.RetreatStartLocation = Boar->GetActorLocation();

	// クールダウンは突進終了から数え、プレイヤーを見失って再判断した後も次の突進へ移りやすくする。
	Boar->StartPlayerAttackCooldown();
}

void FStateTreeBoarAttackPlayerTask::BeginTelegraph(
	FInstanceDataType& InstanceData, ABoarBase* Boar) const
{
	InstanceData.Phase = EBoarChargeAttackPhase::Telegraph;
	InstanceData.PhaseElapsedTime = 0.0f;
	InstanceData.bChargeFinishedNotified = false;
	FBoarAttackUtilities::PlayTelegraph(*Boar);
}

void FStateTreeBoarAttackPlayerTask::BeginRecovery(
	FInstanceDataType& InstanceData, ABoarBase* Boar) const
{
	FBoarAttackUtilities::StopAndRestoreSpeed(*Boar, InstanceData.SavedMovement);
	InstanceData.Phase = EBoarChargeAttackPhase::Recovery;
	InstanceData.PhaseElapsedTime = 0.0f;
}

void FStateTreeBoarAttackPlayerTask::FinishAttack(
	FInstanceDataType& InstanceData, ABoarBase* Boar) const
{
	// Tick完了とExitStateの両方から呼ばれるため、復元処理は一度だけ実行する。
	if (Boar == nullptr || InstanceData.bCleanupCompleted)
		return;

	InstanceData.bCleanupCompleted = true;
	FBoarAttackUtilities::RestoreAfterAttack(*Boar, InstanceData.SavedMovement);

	// 予兆中・突進中に中断された場合も、アニメーションを通常状態へ戻し、
	// 予兆が連続で再開しないようクールダウンを開始する。
	if (!InstanceData.bChargeFinishedNotified)
	{
		InstanceData.bChargeFinishedNotified = true;
		Boar->OnChargeAttackFinished();
		Boar->StartPlayerAttackCooldown();
	}
}
