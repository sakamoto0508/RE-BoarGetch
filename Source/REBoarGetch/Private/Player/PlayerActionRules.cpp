#include "Player/PlayerActionRules.h"

bool FPlayerActionRules::IsGameplayBlocked(const FPlayerActionStatus& Status)
{
	return !Status.bStageProgressAllowed || Status.bStunned || Status.bDowned;
}

bool FPlayerActionRules::CanUseMovement(const FPlayerActionStatus& Status)
{
	if (IsGameplayBlocked(Status))
		return false;

	return !Status.bGadgetInUse || Status.bGadgetUseAllowsMovement;
}

bool FPlayerActionRules::CanApplyMovementInput(const FPlayerActionStatus& Status, bool bAirSteering)
{
	if (bAirSteering)
		// 空中アミは使用中でも操舵できるが、Controllerを経由しない呼び出しもStage停止には従う。
		return !IsGameplayBlocked(Status);

	return CanUseMovement(Status);
}

bool FPlayerActionRules::CanReceiveBoarContact(const FPlayerActionStatus& Status, bool bInvincible)
{
	return !bInvincible && !IsGameplayBlocked(Status);
}

bool FPlayerActionRules::CanCancelGadgetUse(const FPlayerActionStatus& Status)
{
	return !IsGameplayBlocked(Status) && Status.bGadgetInUse && Status.bGadgetUseCancelable;
}

bool FPlayerActionRules::CanSwitchGadgetSlot(const FPlayerActionStatus& Status)
{
	if (IsGameplayBlocked(Status))
		return false;
	if (!Status.bGadgetInUse || CanCancelGadgetUse(Status))
		return true;
	// OneShot（アミの振り・捕獲判定窓・空中アミ）は途中で切り替えず、完了または中断経路を待つ。
	return Status.bGadgetUseIsHold && !Status.bAirNetDropActive;
}

bool FPlayerActionRules::ShouldTurnTowardCameraWhileHolding(const FPlayerActionStatus& Status, bool bHasMoveInput, bool bStationary)
{
	if (IsGameplayBlocked(Status) || !Status.bGadgetInUse || !Status.bGadgetUseIsHold || !Status.bGadgetUseAllowsMovement)
		return false;

	return !bHasMoveInput && bStationary;
}

bool FPlayerActionRules::IsActionLocked(const FPlayerActionStatus& Status)
{
	return IsGameplayBlocked(Status) || Status.bGadgetInUse;
}

TOptional<EPlayerActionState> FPlayerActionRules::ResolveGroundState(const FPlayerActionStatus& Status, bool bHasMoveInput)
{
	if (IsGameplayBlocked(Status) || Status.bFalling)
		return {};

	// 使用中の地上状態はUseGadgetを維持する。移動可能な使用でジャンプ後に着地した場合もここで戻す。
	if (Status.bGadgetInUse)
		return EPlayerActionState::UseGadget;

	if (!bHasMoveInput)
		return EPlayerActionState::Idle;

	// 地上で移動入力がある場合は、ダッシュ状態に応じてWalkまたはRunを設定する。
	return Status.bDashing ? EPlayerActionState::Run : EPlayerActionState::Walk;
}

TOptional<EPlayerActionState> FPlayerActionRules::ResolveMovementModeState(
	const FPlayerActionStatus& Status, EPlayerActionState CurrentState, int32 JumpCount, bool bHasMoveInput)
{
	if (Status.bStunned || Status.bDowned || CurrentState == EPlayerActionState::Capture)
		return {};

	if (Status.bFalling)
		return JumpCount >= 2 ? EPlayerActionState::DoubleJump : EPlayerActionState::Fall;

	return ResolveGroundState(Status, bHasMoveInput);
}
