#pragma once

#include "CoreMinimal.h"

/** スタミナの調整値です。値はPlayer CharacterのBP既定値（Movement|Stamina）から渡します。 */
struct FPlayerStaminaSettings
{
	/** 最大値。 */
	float MaxStamina = 100.0f;
	/** Dash中の消費量(/秒)。 */
	float DrainPerSecond = 25.0f;
	/** 回復量(/秒)。 */
	float RegenPerSecond = 20.0f;
	/** 最後に消費してから回復を始めるまでの秒数。 */
	float RegenDelay = 0.7f;
	/** スタミナ切れの後、Dashを再使用できる残量（最大値に対する割合）。 */
	float RestartThresholdRatio = 0.25f;
};

/** 1フレームでスタミナをどう扱うかです。どれにするか（Dash移動が成立しているか等）はCharacterが決めます。 */
enum class EPlayerStaminaTickMode : uint8
{
	/** Dash移動が成立している：消費する。 */
	Drain,
	/** Dashの勢いを保って空中にいる間は残量を保持し、回復待ちを0へ戻す。 */
	Hold,
	/** それ以外：回復待ちを進め、待ち終えた分だけ回復する。 */
	Regen,
};

/**
 * Playerのスタミナ（消費・回復・枯渇とDashの再使用禁止）です。WorldもActorも持ちません。
 * スタミナ切れは結果（Tickの戻り値）で返すだけで、Dashの停止・速度の適用・HUDへの通知はCharacterが行います。
 */
class REBOARGETCH_API FPlayerStamina
{
public:
	/** 満タンにして、すぐ回復できる状態から始めます。 */
	void Reset(const FPlayerStaminaSettings& Settings);

	/** 1フレーム分進めます。残量があった状態からこのフレームで尽きたときだけtrueを返します（Dashを止める合図。0のまま消費しても再度は返しません）。 */
	bool Tick(float DeltaSeconds, EPlayerStaminaTickMode Mode, const FPlayerStaminaSettings& Settings);

	/** スタミナ切れによる禁止中でなく、残量があればDashを始められます。 */
	bool CanStartDash() const { return !bExhausted && Current > 0.0f; }

	/** 現在のスタミナです。 */
	float GetCurrent() const { return Current; }

	/** スタミナ切れでDashを禁止中（再使用しきい値まで未回復）か。 */
	bool IsExhausted() const { return bExhausted; }

	/** 回復待ちの累積時間（秒）。消費時と空中保持時に0へ戻ります。 */
	float GetTimeSinceDrain() const { return TimeSinceDrain; }

private:
	/** Resetで最大値から始め、Dash消費と回復で増減するスタミナ残量。 */
	float Current = 100.0f;
	/** 回復開始の判定に使うゲーム時間（秒）。回復時はRegenDelayに猶予を足した値で打ち止めます。 */
	float TimeSinceDrain = 0.0f;
	/** 枯渇後、再開しきい値まで回復する間はDashの開始を禁止する。 */
	bool bExhausted = false;
};
