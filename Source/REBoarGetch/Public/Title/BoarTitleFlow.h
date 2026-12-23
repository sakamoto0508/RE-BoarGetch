#pragma once

#include "CoreMinimal.h"
#include "BoarTitleFlow.generated.h"

/** タイトル画面の進行段階。 */
UENUM(BlueprintType)
enum class EBoarTitleState : uint8
{
	/** Mapの読み込み直後。イントロ開始の準備中で、入力は受け付けない。 */
	Loading,
	/** イントロ再生中、またはイントロ後のロゴ登場中。決定入力はイントロのスキップとして1回だけ扱う。 */
	Intro,
	/** ロゴとPRESS STARTを表示し、背景ループを再生しながら開始入力を待つ。 */
	WaitingForInput,
	/** Lobbyへの遷移中。入力は受け付けない。 */
	Transitioning,
	/** オプションパネルを表示中。開始入力は受け付けない。 */
	Options,
	/** セーブリセットの確認ダイアログを表示中。パネルの操作も受け付けない。 */
	ResetConfirm,
	/** セーブリセットを実行中。入力は受け付けない。 */
	Resetting,
	/** セーブリセットの結果（成功・失敗）を表示中。閉じるとOptionsへ戻る。 */
	ResetResult,
	/** オプションから開いた操作一覧を表示中。閉じるとOptionsへ戻る。開始入力・パネルの操作は受け付けない。 */
	Controls
};

/** 決定入力に対して、タイトル画面が行うべき処理。 */
enum class EBoarTitleConfirmResult : uint8
{
	/** 何もしない（受付外の段階、またはスキップ済み）。 */
	Ignored,
	/** イントロを打ち切り、タイトル表示へ進める。 */
	SkipIntro,
	/** Lobbyへの遷移を始める。 */
	StartTransition
};

/**
 * タイトル画面の状態と、各イベントで何を実行すべきかを判定する。
 * Sequence・Widget・Level遷移には触れず、実行はABoarTitlePlayerControllerが行う。
 * イントロ終了とスキップが同じフレームに来ても、背景ループ開始・ロゴ表示・遷移がそれぞれ1回だけ許可されるよう、
 * 要求系の関数は最初の1回だけtrueを返す。
 */
class REBOARGETCH_API FBoarTitleFlow
{
public:
	EBoarTitleState GetState() const { return State; }

	/** Loading→Intro。Loading以外では何もせずfalse。trueのときだけ呼び出し側がイントロを再生する。 */
	bool BeginIntro();

	/**
	 * 決定入力（押した瞬間の1回）を判定する。
	 * Introでは最初の1回だけSkipIntro（背景ループ開始済みなら打ち切る対象が無いためIgnored）。
	 * WaitingForInputではTransitioningへ進めてStartTransition。それ以外はIgnored。
	 */
	EBoarTitleConfirmResult HandleConfirm();

	/** ロゴ登場を始めてよいか。Loading・Transitioning以外で最初の1回だけtrue。 */
	bool RequestLogo();

	/** 背景ループを開始してよいか（イントロの自然終了・スキップ・イントロ欠落）。Intro中の最初の1回だけtrue。 */
	bool RequestBackgroundLoop();

	/** ロゴ登場アニメーションの完了を記録する。 */
	void NotifyLogoEntranceFinished() { bLogoEntranceFinished = true; }

	/**
	 * 背景ループ開始とロゴ登場完了がそろっていればWaitingForInputへ進める。
	 * 進んだ瞬間の1回だけtrue（呼び出し側がPRESS STARTを表示する）。
	 */
	bool TryEnterWaitingForInput();

	/** 遷移を始められなかったとき（遷移先が無い等）にTransitioning→WaitingForInputへ戻す。 */
	void CancelTransition();

	// オプションの状態遷移。どれも決められた状態からの1回だけtrueを返すので、連打や同時入力で二重に実行されない。
	/** WaitingForInput→Options。イントロ中・遷移開始後はfalse。 */
	bool OpenOptions();
	/** Options→WaitingForInput。確認ダイアログや結果の表示中は閉じられない。 */
	bool CloseOptions();
	/** Options→ResetConfirm。 */
	bool OpenResetConfirm();
	/** ResetConfirm→Options（データは変えずに戻る）。 */
	bool CancelResetConfirm();
	/** ResetConfirm→Resetting。trueを受け取った呼び出し側だけが初期化を実行する。 */
	bool BeginReset();
	/** Resetting→ResetResult。 */
	bool FinishReset();
	/** ResetResult→Options。 */
	bool CloseResetResult();
	/** Options→Controls。 */
	bool OpenControls();
	/** Controls→Options。 */
	bool CloseControls();

	/** オプション関係の画面（パネル・確認・実行中・結果・操作一覧）のどれかを表示中か。 */
	bool IsOptionsActive() const;

private:
	/** 現在の状態がFromのときだけToへ進める。進めたらtrue。 */
	bool Advance(EBoarTitleState From, EBoarTitleState To);

	/** 現在の進行段階。 */
	EBoarTitleState State = EBoarTitleState::Loading;
	/** Intro中に一度スキップを受け付けたか。連打を2回目以降のスキップとして扱わないために使う。 */
	bool bSkipRequested = false;
	/** ロゴ登場の開始を許可済みか。 */
	bool bLogoRequested = false;
	/** ロゴ登場アニメーションが完了したか。 */
	bool bLogoEntranceFinished = false;
	/** 背景ループの開始を許可済みか。 */
	bool bBackgroundLoopRequested = false;
};
