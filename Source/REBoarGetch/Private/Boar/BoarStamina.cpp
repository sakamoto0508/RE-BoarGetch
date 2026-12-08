#include "Boar/BoarStamina.h"

#include "Math/UnrealMathUtility.h"

void FBoarStamina::InitializeForStage(float MaxStamina, bool bUseStamina)
{
	CurrentStamina = MaxStamina;
	if (!bUseStamina)
		bIsRecoveringStamina = false;
}

void FBoarStamina::Reset(float MaxStamina)
{
	CurrentStamina = MaxStamina;
	bIsRecoveringStamina = false;
}

EBoarStaminaUpdate FBoarStamina::Update(float DeltaSeconds, bool bIsMoving, bool bIsEscaping,
	const FBoarStaminaSettings& Settings)
{
	if (!Settings.bUseStamina)
		return EBoarStaminaUpdate::NoSideEffects;

	if (Settings.MaxStamina <= KINDA_SMALL_NUMBER)
	{
		// 旧経路のまま回復状態だけを公開し、通常の枯渇通知や速度更新は発生させない。
		CurrentStamina = 0.0f;
		bIsRecoveringStamina = true;
		return EBoarStaminaUpdate::NoSideEffects;
	}

	const bool bWasRecovering = bIsRecoveringStamina;
	const bool bIsDrainTarget = !Settings.bDrainOnlyWhileEscaping || bIsEscaping;
	if (bIsMoving && bIsDrainTarget && !bWasRecovering)
		CurrentStamina -= Settings.DrainPerSecond * DeltaSeconds;
	else
		CurrentStamina += Settings.RecoveryPerSecond * DeltaSeconds;

	CurrentStamina = FMath::Clamp(CurrentStamina, 0.0f, Settings.MaxStamina);

	// 枯渇判定を優先し、0付近で回復状態が往復しないよう復帰判定とはしきい値を分ける。
	if (CurrentStamina <= KINDA_SMALL_NUMBER)
		bIsRecoveringStamina = true;
	else if (CurrentStamina >= Settings.MaxStamina * Settings.RecoverExitRatio)
		bIsRecoveringStamina = false;

	if (bWasRecovering == bIsRecoveringStamina)
		return EBoarStaminaUpdate::Unchanged;

	return bIsRecoveringStamina ? EBoarStaminaUpdate::Exhausted : EBoarStaminaUpdate::Recovered;
}

float FBoarStamina::GetNormalized(float MaxStamina, bool bUseStamina) const
{
	if (!bUseStamina || MaxStamina <= KINDA_SMALL_NUMBER)
		return 1.0f;

	return FMath::Clamp(CurrentStamina / MaxStamina, 0.0f, 1.0f);
}
