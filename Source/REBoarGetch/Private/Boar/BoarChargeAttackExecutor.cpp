#include "Boar/BoarChargeAttackExecutor.h"

#include "Boar/BoarAttackUtilities.h"

void FBoarChargeAttackExecutor::Begin(const FVector& Forward)
{
	*this = FBoarChargeAttackExecutor();
	ChargeDirection = Forward.GetSafeNormal2D();
	bActive = true;
}

void FBoarChargeAttackExecutor::EnterPhase(EBoarChargeAttackPhase Next)
{
	// 長いフレームでも余り時間を次段階に渡さず、次のTickから計測する。
	Phase = Next;
	Elapsed = 0.f;
}

float FBoarChargeAttackExecutor::AdvanceTime(float DeltaTime)
{
	const float Step = bActive ? FMath::Max(DeltaTime, 0.f) : 0.f;
	Elapsed += Step;
	return Step;
}

bool FBoarChargeAttackExecutor::TryStartCharge(const FVector& Direction, float Duration)
{
	if (!bActive || Phase != EBoarChargeAttackPhase::Telegraph || Elapsed < Duration)
		return false;

	if (!Direction.IsNearlyZero())
		ChargeDirection = Direction;
	EnterPhase(EBoarChargeAttackPhase::Charge);
	return true;
}

bool FBoarChargeAttackExecutor::ClaimImpact()
{
	if (!bActive || Phase != EBoarChargeAttackPhase::Charge || bImpactClaimed)
		return false;

	bImpactClaimed = true;
	return true;
}

bool FBoarChargeAttackExecutor::TryStartRetreat(bool bBlocked, bool bTargetEnded, float MaxDuration, const FVector& Location)
{
	if (!bActive || Phase != EBoarChargeAttackPhase::Charge || (!bBlocked && !bTargetEnded && Elapsed < MaxDuration))
		return false;

	RetreatStart = Location;
	EnterPhase(EBoarChargeAttackPhase::Retreat);
	return true;
}

FVector FBoarChargeAttackExecutor::GetFacing(const FVector& ToTarget) const
{
	return ToTarget.IsNearlyZero() ? ChargeDirection : ToTarget;
}

bool FBoarChargeAttackExecutor::TryStartRecovery(const FVector& Location, float Distance, float Speed)
{
	if (!bActive || Phase != EBoarChargeAttackPhase::Retreat)
		return false;

	const float Limit = FBoarAttackUtilities::GetRetreatTimeLimit(Distance, Speed);
	if (FBoarAttackUtilities::ShouldKeepRetreating(RetreatStart, Location, Distance, Elapsed, Limit))
		return false;

	EnterPhase(EBoarChargeAttackPhase::Recovery);
	return true;
}

bool FBoarChargeAttackExecutor::IsRecoveryComplete(float Duration) const
{
	return bActive && Phase == EBoarChargeAttackPhase::Recovery && Elapsed >= Duration;
}

EBoarAttackCleanup FBoarChargeAttackExecutor::Finish()
{
	if (!bActive)
		return EBoarAttackCleanup::None;

	bActive = false;
	// 後退開始時に通知し、硬直開始時に復元する。中断では未実施の分だけ補う。
	if (Phase == EBoarChargeAttackPhase::Recovery)
		return EBoarAttackCleanup::None;
	return Phase == EBoarChargeAttackPhase::Retreat
		? EBoarAttackCleanup::RestoreOnly : EBoarAttackCleanup::RestoreAndNotify;
}
