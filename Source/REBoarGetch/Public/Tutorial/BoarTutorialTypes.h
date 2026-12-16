#pragma once

#include "CoreMinimal.h"
#include "BoarTutorialTypes.generated.h"

class UInputAction;

/** 説明の見せ方。共通の表示管理から、用途に合った既存UIへ振り分けるための区分です。 */
UENUM(BlueprintType)
enum class EBoarTutorialPresentation : uint8
{
	/** A：画面端の小型パネルで入力アイコンと短い操作名を出す操作ガイド。 */
	ControlGuide,
	/** B：画面下部の研究所からのCRT通信。 */
	Communication,
	/** C：開いているMenuの対象項目を枠・発光と短い吹き出しで強調する。 */
	MenuFocus,
};

/** 説明が「正常に終わった」とみなす方式。確認済み・実践完了のどちらを記録するかもこれで決まります。 */
UENUM(BlueprintType)
enum class EBoarTutorialCompletion : uint8
{
	/**
	 * 確認入力で閉じたら確認済み。閉じる入力は停止型だけに出します（ゲームパッドは○、キーボード・マウス操作は左クリック）。
	 * 非停止型には閉じる入力を割り当てず（Gameplayの入力を奪わない）、本文の長さから決めた表示時間を表示し終えたら閉じます。
	 */
	Confirm,
	/** 表示時間（DisplayDuration）を最後まで表示し終えたら確認済み。研究所入場の通信などの例外用。 */
	Timed,
	/** 実際の操作成功・試用完了の通知で実践完了。説明を閉じただけでは完了にしない。 */
	Practice,
};

/**
 * 停止型の説明から引き継ぐ画面。説明の文言が指す画面へ、Gameplayを一瞬も再開させずに引き継ぐためのものです。
 * 確認型（Confirm）：確認入力で閉じた後に開きます。引き継げなかったときは通常どおり閉じてGameplayへ戻ります（進行不能にしない）。
 * 実践型（Practice、OpenPauseMenuのみ）：確認入力を持たず、プレイヤーが実際のPause入力でPause Menuを開けたら実践完了になります。
 */
UENUM(BlueprintType)
enum class EBoarTutorialConfirmAction : uint8
{
	/** 閉じるだけ。 */
	None,
	/** Pause Menuを開く（「ポーズメニューから装備しよう」など、開く場所そのものを教える説明）。実践型ではPause入力そのものを教えます。 */
	OpenPauseMenu,
	/** Pause Menuの装備画面まで開く。 */
	OpenLoadout,
};

/** 説明を出してよい場所の区分。要求の受付時と表示の直前に、現在のWorldと照合します。 */
UENUM(BlueprintType)
enum class EBoarTutorialScope : uint8
{
	/** 場所を問わない（Result・Lobby復帰後の案内など）。 */
	Anywhere,
	/** Stage進行（ABoarGameMode）のあるWorldで、Clear・GameOverが確定する前だけ。ScopeIdはStageId。 */
	Stage,
	/** Stage進行のないWorld（Lobby・Gadget Lab・Test Level）。ScopeIdはLevel名（例：L_GadgetLab_Redesign）。 */
	Facility,
};

/** 表示が終わった理由。正常終了（Finished・PracticeCompleted）以外では確認済みにしません。 */
UENUM(BlueprintType)
enum class EBoarTutorialEndReason : uint8
{
	/** 確認入力で閉じた、または時間経過型を表示し終えた。 */
	Finished,
	/** 実践項目の成功通知を受け取った。 */
	PracticeCompleted,
	/** 表示側や割込みによる中断。 */
	Interrupted,
	/** Tutorial自動表示がOFFになった。 */
	Disabled,
	/** Clear・GameOverの確定。 */
	StageEnded,
	/** Level遷移・Controllerの破棄。 */
	LevelEnding,
	/** 表示中に有効条件・場所の条件を満たさなくなった。 */
	Invalidated,
};

/**
 * チュートリアル1項目分の静的な定義です。進行状態（確認済み・完了済み）は持たず、SaveGameのIDと照合して判定します。
 * Gameplayの成立判定（捕獲・解放・装備など）は既存の正本と通知を使い、ここへ条件を書き込みません。
 */
USTRUCT(BlueprintType)
struct REBOARGETCH_API FBoarTutorialDefinition
{
	GENERATED_BODY()

	/** 保存にも使う安定したID（例：Tutorial.Stage01.UseNet）。変えると既存セーブの確認済み情報と結び付かなくなります。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tutorial")
	FName TutorialId;

	/** A：操作ガイド／B：CRT通信／C：Menu強調。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tutorial")
	EBoarTutorialPresentation Presentation = EBoarTutorialPresentation::Communication;

	/**
	 * 表示する説明文。ボタン名は書かず、InputActionから現在のMappingで解決して表示します。
	 * 本文中の {Input} は、その解決した入力表記に置き換わります（このときは本文の横の入力チップを出しません）。
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tutorial", meta = (MultiLine = "true"))
	FText Message;

	/** 説明する操作の入力Action。表示側がEnhanced Inputの現在のMappingと使用デバイスからアイコンを決めます。無ければ入力表示なし。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tutorial")
	TObjectPtr<UInputAction> InputAction;

	/** 表示待ちが重なったときの優先度。大きいほど先に表示し、同じ値なら要求を受け付けた順です。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tutorial")
	int32 Priority = 0;

	/** 読んでいる間Gameplayを止める停止型か。停止はUIFlowの停止理由（Tutorial）として表示側が取得・解放します。MenuFocusでは使いません。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tutorial")
	bool bPausesGameplay = false;

	/**
	 * 停止型の説明から引き継ぐ画面。停止理由はPauseへ途切れずに引き継ぎます。
	 * 確認型（Confirm）：確認入力で閉じた後に開きます。説明は閉じた時点で確認済みです（画面を開けなかった場合も、閉じたこと自体は確認として扱います）。
	 * 実践型（Practice）：OpenPauseMenuだけ。確認入力を出さず、実際のPause入力でPause Menuが開いたら実践完了です（InputActionにPauseを設定）。
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tutorial",
		meta = (EditCondition = "bPausesGameplay && Completion != EBoarTutorialCompletion::Timed"))
	EBoarTutorialConfirmAction AfterConfirm = EBoarTutorialConfirmAction::None;

	/** 正常終了の方式。確認済み（Confirm・Timed）と実践完了（Practice）のどちらを記録するかを決めます。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tutorial")
	EBoarTutorialCompletion Completion = EBoarTutorialCompletion::Confirm;

	/**
	 * Timed：表示時間。表示し終えたら正常終了（確認済み）。0なら本文の長さから表示側が決めます（Presenterの読む時間の設定）。
	 * Practice：表示を下げるまでの時間。時間で下げても実践完了にはしません（0なら成功するまで出し続けます）。
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tutorial",
		meta = (ClampMin = "0.0", Units = "s", EditCondition = "Completion != EBoarTutorialCompletion::Confirm"))
	float DisplayDuration = 0.f;

	/** 説明を出してよい場所の区分。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tutorial")
	EBoarTutorialScope Scope = EBoarTutorialScope::Anywhere;

	/** Stageなら対象のStageId、FacilityならLevel名。Noneなら区分内のどこでも出せます（Anywhereでは使いません）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tutorial",
		meta = (EditCondition = "Scope != EBoarTutorialScope::Anywhere"))
	FName ScopeId;

	/**
	 * MenuFocusで強調する対象の名前（例：Pause.Loadout）。開いているMenuが同じ名前で対象Widgetを登録している間だけ表示します。
	 * 座標ではなく登録されたWidgetの現在の位置を追うので、Menuの配置変更・再構築に追従します。
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tutorial",
		meta = (EditCondition = "Presentation == EBoarTutorialPresentation::MenuFocus"))
	FName FocusTargetId;

	/** 定義として使える内容か（ID・文言・強調対象）。使えない定義の表示要求は受け付けません。 */
	bool IsUsable() const;
};
