#include "Player/PlayerStamina.h"

void FPlayerStamina::Reset(const FPlayerStaminaSettings& Settings)
{
	Current = Settings.MaxStamina;
	TimeSinceDrain = Settings.RegenDelay;
	bExhausted = false;
}

bool FPlayerStamina::Tick(float DeltaSeconds, EPlayerStaminaTickMode Mode, const FPlayerStaminaSettings& Settings)
{
	if (DeltaSeconds <= 0.0f)
		return false;

	bool bJustExhausted = false;

	switch (Mode)
	{
	case EPlayerStaminaTickMode::Drain:
	{
		// 消費・回復ともにDeltaSecondsで積算し、フレームレートに依存しない。
		const float Previous = Current;
		Current = FMath::Max(0.0f, Current - Settings.DrainPerSecond * DeltaSeconds);
		TimeSinceDrain = 0.0f;

		if (Current <= 0.0f)
		{
			// 枯渇したらしきい値まで回復するまでDashを禁止する。
			bExhausted = true;
			// 合図は残量があった状態から尽きたフレームだけ返す（0のまま消費を続けても繰り返さない）。
			bJustExhausted = Previous > 0.0f;
		}
		break;
	}
	case EPlayerStaminaTickMode::Hold:
		// Dashジャンプ連打で無償回復しないよう、回復待ちも進めない。
		TimeSinceDrain = 0.0f;
		break;
	case EPlayerStaminaTickMode::Regen:
		{
			// 回復開始の瞬間がフレームの途中でも、遅延を超えた分の時間だけ回復させる。
			const float PrevElapsed = TimeSinceDrain;
			TimeSinceDrain = PrevElapsed + DeltaSeconds;
			const float RegenSeconds = FMath::Clamp(
				TimeSinceDrain - FMath::Max(PrevElapsed, Settings.RegenDelay), 0.0f, DeltaSeconds);
			if (RegenSeconds > 0.0f && Current < Settings.MaxStamina)
			{
				Current = FMath::Min(Settings.MaxStamina, Current + Settings.RegenPerSecond * RegenSeconds);
			}

			// 長時間放置しても値が際限なく増えないよう、遅延を超えた状態のまま上限を設ける。
			TimeSinceDrain = FMath::Min(TimeSinceDrain, Settings.RegenDelay + 1.0f);
			break;
		}
	}

	// 枯渇後の禁止はしきい値まで回復したら解除する。Dashの再開はCharacterのStartDash（押し直し）だけが行う。
	if (bExhausted && Current >= Settings.MaxStamina * Settings.RestartThresholdRatio)
	{
		bExhausted = false;
	}

	return bJustExhausted;
}
