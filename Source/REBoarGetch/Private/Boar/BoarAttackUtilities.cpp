#include "Boar/BoarAttackUtilities.h"

#include "Boar/BoarBase.h"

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
