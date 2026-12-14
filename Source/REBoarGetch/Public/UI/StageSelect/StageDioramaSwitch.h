#pragma once

#include "CoreMinimal.h"

/** ジオラマ切り替えの進行で、呼び出し側が処理すべき出来事。 */
enum class EStageDioramaSwitchEvent : uint8
{
	/** 何も起きていない。 */
	None,
	/** 表示中のジオラマが見えなくなった。ここで次のステージへ表示を入れ替える。 */
	Swap,
	/** 次のジオラマが表示しきった。ここで通常の自動回転を再開する。 */
	Finished,
};

/**
 * Stage選択で左右入力したときの「縮小・フェードアウト → 入れ替え → フェードイン」の進行です。WorldもWidgetも持ちません。
 * 見え方を0（非表示）～1（通常表示）の1つの値で持ち、フェード中の再入力はその値から折り返します。
 * これにより連打しても表示が跳ばず、入れ替えは必ず見えない瞬間に1回だけ起こります。
 */
struct REBOARGETCH_API FStageDioramaSwitch
{
	/** フェードアウトを始めます。フェードイン中なら現在の見え方から戻り始め、フェードアウト中なら何もしません。 */
	void BeginFadeOut();

	/** 進行を止め、通常表示へ戻します。画面を閉じるときなど、途中の演出を残さないために使います。 */
	void Reset();

	/**
	 * 経過時間だけ進めます。
	 * @param DeltaSeconds 前回からの経過時間（秒）。
	 * @param FadeOutSeconds 通常表示から非表示までの時間（秒）。0以下なら即時。
	 * @param FadeInSeconds 非表示から通常表示までの時間（秒）。0以下なら即時。
	 * @return このフレームで起きた出来事。入れ替えと完了は別のフレームで返します。
	 */
	EStageDioramaSwitchEvent Advance(float DeltaSeconds, float FadeOutSeconds, float FadeInSeconds);

	/** 切り替えの途中か。途中は自動回転を止めます。 */
	bool IsActive() const { return Phase != EPhase::Idle; }

	/** 見え方（0＝非表示、1＝通常表示）。直線で変化し、イージングは表示側で掛けます。 */
	float GetVisibility() const { return Visibility; }

private:
	enum class EPhase : uint8
	{
		Idle,
		FadeOut,
		FadeIn,
	};

	/** 現在の進行段階。 */
	EPhase Phase = EPhase::Idle;
	/** 現在の見え方（0～1）。 */
	float Visibility = 1.f;
};
