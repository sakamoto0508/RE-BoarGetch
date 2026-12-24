#pragma once

#include "CoreMinimal.h"
#include "Gadget/SwordAttackDataAsset.h"

/** 攻撃を1フレーム進めた結果です。 */
enum class ESwordComboResult : uint8
{
	/** 今の攻撃を続けます。 */
	Continue,
	/** 次の攻撃（GetNextAttack）へつなげます。 */
	Next,
	/** 攻撃を終え、通常の操作へ戻ります。 */
	End
};

/**
 * 剣の連撃の進み方です。最初の攻撃の選択・先行入力・次の段へのつなぎ・終わり・キャンセルの可否を決めます。
 * WorldもActorも持ちません。再生位置と空中かどうかは呼び出し側が渡し、再生と移動も呼び出し側が行います。
 */
struct REBOARGETCH_API FSwordComboState
{
	/**
	 * 今、最初に出す攻撃を返します。出せないならNoneです。
	 * 空中では空中攻撃だけ、地上では着地後の受付中→2段目、速いダッシュ中→ダッシュ攻撃、それ以外→1段目の順に選びます。
	 */
	ESwordAttack ChooseFirstAttack(bool bFalling, bool bFastDash, bool bCanAirAttack) const;

	/** 攻撃を始めます。先行入力と着地後の受付は使い切ったものとして消します。 */
	void Begin(ESwordAttack Attack);

	/** 攻撃中に押された入力を、指定した秒数だけ覚えます。 */
	void PressAttack(float BufferSeconds);

	/**
	 * 攻撃を1フレーム進めます。攻撃中だけ呼びます。
	 * @param Position 今の攻撃のMontageの再生位置（秒）です。
	 */
	ESwordComboResult Advance(float DeltaSeconds, float Position, const FSwordAttackSettings& Settings, bool bFalling);

	/** 今の攻撃の次に出す攻撃です。 */
	ESwordAttack GetNextAttack() const;

	/** ダッシュ・ジャンプ・ガジェット切替で、今の攻撃を打ち切れるかです。 */
	bool CanCancel(float Position, const FSwordAttackSettings& Settings) const;

	/** 空中攻撃を使った後の着地で、2段目の受付を始めます。 */
	void NotifyAirAttackLanded(float ChainSeconds);

	/** 着地後の受付時間を減らします。攻撃していない間だけ呼びます。 */
	void TickLandingWindow(float DeltaSeconds);

	/** 攻撃を終えます。着地後の受付は、空中攻撃の終わりから2段目を出せるように残します。 */
	void End();

	/** 今の攻撃です。攻撃していなければNoneです。 */
	ESwordAttack GetCurrent() const { return Current; }
	bool IsAttacking() const { return Current != ESwordAttack::None; }

private:
	/** 今の攻撃です。 */
	ESwordAttack Current = ESwordAttack::None;
	/** 先行入力を覚えておく残り時間（秒）です。0なら入力はありません。 */
	float BufferRemaining = 0.0f;
	/** 着地後に2段目を受け付ける残り時間（秒）です。 */
	float LandingChainRemaining = 0.0f;
};
