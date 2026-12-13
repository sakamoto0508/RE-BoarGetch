#include "Boar/BoarAttackUtilities.h"

#include "Boar/BoarBase.h"
#include "Boar/BoarChargeAttackExecutor.h"

#include "AIController.h"
#include "GameFramework/CharacterMovementComponent.h"

float FBoarAttackUtilities::GetRetreatTimeLimit(float RetreatDistance, float RetreatSpeed)
{
	return RetreatDistance / FMath::Max(RetreatSpeed, 1.0f) * RetreatTimeScale + RetreatTimeMargin;
}

bool FBoarAttackUtilities::ShouldKeepRetreating(const FVector& StartLocation, const FVector& CurrentLocation,
	float RetreatDistance, float Elapsed, float TimeLimit)
{
	const bool bReachedDistance = FVector::DistSquared2D(CurrentLocation, StartLocation) >= FMath::Square(RetreatDistance);
	return !bReachedDistance && Elapsed < TimeLimit;
}

bool FBoarAttackUtilities::ShouldRestoreWalkSpeed(const FBoarAttackMovementSnapshot& Snapshot, float CurrentWalkSpeed)
{
	return Snapshot.bSaved && Snapshot.AppliedWalkSpeed.IsSet() && FMath::IsNearlyEqual(CurrentWalkSpeed, *Snapshot.AppliedWalkSpeed);
}

float FBoarAttackUtilities::GetTurnedYaw(const FRotator& Current, const FVector& Direction, float DeltaTime, float TurnRate)
{
	return FMath::RInterpConstantTo(Current, Direction.Rotation(), DeltaTime, TurnRate).Yaw;
}

void FBoarAttackUtilities::TurnTowards(ABoarBase& Boar, const FVector& Direction, float DeltaTime)
{
	if (Direction.IsNearlyZero())
		return;

	const UCharacterMovementComponent* Movement = Boar.GetCharacterMovement();
	const float TurnRate = Movement ? Movement->RotationRate.Yaw : FallbackTurnRate;
	Boar.SetActorRotation(FRotator(0.0f, GetTurnedYaw(Boar.GetActorRotation(), Direction, DeltaTime, TurnRate), 0.0f));
}

void FBoarAttackUtilities::SaveAndStopMovement(ABoarBase& Boar, FBoarAttackMovementSnapshot& OutSnapshot)
{
	OutSnapshot = FBoarAttackMovementSnapshot();
	if (UCharacterMovementComponent* Movement = Boar.GetCharacterMovement())
	{
		OutSnapshot.bSaved = true;
		OutSnapshot.WalkSpeed = Movement->MaxWalkSpeed;
		OutSnapshot.bOrientRotationToMovement = Movement->bOrientRotationToMovement;
		OutSnapshot.bUseControllerDesiredRotation = Movement->bUseControllerDesiredRotation;
		Movement->StopMovementImmediately();
	}

	if (AAIController* Controller = Cast<AAIController>(Boar.GetController()))
	{
		Controller->StopMovement();
	}
}

void FBoarAttackUtilities::PlayTelegraph(ABoarBase& Boar)
{
	Boar.OnAttackTelegraphStarted(Boar.GetAttackTelegraphDuration(), Boar.GetAttackTelegraphPlayRate());
	if (IsValid(&Boar) && !Boar.IsCaptured())
		Boar.PlayAttackTelegraphSound();
}

void FBoarAttackUtilities::StartCharge(ABoarBase& Boar, const FVector& ChargeDirection, FBoarAttackMovementSnapshot& Snapshot)
{
	Boar.SetActorRotation(ChargeDirection.Rotation());

	if (UCharacterMovementComponent* Movement = Boar.GetCharacterMovement())
	{
		Movement->MaxWalkSpeed = Boar.GetChargeSpeed();
		Snapshot.AppliedWalkSpeed = Movement->MaxWalkSpeed;
	}

	Boar.BeginChargeHitTracking();
	Boar.OnChargeStarted();
	if (IsValid(&Boar) && Boar.IsPlayerAttackHitActive())
		Boar.PlayBoarSound(Boar.GetAudioSettings().ChargeStart);
}

void FBoarAttackUtilities::StartRetreat(ABoarBase& Boar, FBoarAttackMovementSnapshot& Snapshot)
{
	Boar.EndChargeHitTracking();

	if (UCharacterMovementComponent* Movement = Boar.GetCharacterMovement())
	{
		Movement->StopMovementImmediately();
		Movement->MaxWalkSpeed = Boar.GetAttackRetreatSpeed();
		Snapshot.AppliedWalkSpeed = Movement->MaxWalkSpeed;

		// 後退中は移動方向ではなく攻撃対象の方を向かせるため、移動による自動回転を止める。
		// これをしないと後ろへ下がる際に180°振り向き、対象が視野角外へ外れて認識を失う。
		Movement->bOrientRotationToMovement = false;
		Movement->bUseControllerDesiredRotation = false;
	}

	// 突進アニメーションを突進終了に合わせて終了させる。
	Boar.OnChargeAttackFinished();
	if (IsValid(&Boar))
		Boar.PlayBoarSound(Boar.GetAudioSettings().ChargeEnd);
}

void FBoarAttackUtilities::RestoreRotation(ABoarBase& Boar, const FBoarAttackMovementSnapshot& Snapshot)
{
	if (!Snapshot.bSaved)
		return;

	if (UCharacterMovementComponent* Movement = Boar.GetCharacterMovement())
	{
		Movement->bOrientRotationToMovement = Snapshot.bOrientRotationToMovement;
		Movement->bUseControllerDesiredRotation = Snapshot.bUseControllerDesiredRotation;
	}
}

void FBoarAttackUtilities::StopAndRestoreSpeed(ABoarBase& Boar, FBoarAttackMovementSnapshot& Snapshot)
{
	if (UCharacterMovementComponent* Movement = Boar.GetCharacterMovement())
	{
		Movement->StopMovementImmediately();

		// 攻撃中に別の処理（逃走・スタミナ等）が速度を書き換えていたら、そちらを優先して触らない。
		if (ShouldRestoreWalkSpeed(Snapshot, Movement->MaxWalkSpeed))
		{
			Movement->MaxWalkSpeed = Snapshot.WalkSpeed;
		}
	}
	Snapshot.AppliedWalkSpeed.Reset();
}

void FBoarAttackUtilities::RestoreAfterAttack(ABoarBase& Boar, FBoarAttackMovementSnapshot& Snapshot)
{
	Boar.EndChargeHitTracking();
	RestoreRotation(Boar, Snapshot);
	StopAndRestoreSpeed(Boar, Snapshot);
}

void FBoarAttackUtilities::BeginAttack(ABoarBase& Boar, FBoarChargeAttackExecutor& Attack, FBoarAttackMovementSnapshot& Movement)
{
	Attack.Begin(Boar.GetActorForwardVector());
	SaveAndStopMovement(Boar, Movement);
	if (IsValid(&Boar) && Attack.IsActive() && !Boar.IsCaptured())
		PlayTelegraph(Boar);
}

EBoarAttackStep FBoarAttackUtilities::TickAttack(ABoarBase& Boar, FBoarChargeAttackExecutor& Attack,
	FBoarAttackMovementSnapshot& Movement, float DeltaTime, const FVector& ToTarget, bool bTargetEnded)
{
	const float Step = Attack.AdvanceTime(DeltaTime);
	switch (Attack.GetPhase())
	{
	case EBoarChargeAttackPhase::Telegraph:
		TurnTowards(Boar, ToTarget, Step);
		if (Attack.TryStartCharge(ToTarget, Boar.GetAttackTelegraphDuration()))
			StartCharge(Boar, Attack.GetChargeDirection(), Movement);
		break;

	case EBoarChargeAttackPhase::Charge:
		if (Attack.TryStartRetreat(Boar.HasChargeBlockingHit(), bTargetEnded, Boar.GetChargeMaxDuration()))
		{
			// 通知からExitStateへ再入しても再通知しないよう、後退への遷移を先に確定する。
			StartRetreat(Boar, Movement);
			// 終了イベントで位置が変わる場合も、従来と同じく通知後の地点から測る。
			if (IsValid(&Boar) && Attack.IsActive())
				Attack.RecordRetreatStart(Boar.GetActorLocation());
			return EBoarAttackStep::RetreatStarted;
		}
		Boar.AddMovementInput(Attack.GetChargeDirection());
		break;

	case EBoarChargeAttackPhase::Retreat:
	{
		const FVector Facing = Attack.GetFacing(ToTarget);
		TurnTowards(Boar, Facing, Step);
		if (Attack.TryStartRecovery(Boar.GetActorLocation(), Boar.GetAttackRetreatDistance(), Boar.GetAttackRetreatSpeed()))
		{
			RestoreRotation(Boar, Movement);
			StopAndRestoreSpeed(Boar, Movement);
		}
		else
		{
			Boar.AddMovementInput(-Facing);
		}
		break;
	}

	case EBoarChargeAttackPhase::Recovery:
		TurnTowards(Boar, ToTarget, Step);
		if (Attack.IsRecoveryComplete(Boar.GetAttackRecoveryDuration()))
		{
			FinishAttack(&Boar, Attack, Movement);
			return EBoarAttackStep::Completed;
		}
		break;
	}
	return EBoarAttackStep::Running;
}

bool FBoarAttackUtilities::FinishAttack(ABoarBase* Boar, FBoarChargeAttackExecutor& Attack, FBoarAttackMovementSnapshot& Movement)
{
	const EBoarAttackCleanup Cleanup = Attack.Finish();
	if (Cleanup == EBoarAttackCleanup::None || !IsValid(Boar))
		return false;

	RestoreAfterAttack(*Boar, Movement);
	if (Cleanup == EBoarAttackCleanup::RestoreAndNotify)
	{
		Boar->OnChargeAttackFinished();
		return true;
	}
	return false;
}
