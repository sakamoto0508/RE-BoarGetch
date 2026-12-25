#pragma once

#include "CoreMinimal.h"
#include "BoarLoadoutTexts.generated.h"

/**
 * 装備画面に出す文の一式。WBP_GadgetLoadout_CRTのClass Defaults（Text）で調整し、どの文を出すかの判断はPresenterが行います。
 * {0} などは実行時の値に置き換わります。ガジェット固有の文（名前・役割・説明）はガジェット定義が持ちます。
 */
USTRUCT()
struct REBOARGETCH_API FBoarLoadoutTexts
{
	GENERATED_BODY()

	/** Gadget Labで開いたときの見出し。 */
	UPROPERTY(EditAnywhere, Category = "Heading")
	FText HeadingLab = NSLOCTEXT("BoarLoadoutWidget", "HeadingLab", "ガジェットギア研究所");

	/** Pauseから開いたときの見出し。 */
	UPROPERTY(EditAnywhere, Category = "Heading")
	FText HeadingPause = NSLOCTEXT("BoarLoadoutWidget", "HeadingPause", "ガジェットギア装備");

	/** Gadget Labの操作ガイド。{0}=前のタブ、{1}=次のタブ、{2}=決定、{3}=戻るの入力表記。 */
	UPROPERTY(EditAnywhere, Category = "Heading")
	FText GuideLab = NSLOCTEXT("BoarLoadoutWidget", "GuideLab", "{0} / {1}  タブ切替      {2}  決定      {3}  戻る");

	/** Pauseの操作ガイド。{0}=決定、{1}=戻るの入力表記。 */
	UPROPERTY(EditAnywhere, Category = "Heading")
	FText GuidePause = NSLOCTEXT("BoarLoadoutWidget", "GuidePause", "{0}  決定      {1}  戻る");

	/** キーボードの「前のタブ」の入力表記。{0}=Shift、{1}=Tabの表記。 */
	UPROPERTY(EditAnywhere, Category = "Heading")
	FText ShiftTab = NSLOCTEXT("BoarLoadoutWidget", "ShiftTab", "{0}+{1}");

	/** 装備・進行の情報を取得できず、画面を使えないときの文。 */
	UPROPERTY(EditAnywhere, Category = "Heading")
	FText Unavailable = NSLOCTEXT("BoarLoadoutWidget", "Unavailable", "装備情報を取得できません。戻ってから開き直してください。");

	/** 装備タブの名前。 */
	UPROPERTY(EditAnywhere, Category = "Tab")
	FText LabModeEquip = NSLOCTEXT("BoarLoadoutPresenter", "LabModeEquip", "装備");

	/** 解放タブの名前。 */
	UPROPERTY(EditAnywhere, Category = "Tab")
	FText LabModeUnlock = NSLOCTEXT("BoarLoadoutPresenter", "LabModeUnlock", "解放");

	/** 試用タブの名前。 */
	UPROPERTY(EditAnywhere, Category = "Tab")
	FText LabModeTest = NSLOCTEXT("BoarLoadoutPresenter", "LabModeTest", "試用");

	/** 装備タブを開いたときの案内。 */
	UPROPERTY(EditAnywhere, Category = "Tab")
	FText LabStatusEquip = NSLOCTEXT("BoarLoadoutPresenter", "LabStatusEquip", "スロットを決定し、装備候補を選んでください。");

	/** 解放タブを開いたときの案内。 */
	UPROPERTY(EditAnywhere, Category = "Tab")
	FText LabStatusUnlock = NSLOCTEXT("BoarLoadoutPresenter", "LabStatusUnlock", "解放するガジェットを選んでください。");

	/** 試用タブを開いたときの案内。 */
	UPROPERTY(EditAnywhere, Category = "Tab")
	FText LabStatusTest = NSLOCTEXT("BoarLoadoutPresenter", "LabStatusTest", "試用するガジェット（Test対象）を選んでください。");

	/** 装備の候補一覧の見出し。 */
	UPROPERTY(EditAnywhere, Category = "List")
	FText CaptionEquip = NSLOCTEXT("BoarLoadoutPresenter", "CaptionEquip", "装備候補");

	/** 解放の一覧の見出し。 */
	UPROPERTY(EditAnywhere, Category = "List")
	FText CaptionUnlock = NSLOCTEXT("BoarLoadoutPresenter", "CaptionUnlock", "ガジェット一覧");

	/** 試用の候補一覧の見出し。 */
	UPROPERTY(EditAnywhere, Category = "List")
	FText CaptionTest = NSLOCTEXT("BoarLoadoutPresenter", "CaptionTest", "Test対象の候補");

	/** 解放タブの左列の見出し。 */
	UPROPERTY(EditAnywhere, Category = "List")
	FText InfoTitleUnlock = NSLOCTEXT("BoarLoadoutPresenter", "InfoTitleUnlock", "累計ギアチップ");

	/** 解放タブの左列の本文。{0}=累計ギアチップ。 */
	UPROPERTY(EditAnywhere, Category = "List", meta = (MultiLine = "true"))
	FText InfoBodyUnlock = NSLOCTEXT("BoarLoadoutPresenter", "InfoBodyUnlock", "{0} 枚\n\n必要な枚数に届いたガジェットを解放できます。解放してもギアチップは減りません。");

	/** 試用タブの左列の見出し。 */
	UPROPERTY(EditAnywhere, Category = "List")
	FText InfoTitleTest = NSLOCTEXT("BoarLoadoutPresenter", "InfoTitleTest", "現在のTest対象");

	/** 試用タブの左列の本文。{0}=現在のTest対象の名前。 */
	UPROPERTY(EditAnywhere, Category = "List", meta = (MultiLine = "true"))
	FText InfoBodyTest = NSLOCTEXT("BoarLoadoutPresenter", "InfoBodyTest", "{0}\n\nTest対象は装備とは別の設定です。選んだ後、Test Portalへ入ると試用できます。");

	/** 試用タブで、左列に試用プレビューを出しているときの見出し。 */
	UPROPERTY(EditAnywhere, Category = "List")
	FText InfoTitlePreview = NSLOCTEXT("BoarLoadoutPresenter", "InfoTitlePreview", "試用プレビュー");

	/** 試用プレビューの下に出す1行の案内。 */
	UPROPERTY(EditAnywhere, Category = "List")
	FText PreviewCaption = NSLOCTEXT("BoarLoadoutPresenter", "PreviewCaption", "決定してTest Portalへ入ると試用できます");

	/** 解放タブで、左列にガジェットの映像を出しているときの見出し。 */
	UPROPERTY(EditAnywhere, Category = "List")
	FText InfoTitleUnlockPreview = NSLOCTEXT("BoarLoadoutPresenter", "InfoTitleUnlockPreview", "ガジェットの実演");

	/** 解放するまで、映像の代わりに出す砂嵐の上の文字。 */
	UPROPERTY(EditAnywhere, Category = "List")
	FText PreviewNoSignal = NSLOCTEXT("BoarLoadoutPresenter", "PreviewNoSignal", "NO SIGNAL");

	/** 解放タブの映像の下に出す枚数（未解放）。{0}=累計ギアチップ、{1}=必要枚数。 */
	UPROPERTY(EditAnywhere, Category = "List")
	FText UnlockPreviewCaption = NSLOCTEXT("BoarLoadoutPresenter", "UnlockPreviewCaption", "ギアチップ  所持 {0} ／ 必要 {1} 枚");

	/** 解放タブの映像の下に出す枚数（解放済み）。{0}=累計ギアチップ。 */
	UPROPERTY(EditAnywhere, Category = "List")
	FText UnlockPreviewCaptionDone = NSLOCTEXT("BoarLoadoutPresenter", "UnlockPreviewCaptionDone", "所持ギアチップ {0} 枚");

	/** Test対象を選んでいないときに、名前の代わりに出す文。 */
	UPROPERTY(EditAnywhere, Category = "List")
	FText NoTestTarget = NSLOCTEXT("BoarLoadoutPresenter", "NoTestTarget", "未選択");

	/** 空のスロット・空の候補の名前。 */
	UPROPERTY(EditAnywhere, Category = "Slot")
	FText EmptySlotName = NSLOCTEXT("BoarLoadoutPresenter", "EmptySlotName", "― 空き ―");

	/** ガジェット定義に表示名が無いときの名前。 */
	UPROPERTY(EditAnywhere, Category = "Slot")
	FText UnnamedGadget = NSLOCTEXT("BoarLoadoutPresenter", "UnnamedGadget", "名称未設定");

	/** 空のスロット・空の候補の説明。 */
	UPROPERTY(EditAnywhere, Category = "Slot")
	FText EmptySlotDescription = NSLOCTEXT("BoarLoadoutPresenter", "EmptySlotDescription", "このスロットには何も装備しません。");

	/** 装備枠の行。{0}=スロット番号、{1}=方向の記号、{2}=装備中のガジェット名。 */
	UPROPERTY(EditAnywhere, Category = "Slot")
	FText SlotLabel = NSLOCTEXT("BoarLoadoutPresenter", "SlotLabel", "Slot {0} {1}   {2}");

	/** 装備枠の行に出す方向の記号。上（スロット1）。 */
	UPROPERTY(EditAnywhere, Category = "Slot")
	FText SlotDirectionUp = NSLOCTEXT("BoarLoadoutPresenter", "SlotDirectionUp", "↑");

	/** 装備枠の行に出す方向の記号。左（スロット2）。 */
	UPROPERTY(EditAnywhere, Category = "Slot")
	FText SlotDirectionLeft = NSLOCTEXT("BoarLoadoutPresenter", "SlotDirectionLeft", "←");

	/** 装備枠の行に出す方向の記号。右（スロット3）。 */
	UPROPERTY(EditAnywhere, Category = "Slot")
	FText SlotDirectionRight = NSLOCTEXT("BoarLoadoutPresenter", "SlotDirectionRight", "→");

	/** 装備枠の行に出す方向の記号。下（スロット4）。 */
	UPROPERTY(EditAnywhere, Category = "Slot")
	FText SlotDirectionDown = NSLOCTEXT("BoarLoadoutPresenter", "SlotDirectionDown", "↓");

	/** 装備枠の状態（装備あり）。{0}=スロット番号。 */
	UPROPERTY(EditAnywhere, Category = "Slot")
	FText SlotState = NSLOCTEXT("BoarLoadoutPresenter", "SlotState", "Slot {0} に装備中");

	/** 装備枠の状態（空き）。{0}=スロット番号。 */
	UPROPERTY(EditAnywhere, Category = "Slot")
	FText SlotEmptyState = NSLOCTEXT("BoarLoadoutPresenter", "SlotEmptyState", "Slot {0} は空きです");

	/** 装備中のスロット番号を並べるときの区切り。 */
	UPROPERTY(EditAnywhere, Category = "Slot")
	FText SlotNumberSeparator = NSLOCTEXT("BoarLoadoutPresenter", "SlotNumberSeparator", "・");

	/** 一覧の行（解放済み）。{0}=ガジェット名。 */
	UPROPERTY(EditAnywhere, Category = "Unlock")
	FText UnlockRowDone = NSLOCTEXT("BoarLoadoutPresenter", "UnlockRowDone", "{0}   解放済み");

	/** 一覧の行（解放できる）。{0}=ガジェット名。 */
	UPROPERTY(EditAnywhere, Category = "Unlock")
	FText UnlockRowReady = NSLOCTEXT("BoarLoadoutPresenter", "UnlockRowReady", "{0}   解放できます");

	/** 一覧の行（条件未達成）。{0}=ガジェット名、{1}=累計ギアチップ、{2}=必要枚数。 */
	UPROPERTY(EditAnywhere, Category = "Unlock")
	FText UnlockRowLocked = NSLOCTEXT("BoarLoadoutPresenter", "UnlockRowLocked", "{0}   LOCK  {1}/{2}");

	/** 紹介画像の状態ラベル（解放済み）。 */
	UPROPERTY(EditAnywhere, Category = "Unlock")
	FText BadgeUnlocked = NSLOCTEXT("BoarLoadoutPresenter", "BadgeUnlocked", "解放済み");

	/** 紹介画像の状態ラベル（解放できる）。 */
	UPROPERTY(EditAnywhere, Category = "Unlock")
	FText BadgeUnlockable = NSLOCTEXT("BoarLoadoutPresenter", "BadgeUnlockable", "解放可能");

	/** 紹介画像の状態ラベル（条件未達成）。 */
	UPROPERTY(EditAnywhere, Category = "Unlock")
	FText BadgeLocked = NSLOCTEXT("BoarLoadoutPresenter", "BadgeLocked", "未解放");

	/** 詳細欄の解放条件（解放済み）。 */
	UPROPERTY(EditAnywhere, Category = "Unlock")
	FText RequirementUnlocked = NSLOCTEXT("BoarLoadoutPresenter", "RequirementUnlocked", "解放済み ― 装備タブで装備、試用タブで試せます。");

	/** 詳細欄の解放条件（解放できる）。{0}=必要枚数、{1}=累計ギアチップ。 */
	UPROPERTY(EditAnywhere, Category = "Unlock")
	FText RequirementMet = NSLOCTEXT("BoarLoadoutPresenter", "RequirementMet", "解放可能 ― ギアチップ {1} ／ 必要 {0}枚。決定で解放します（ギアチップは減りません）。");

	/** 詳細欄の解放条件（条件未達成）。{0}=必要枚数、{1}=累計ギアチップ、{2}=足りない枚数。 */
	UPROPERTY(EditAnywhere, Category = "Unlock")
	FText RequirementUnmet = NSLOCTEXT("BoarLoadoutPresenter", "RequirementUnmet", "未解放 ― ギアチップ {1} ／ 必要 {0}枚（あと {2}枚）。ステージでギアチップを集めよう。");

	/** 解放済みのガジェットを決定したときの結果。{0}=ガジェット名。 */
	UPROPERTY(EditAnywhere, Category = "Unlock")
	FText UnlockAlready = NSLOCTEXT("BoarLoadoutPresenter", "UnlockAlready", "{0}は解放済みです。");

	/** ギアチップが足りないときの結果。{0}=累計ギアチップ、{1}=必要枚数。 */
	UPROPERTY(EditAnywhere, Category = "Unlock")
	FText UnlockNotEnough = NSLOCTEXT("BoarLoadoutPresenter", "UnlockNotEnough", "ギアチップが足りません（累計 {0} ／ 必要 {1}）。");

	/** 解放と保存に成功したときの結果。{0}=ガジェット名。 */
	UPROPERTY(EditAnywhere, Category = "Unlock")
	FText UnlockSaved = NSLOCTEXT("BoarLoadoutPresenter", "UnlockSaved", "{0}を解放・保存しました。ギアチップは減りません。");

	/** 解放を保存できなかったときの結果。 */
	UPROPERTY(EditAnywhere, Category = "Unlock")
	FText UnlockSaveFailed = NSLOCTEXT("BoarLoadoutPresenter", "UnlockSaveFailed", "解放を保存できませんでした。もう一度決定すると再試行します。");

	/** Test対象を解除する行。 */
	UPROPERTY(EditAnywhere, Category = "Test")
	FText ClearTestTarget = NSLOCTEXT("BoarLoadoutPresenter", "ClearTestTarget", "Test対象を解除");

	/** 現在のTest対象の行。{0}=ガジェット名。 */
	UPROPERTY(EditAnywhere, Category = "Test")
	FText TestRowCurrent = NSLOCTEXT("BoarLoadoutPresenter", "TestRowCurrent", "{0}   現在のTest対象");

	/** 解除の行の状態。 */
	UPROPERTY(EditAnywhere, Category = "Test")
	FText TestClearState = NSLOCTEXT("BoarLoadoutPresenter", "TestClearState", "Test対象を選んでいない状態に戻します。");

	/** 現在のTest対象の状態。 */
	UPROPERTY(EditAnywhere, Category = "Test")
	FText TestCurrentState = NSLOCTEXT("BoarLoadoutPresenter", "TestCurrentState", "現在のTest対象です。Test Portalから試用できます。");

	/** 専用のTest Levelが無いガジェットの状態。 */
	UPROPERTY(EditAnywhere, Category = "Test")
	FText TestNoLevelState = NSLOCTEXT("BoarLoadoutPresenter", "TestNoLevelState", "決定でTest対象にします（専用のTest Levelは未登録です）。");

	/** Test対象に選べるガジェットの状態。 */
	UPROPERTY(EditAnywhere, Category = "Test")
	FText TestPickState = NSLOCTEXT("BoarLoadoutPresenter", "TestPickState", "決定でTest対象にします。装備の設定は変わりません。");

	/** 解除の行の説明。 */
	UPROPERTY(EditAnywhere, Category = "Test")
	FText TestClearDescription = NSLOCTEXT("BoarLoadoutPresenter", "TestClearDescription", "Test Portalは、Test対象を選ぶまで開きません。");

	/** 未解放のためTest対象にできないときの結果。 */
	UPROPERTY(EditAnywhere, Category = "Test")
	FText TestLocked = NSLOCTEXT("BoarLoadoutPresenter", "TestLocked", "未解放のガジェットはTestできません。");

	/** Test対象を解除したときの結果。 */
	UPROPERTY(EditAnywhere, Category = "Test")
	FText TestCleared = NSLOCTEXT("BoarLoadoutPresenter", "TestCleared", "Test対象を解除しました。");

	/** Test対象に選んだが、専用のTest Levelが無いときの結果。 */
	UPROPERTY(EditAnywhere, Category = "Test")
	FText TestSelectedNoLevel = NSLOCTEXT("BoarLoadoutPresenter", "TestSelectedNoLevel", "Test対象を選択しました。専用のTest Levelは未登録です。");

	/** Test対象に選んだときの結果。 */
	UPROPERTY(EditAnywhere, Category = "Test")
	FText TestSelected = NSLOCTEXT("BoarLoadoutPresenter", "TestSelected", "Test対象を選択しました。画面を閉じてTest Portalへ進んでください。");

	/** スロットを空にする行。 */
	UPROPERTY(EditAnywhere, Category = "Equip")
	FText ClearSlot = NSLOCTEXT("BoarLoadoutPresenter", "ClearSlot", "スロットを空にする");

	/** 装備中のガジェットの行。{0}=ガジェット名、{1}=スロット番号の一覧。 */
	UPROPERTY(EditAnywhere, Category = "Equip")
	FText EquipRowEquipped = NSLOCTEXT("BoarLoadoutPresenter", "EquipRowEquipped", "{0}   装備中 {1}");

	/** スロットを空にする行の状態。 */
	UPROPERTY(EditAnywhere, Category = "Equip")
	FText ClearSlotState = NSLOCTEXT("BoarLoadoutPresenter", "ClearSlotState", "選んだスロットを空きにします。");

	/** どのスロットにも装備していないときの状態。 */
	UPROPERTY(EditAnywhere, Category = "Equip")
	FText NotEquippedState = NSLOCTEXT("BoarLoadoutPresenter", "NotEquippedState", "未装備");

	/** 装備中のときの状態。{0}=スロット番号の一覧。 */
	UPROPERTY(EditAnywhere, Category = "Equip")
	FText EquippedState = NSLOCTEXT("BoarLoadoutPresenter", "EquippedState", "装備中：Slot {0}");

	/** スロットを決定した後の案内。{0}=スロット番号。 */
	UPROPERTY(EditAnywhere, Category = "Equip")
	FText ChooseCandidateForSlot = NSLOCTEXT("BoarLoadoutWidget", "ChooseCandidateForSlot", "Slot {0} に装備するガジェットを選んでください。");

	/** 候補を先に選んだときの、スロット選択の案内。 */
	UPROPERTY(EditAnywhere, Category = "Equip")
	FText ChooseTargetSlot = NSLOCTEXT("BoarLoadoutPresenter", "ChooseTargetSlot", "装備するスロットを選んでください。");

	/** 未解放のため装備できないときの結果。 */
	UPROPERTY(EditAnywhere, Category = "Equip")
	FText EquipLocked = NSLOCTEXT("BoarLoadoutPresenter", "EquipLocked", "未解放のガジェットは装備できません。Gadget Labで解放してください。");

	/** 装備を変更できなかったときの結果。 */
	UPROPERTY(EditAnywhere, Category = "Equip")
	FText EquipFailed = NSLOCTEXT("BoarLoadoutPresenter", "EquipFailed", "装備を変更できませんでした。");

	/** Test用の装備を変更したときの結果（保存しない）。 */
	UPROPERTY(EditAnywhere, Category = "Equip")
	FText EquipTemporary = NSLOCTEXT("BoarLoadoutPresenter", "EquipTemporary", "Test用の装備を変更しました。通常の装備設定は維持されます。");

	/** 装備の変更と保存に成功したときの結果。 */
	UPROPERTY(EditAnywhere, Category = "Equip")
	FText EquipSaved = NSLOCTEXT("BoarLoadoutPresenter", "EquipSaved", "装備を変更・保存しました。");

	/** 装備は変わったが保存できなかったときの結果。 */
	UPROPERTY(EditAnywhere, Category = "Equip")
	FText EquipSaveFailed = NSLOCTEXT("BoarLoadoutPresenter", "EquipSaveFailed", "装備は変更されましたが保存に失敗しました。同じ候補を選ぶと再試行します。");
};
