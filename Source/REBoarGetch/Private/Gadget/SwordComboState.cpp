#include "Gadget/SwordComboState.h"

ESwordAttack FSwordComboState::ChooseFirstAttack(bool bFalling, bool bFastDash, bool bCanAirAttack) const
{
	if (bFalling)
		return bCanAirAttack ? ESwordAttack::Air : ESwordAttack::None;
	if (LandingChainRemaining > 0.0f)
		return ESwordAttack::Attack2;

	return bFastDash ? ESwordAttack::Dash : ESwordAttack::Attack1;
}

void FSwordComboState::Begin(ESwordAttack Attack)
{
	Current = Attack;
	// 残すと、1回押しただけで2段続けて進んでしまう。
	BufferRemaining = 0.0f;
	LandingChainRemaining = 0.0f;
}

void FSwordComboState::PressAttack(float BufferSeconds)
{
	BufferRemaining = FMath::Max(0.0f, BufferSeconds);
}

ESwordComboResult FSwordComboState::Advance(float DeltaSeconds, float Position, const FSwordAttackSettings& Settings, bool bFalling)
{
	const bool bReachedChain = Position >= Settings.ChainTime;

	// 残り時間はこのフレームの判定を終えてから減らす。先に減らすと、期限ぎりぎりの入力を1フレーム早く捨ててしまう。
	const bool bBuffered = BufferRemaining > 0.0f;
	BufferRemaining = FMath::Max(0.0f, BufferRemaining - DeltaSeconds);

	// 次の段はすべて地上の攻撃なので、空中（足場から落ちた場合を含む）ではつなげない。
	if (bBuffered && bReachedChain && !bFalling)
		return ESwordComboResult::Next;

	// 着地した空中攻撃は、回転を振り切ったら残りの硬直を待たずに操作を返す。
	if (Current == ESwordAttack::Air && bReachedChain && !bFalling)
		return ESwordComboResult::End;

	return Position >= Settings.EndTime ? ESwordComboResult::End : ESwordComboResult::Continue;
}

ESwordAttack FSwordComboState::GetNextAttack() const
{
	switch (Current)
	{
	case ESwordAttack::Attack1:
	case ESwordAttack::Dash:
	case ESwordAttack::Air:
		return ESwordAttack::Attack2;
	case ESwordAttack::Attack2:
		return ESwordAttack::Attack3;
	case ESwordAttack::Attack3:
		return ESwordAttack::Attack1;
	default:
		return ESwordAttack::None;
	}
}

bool FSwordComboState::CanCancel(float Position, const FSwordAttackSettings& Settings) const
{
	return IsAttacking() && Position >= Settings.CancelTime;
}

void FSwordComboState::NotifyAirAttackLanded(float ChainSeconds)
{
	LandingChainRemaining = FMath::Max(0.0f, ChainSeconds);
}

void FSwordComboState::TickLandingWindow(float DeltaSeconds)
{
	LandingChainRemaining = FMath::Max(0.0f, LandingChainRemaining - DeltaSeconds);
}

void FSwordComboState::End()
{
	Current = ESwordAttack::None;
	BufferRemaining = 0.0f;
}
