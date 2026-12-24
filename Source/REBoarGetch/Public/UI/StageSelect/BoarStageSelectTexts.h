#pragma once

#include "CoreMinimal.h"
#include "BoarStageSelectTexts.generated.h"

/**
 * ステージ選択に出す文の一式。WBP_LobbyStageSelect_CRTのClass Defaults（Text）で調整し、どの文を出すかの判断はPresenterとViewが行います。
 * {0} などは実行時の値に置き換わります。ステージ固有の文（名前・説明）はStageConfigが持ちます。
 */
USTRUCT()
struct REBOARGETCH_API FBoarStageSelectTexts
{
	GENERATED_BODY()

	/** 未解放のステージの状態。 */
	UPROPERTY(EditAnywhere, Category = "Status")
	FText Locked = NSLOCTEXT("StageSelect", "Locked", "LOCKED");

	/** クリア済みのステージの状態。 */
	UPROPERTY(EditAnywhere, Category = "Status")
	FText Clear = NSLOCTEXT("StageSelect", "Clear", "CLEAR");

	/** 解放済みで、まだクリアしていないステージの状態。 */
	UPROPERTY(EditAnywhere, Category = "Status")
	FText NotClear = NSLOCTEXT("StageSelect", "NotClear", "未クリア");

	/** 選べるステージが1つも無いときの状態。 */
	UPROPERTY(EditAnywhere, Category = "Status")
	FText NoStage = NSLOCTEXT("StageSelect", "NoStage", "選択できるステージがありません");

	/** 遷移先のLevelが設定されていないステージの状態。 */
	UPROPERTY(EditAnywhere, Category = "Status")
	FText NoLevel = NSLOCTEXT("StageSelect", "NoLevel", "出発先未登録");

	/** 一覧の項目。{0}=ステージ名、{1}=状態。 */
	UPROPERTY(EditAnywhere, Category = "List", meta = (MultiLine = "true"))
	FText Entry = NSLOCTEXT("StageSelect", "Entry", "{0}\n{1}");

	/** 未解放のステージで、名前の代わりに出す文。 */
	UPROPERTY(EditAnywhere, Category = "List")
	FText HiddenName = NSLOCTEXT("StageSelect", "HiddenName", "???");

	/** ギアチップと図鑑の進捗。{0}=取得数、{1}=総数。 */
	UPROPERTY(EditAnywhere, Category = "Progress")
	FText Count = NSLOCTEXT("StageSelect", "Count", "{0} / {1}");

	/** 進捗のまとめ。{0}=ギアチップの取得数、{1}=ギアチップの総数、{2}=図鑑の進捗。 */
	UPROPERTY(EditAnywhere, Category = "Progress", meta = (MultiLine = "true"))
	FText Progress = NSLOCTEXT("StageSelect", "Progress", "ギアチップ：{0} / {1}\n図鑑：{2}");

	/** 個体データが無いステージで、図鑑の進捗の代わりに出す文。 */
	UPROPERTY(EditAnywhere, Category = "Progress")
	FText NoIndividuals = NSLOCTEXT("StageSelect", "NoIndividuals", "個体データ未登録");

	/** 未解放などで数値を出せない欄に出す文。 */
	UPROPERTY(EditAnywhere, Category = "Progress")
	FText NoValue = NSLOCTEXT("StageSelect", "NoValue", "—");
};
