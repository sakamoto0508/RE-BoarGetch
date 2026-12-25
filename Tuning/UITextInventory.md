# CSV化されていない表示テキストの一覧

2026-12-25に、読み取りだけで調べた結果です。`UITexts.csv`に入っている文章（チュートリアル、目的表示、ステージ、ボア図鑑、ガジェットの99件）は含みません。

| 置き場所 | 件数 | 編集頻度の見込み | String Tableへ移す価値 |
|---|---|---|---|
| 1. C++の既定値 | 196 | 装備画面は中、ほかは低～中 | 装備画面（`BoarLoadoutTexts`）は高。ほかは中～低 |
| 2. WBPに直接入力 | 190（うち82はC++が参照） | 低～中 | 設定・Pause・確認画面は高。ほかは中～低 |
| 3. WBPの配列（操作一覧） | 13 | 中 | 中 |
| 4. BPとレベル | 17 | 低 | 低 |

編集頻度と価値は、文章の重複、画面の変わりやすさ、翻訳の必要性から付けた**見込み**です。実際の編集回数を数えたものではありません。

## 移すならこの順番

1. **装備画面**（`BoarLoadoutTexts`、67件）。1か所にまとまっていて、ガジェットの追加時に直しやすくなる
2. **設定・Pause・確認画面のボタンと見出し**。「戻る」「設定」「操作一覧」など、同じ文章が複数のWBPに別々に入っている
3. **図鑑、リザルト、展示、ステージ選択**。画面ごとの既定値なので、今の方法でも困りにくい

記号だけの文章（`—`、`/`、`{0} / {1}`など）と施設の英字表記は、移す利点が小さいため後回しで構いません。

## 1. C++に書かれた文章

ここにあるのは既定値です。各見出しに「Class Defaultsで編集できる」「Project Settingsで編集できる」とあるものは、コードを変えずにEditorで上書きできます。⏎は改行、␠は前後の空白です。

### Core/BoarGadgetTrialGameMode.h（2件）

編集頻度：中／String Tableへ移す価値：中（ガジェットごとに増える見込み）

| 行 | 名前 | 文章 |
|---|---|---|
| 53 | CompletedHeader | TEST COMPLETE |
| 57 | CompletedMessage | ボアレーダーの試用完了！⏎ポータルからガジェットラボへ戻ろう。 |

### Stage/GadgetCollectionPod.h（4件）

編集頻度：低／String Tableへ移す価値：低（施設の短い表記。BPのClass Defaultsで編集できる）

| 行 | 名前 | 文章 |
|---|---|---|
| 78 | StatusFormat | {0} / {1} |
| 82 | UnlockedText | UNLOCKED |
| 86 | LockedText | LOCKED |
| 90 | UnregisteredText | UNREGISTERED |

### Stage/HubPortal.h（6件）

編集頻度：低／String Tableへ移す価値：低（施設の短い表記。BPのClass Defaultsで編集できる）

| 行 | 名前 | 文章 |
|---|---|---|
| 128 | GadgetLabelFormat | {0}  {1} |
| 132 | GadgetReadyText | READY |
| 136 | GadgetLockedText | LOCKED |
| 140 | TestTargetFormat | TEST : {0}{1} |
| 144 | TestLevelMissingText | ␠- Level未登録 |
| 148 | SelectTestTargetText | SELECT GADGET TO TEST |

### Stage/NetPracticeBoar.h（2件）

編集頻度：低／String Tableへ移す価値：低（施設の短い表記。BPのClass Defaultsで編集できる）

| 行 | 名前 | 文章 |
|---|---|---|
| 22 | ReadyText | NET TARGET |
| 26 | CapturedText | CAPTURE OK |

### Stage/StageEntrance.h（4件）

編集頻度：低／String Tableへ移す価値：中（保存エラーの案内。翻訳の対象）

| 行 | 名前 | 文章 |
|---|---|---|
| 100 | UnreadableSaveBackedUpText | 読み込めないセーブデータを「{0}」として退避し、新しい記録で始めます。 |
| 104 | SaveFailedText | 保存に失敗しました。出発を選んで再試行してください。 |
| 108 | UnreadableSaveLockedText | セーブデータを読み込めず退避もできないため、記録を守るために出発を止めています。 |
| 112 | NoProgressText | 進行データを取得できません。 |

### UI/Common/BoarUITextSettings.h（8件）

編集頻度：低／String Tableへ移す価値：中（複数の画面で共用。Project Settings「Boar UI Text」で編集できる）

| 行 | 名前 | 文章 |
|---|---|---|
| 28 | Unregistered | 未登録 |
| 32 | PhotoUnregistered | 写真未登録 |
| 44 | ArrowKeysLabel | 矢印キー |
| 48 | DPadLabel | 方向キー |
| 52 | ChordFormat | {0} + {1} |
| 56 | KeySeparator | ␠/␠ |
| 60 | UnassignedKeyLabel | 未設定 |
| 64 | InvalidKeyLabel | ? |

### UI/Facility/BoarArchiveSelectionWidget.h（12件）

編集頻度：低～中／String Tableへ移す価値：中（WBPのClass Defaultsで編集できる）

| 行 | 名前 | 文章 |
|---|---|---|
| 37 | EmptySlotText | EMPTY |
| 41 | SlotBadgeFormat | 展示{0} |
| 45 | DisplayBadgeFormat | DISPLAY {0} |
| 49 | ChoosePromptText | ボアを選び、展示に設定してください。 |
| 53 | NoCandidatesText | 捕獲済みのボアがいません |
| 57 | SelectPromptText | ボアを選択してください |
| 61 | DetailFormat | {0}⏎種類：{1}⏎初捕獲Stage：{2} |
| 65 | DetailDescriptionFormat | {0}⏎{1} |
| 69 | DetailMissingFormat | {0}⏎個体情報未登録 |
| 73 | AlreadyDisplayedText | この枠には選択中のボアが展示されています。 |
| 77 | SavedText | 展示を更新・保存しました。 |
| 81 | SaveFailedText | 保存できませんでした。展示は変更されていません。 |

### UI/Facility/BoarEncyclopediaWidget.h（7件）

編集頻度：低～中／String Tableへ移す価値：中（WBPのClass Defaultsで編集できる）

| 行 | 名前 | 文章 |
|---|---|---|
| 39 | RowFormat | {0}  /  {1} |
| 43 | EmptyListText | 図鑑データはまだ登録されていません |
| 47 | ProgressFormat | 捕獲済み {0} / {1} |
| 51 | HiddenDetailFormat | 出現Stage：{0}⏎⏎名前：???⏎種類：???⏎⏎説明：???⏎特徴：??? |
| 55 | DetailFormat | {0}⏎種類：{1} / 捕獲済み⏎初捕獲Stage：{2}⏎⏎{3}⏎⏎特徴：{4} |
| 59 | HiddenNameText | ??? |
| 63 | TypeProgressFormat | {0}  {1} / {2} |

### UI/Facility/BoarLoadoutTexts.h（67件）

編集頻度：中／String Tableへ移す価値：高（ガジェットの追加や導線の調整で一緒に直す文章が67件まとまっている）

| 行 | 名前 | 文章 |
|---|---|---|
| 17 | HeadingLab | ガジェットギア研究所 |
| 21 | HeadingPause | ガジェットギア装備 |
| 25 | GuideLab | {0} / {1}  タブ切替      {2}  決定      {3}  戻る |
| 29 | GuidePause | {0}  決定      {1}  戻る |
| 33 | ShiftTab | {0}+{1} |
| 37 | Unavailable | 装備情報を取得できません。戻ってから開き直してください。 |
| 41 | LabModeEquip | 装備 |
| 45 | LabModeUnlock | 解放 |
| 49 | LabModeTest | 試用 |
| 53 | LabStatusEquip | スロットを決定し、装備候補を選んでください。 |
| 57 | LabStatusUnlock | 解放するガジェットを選んでください。 |
| 61 | LabStatusTest | 試用するガジェット（Test対象）を選んでください。 |
| 65 | CaptionEquip | 装備候補 |
| 69 | CaptionUnlock | ガジェット一覧 |
| 73 | CaptionTest | Test対象の候補 |
| 77 | InfoTitleUnlock | 累計ギアチップ |
| 81 | InfoBodyUnlock | {0} 枚⏎⏎必要な枚数に届いたガジェットを解放できます。解放してもギアチップは減りません。 |
| 85 | InfoTitleTest | 現在のTest対象 |
| 89 | InfoBodyTest | {0}⏎⏎Test対象は装備とは別の設定です。選んだ後、Test Portalへ入ると試用できます。 |
| 93 | NoTestTarget | 未選択 |
| 97 | EmptySlotName | ― 空き ― |
| 101 | UnnamedGadget | 名称未設定 |
| 105 | EmptySlotDescription | このスロットには何も装備しません。 |
| 109 | SlotLabel | Slot {0} {1}   {2} |
| 113 | SlotDirectionUp | ↑ |
| 117 | SlotDirectionLeft | ← |
| 121 | SlotDirectionRight | → |
| 125 | SlotDirectionDown | ↓ |
| 129 | SlotState | Slot {0} に装備中 |
| 133 | SlotEmptyState | Slot {0} は空きです |
| 137 | SlotNumberSeparator | ・ |
| 141 | UnlockRowDone | {0}   解放済み |
| 145 | UnlockRowReady | {0}   解放できます |
| 149 | UnlockRowLocked | {0}   LOCK  {1}/{2} |
| 153 | BadgeUnlocked | 解放済み |
| 157 | BadgeUnlockable | 解放可能 |
| 161 | BadgeLocked | 未解放 |
| 165 | RequirementUnlocked | 解放済み ― 装備タブで装備、試用タブで試せます。 |
| 169 | RequirementMet | 解放可能 ― ギアチップ {1} ／ 必要 {0}枚。決定で解放します（ギアチップは減りません）。 |
| 173 | RequirementUnmet | 未解放 ― ギアチップ {1} ／ 必要 {0}枚（あと {2}枚）。ステージでギアチップを集めよう。 |
| 177 | UnlockAlready | {0}は解放済みです。 |
| 181 | UnlockNotEnough | ギアチップが足りません（累計 {0} ／ 必要 {1}）。 |
| 185 | UnlockSaved | {0}を解放・保存しました。ギアチップは減りません。 |
| 189 | UnlockSaveFailed | 解放を保存できませんでした。もう一度決定すると再試行します。 |
| 193 | ClearTestTarget | Test対象を解除 |
| 197 | TestRowCurrent | {0}   現在のTest対象 |
| 201 | TestClearState | Test対象を選んでいない状態に戻します。 |
| 205 | TestCurrentState | 現在のTest対象です。Test Portalから試用できます。 |
| 209 | TestNoLevelState | 決定でTest対象にします（専用のTest Levelは未登録です）。 |
| 213 | TestPickState | 決定でTest対象にします。装備の設定は変わりません。 |
| 217 | TestClearDescription | Test Portalは、Test対象を選ぶまで開きません。 |
| 221 | TestLocked | 未解放のガジェットはTestできません。 |
| 225 | TestCleared | Test対象を解除しました。 |
| 229 | TestSelectedNoLevel | Test対象を選択しました。専用のTest Levelは未登録です。 |
| 233 | TestSelected | Test対象を選択しました。画面を閉じてTest Portalへ進んでください。 |
| 237 | ClearSlot | スロットを空にする |
| 241 | EquipRowEquipped | {0}   装備中 {1} |
| 245 | ClearSlotState | 選んだスロットを空きにします。 |
| 249 | NotEquippedState | 未装備 |
| 253 | EquippedState | 装備中：Slot {0} |
| 257 | ChooseCandidateForSlot | Slot {0} に装備するガジェットを選んでください。 |
| 261 | ChooseTargetSlot | 装備するスロットを選んでください。 |
| 265 | EquipLocked | 未解放のガジェットは装備できません。Gadget Labで解放してください。 |
| 269 | EquipFailed | 装備を変更できませんでした。 |
| 273 | EquipTemporary | Test用の装備を変更しました。通常の装備設定は維持されます。 |
| 277 | EquipSaved | 装備を変更・保存しました。 |
| 281 | EquipSaveFailed | 装備は変更されましたが保存に失敗しました。同じ候補を選ぶと再試行します。 |

### UI/Gameplay/BoarResultBoarCard.h（3件）

編集頻度：低～中／String Tableへ移す価値：中（WBPのClass Defaultsで編集できる）

| 行 | 名前 | 文章 |
|---|---|---|
| 120 | EmptyNumberText | No.--- |
| 124 | EmptyNameText | --- |
| 128 | EmptySubText | 未登録スロット |

### UI/Gameplay/BoarResultWidget.h（9件）

編集頻度：低～中／String Tableへ移す価値：中（WBPのClass Defaultsで編集できる）

| 行 | 名前 | 文章 |
|---|---|---|
| 106 | SaveFailedText | 進行を保存できませんでした⏎○ / Enter：再試行　　× / Esc：保存せず戻る |
| 110 | SaveRetryFailedText | 再試行しましたが保存できませんでした⏎○ / Enter：再試行　　× / Esc：保存せず戻る |
| 114 | DiscardConfirmText | 今回の記録は失われます。よろしいですか？⏎○ / Enter：保存せず戻る　　× / Esc：やめる |
| 134 | CaptureLineFormat | ボア捕獲数 {Captured} / {Target} |
| 138 | CoinLineFormat | ギアチップ +{Coins} |
| 214 | BoarCardNumberFormat | No.{Number} |
| 222 | NewBoarEntryFormat | NEW  {Name} |
| 226 | NewBoarListEmptyText | 今回の新規登録はありません |
| 230 | ClearTimeFormat | {Minutes}:{Seconds}.{Hundredths} |

### UI/Gameplay/BoarStageIntroductionTitleWidget.h（1件）

編集頻度：低／String Tableへ移す価値：中（WBPのClass Defaultsで編集できる）

| 行 | 名前 | 文章 |
|---|---|---|
| 44 | TargetFormat | 捕獲目標  {Count} 頭 |

### UI/Menu/BoarSettingsWidget.h（1件）

編集頻度：低／String Tableへ移す価値：低（記号だけ）

| 行 | 名前 | 文章 |
|---|---|---|
| 59 | NoValueText | — |

### UI/StageSelect/BoarStageSelectTexts.h（11件）

編集頻度：低／String Tableへ移す価値：中（WBPのClass Defaultsで編集できる）

| 行 | 名前 | 文章 |
|---|---|---|
| 17 | Locked | LOCKED |
| 21 | Clear | CLEAR |
| 25 | NotClear | 未クリア |
| 29 | NoStage | 選択できるステージがありません |
| 33 | NoLevel | 出発先未登録 |
| 37 | Entry | {0}⏎{1} |
| 41 | HiddenName | ??? |
| 45 | Count | {0} / {1} |
| 49 | Progress | ギアチップ：{0} / {1}⏎図鑑：{2} |
| 53 | NoIndividuals | 個体データ未登録 |
| 57 | NoValue | — |

### UI/Tutorial/BoarTutorialWidget.h（3件）

編集頻度：低／String Tableへ移す価値：中（WBPのClass Defaultsで編集できる）

| 行 | 名前 | 文章 |
|---|---|---|
| 250 | CommunicationHeader | LAB SUPPORT |
| 256 | ConfirmActionText | 閉じる |
| 259 | MouseConfirmActionText | クリックで閉じる |

### Stage/BoarGadgetHologramDisplay.cpp（2件）

編集頻度：低／String Tableへ移す価値：低（施設の短い表記。BPのClass Defaultsで編集できる）

| 行 | 名前 | 文章 |
|---|---|---|
| 100 | SignSubtitle | 現在の試用対象 |
| 101 | NoTargetTitle | 未選択 |

### UI/Common/BoarUITextSettings.cpp（48件）

編集頻度：低／String Tableへ移す価値：中（複数の画面で共用。Project Settings「Boar UI Text」で編集できる）

| 行 | 名前 | 文章 |
|---|---|---|
| 8 | BoarTypeNormal | Normal |
| 9 | BoarTypePlayerAttacker | Player Attacker |
| 10 | BoarTypeEscapeSpecialist | Escape Specialist |
| 11 | BoarTypeCageBreaker | Cage Breaker |
| 16 | PadCircle | ○ |
| 17 | PadCross | × |
| 18 | PadSquare | □ |
| 19 | PadTriangle | △ |
| 20 | PadL1 | L1 |
| 21 | PadR1 | R1 |
| 22 | PadL2 | L2 |
| 23 | PadL2Axis | L2 |
| 24 | PadR2 | R2 |
| 25 | PadR2Axis | R2 |
| 26 | PadL3 | L3 |
| 27 | PadR3 | R3 |
| 28 | PadLeftStick | 左スティック |
| 29 | PadLeftX | 左スティック |
| 30 | PadLeftY | 左スティック |
| 31 | PadRightStick | 右スティック |
| 32 | PadRightX | 右スティック |
| 33 | PadRightY | 右スティック |
| 34 | PadUp | 方向キー↑ |
| 35 | PadDown | 方向キー↓ |
| 36 | PadLeft | 方向キー← |
| 37 | PadRight | 方向キー→ |
| 38 | PadOptions | OPTIONS |
| 39 | PadTouch | タッチパッド |
| 40 | MouseLeft | 左クリック |
| 41 | MouseRight | 右クリック |
| 42 | MouseMiddle | ホイールクリック |
| 43 | MouseWheel | マウスホイール |
| 44 | Mouse2D | マウス |
| 45 | MouseX | マウス |
| 46 | MouseY | マウス |
| 47 | Space | Space |
| 48 | Enter | Enter |
| 49 | Escape | Esc |
| 50 | LeftShift | Shift |
| 51 | RightShift | Shift |
| 52 | Tab | Tab |
| 53 | LeftControl | Ctrl |
| 54 | RightControl | Ctrl |
| 55 | LeftAlt | Alt |
| 56 | ArrowUp | ↑ |
| 57 | ArrowDown | ↓ |
| 58 | ArrowLeft | ← |
| 59 | ArrowRight | → |

### UI/Facility/BoarGadgetUnlockRevealWidget.cpp（6件）

編集頻度：低～中／String Tableへ移す価値：中（WBPのClass Defaultsで編集できる）

| 行 | 名前 | 文章 |
|---|---|---|
| 66 | AuthenticatingHeading | ガジェットギア認証中 |
| 67 | UnlockedHeading | GADGET UNLOCKED |
| 68 | UnlockedSubHeading | ガジェットギア解放 |
| 69 | RoleFormat | {Role}ギア |
| 70 | UnlockNote | 装備・試用が可能になりました。 |
| 71 | ConfirmFormat | {Key}  確認 |

## 2. 使用中のWBPに直接入力された文章

「C++参照」が○の部品は、C++が名前で参照しています。実行時に別の文章へ差し替わる可能性が高く、Designer上の文章は仮の表示です。空欄の部品は、入力した文章がそのまま画面に出る見込みです。

### BP/WBP/Archive/WBP_ArchiveDisplaySelection_CRT（12件）

編集頻度：低～中／String Tableへ移す価値：中

| 部品 | 文章 | C++参照 |
|---|---|---|
| BackButtonLabel | 戻る  [Esc / South] |  |
| RemoveButtonLabel | 外す  [Delete / West] |  |
| SetButtonLabel | 展示に設定  [E / East] |  |
| DetailText | ボアを選択してください | ○ |
| CandidatesHeader | CAPTURED BOARS  /  捕獲済み |  |
| InputGuide | 枠切替  1 / 2 / 3・L1 / R1     一覧移動  矢印 / WASD・D-Pad / Stick |  |
| Notice | 変更はその場で展示へ反映・保存されます。⏎別の枠に展示中のボアを選ぶと入れ替わります。 | ○ |
| SlotsHeader | DISPLAY SLOTS  /  展示枠 |  |
| Status | 捕獲済みのボアがいません | ○ |
| Steps | 1  展示枠を選ぶ⏎2  捕獲済みボアを選ぶ⏎3  展示に設定 | ○ |
| Subtitle | アーカイブに展示するボアを選択してください | ○ |
| Title | 展示ボア選択 | ○ |

### BP/WBP/Archive/WBP_BoarEncyclopedia_CRT（8件）

編集頻度：低～中／String Tableへ移す価値：中

| 部品 | 文章 | C++参照 |
|---|---|---|
| BackLabel | 戻る |  |
| Heading | イノシシ図鑑 | ○ |
| ArchiveCaption | BOAR ARCHIVE DATABASE |  |
| Text_Progress | 図鑑データはまだ登録されていません |  |
| ListCaption | 個体一覧 |  |
| PhotoCaption | 記録写真 |  |
| TypeCaption | 種類別の捕獲状況 |  |
| Guide | 項目選択 / 戻る | ○ |

### BP/WBP/Common/WBP_CRTListEntry（1件）

編集頻度：低／String Tableへ移す価値：低

| 部品 | 文章 | C++参照 |
|---|---|---|
| EntryLabel | 装備 | ○ |

### BP/WBP/Gameplay/WBP_GadgetLoadout_CRT（10件）

編集頻度：低／String Tableへ移す価値：低

| 部品 | 文章 | C++参照 |
|---|---|---|
| BackLabel | 戻る |  |
| Text_InfoTitle | 累計ギアチップ | ○ |
| Text_InfoBody | 0 枚 | ○ |
| Heading | ガジェットギア研究所 | ○ |
| LabCaption | GADGET LOADOUT TERMINAL |  |
| Guide | L1 / R1  タブ切替      ○  決定      ×  戻る | ○ |
| CandidatesCaption | 装備候補 | ○ |
| SlotsCaption | SLOT 1–4 |  |
| Text_TabPrevKey | L1 | ○ |
| Text_TabNextKey | R1 | ○ |

### BP/WBP/Gameplay/WBP_GadgetUnlockReveal_CRT（7件）

編集頻度：低／String Tableへ移す価値：低

| 部品 | 文章 | C++参照 |
|---|---|---|
| Text_Confirm | Enter  確認 | ○ |
| Text_GadgetName | ガジェット | ○ |
| Text_GadgetRole | 探索ギア | ○ |
| Text_GadgetDescription | 説明 | ○ |
| Text_UnlockNote | 装備・試用が可能になりました。 | ○ |
| Text_Heading | ガジェットギア認証中 | ○ |
| Text_SubHeading | ガジェットギア解放 | ○ |

### BP/WBP/Gameplay/WBP_PlayerHUD_CRT（10件）

編集頻度：低／String Tableへ移す価値：中

| 部品 | 文章 | C++参照 |
|---|---|---|
| CaptureHoloPanelCaption | 現在収容数 / 目標数 |  |
| CaptureLabel | 捕獲数 |  |
| CurrentCaptureCount | — |  |
| CaptureLabel_2 | / |  |
| TargetCaptureCount | — | ○ |
| HPHoloPanelCaption | VITAL STATUS |  |
| HPLabel | 体力 |  |
| CurrentHP | — |  |
| TextBlock_196 | / |  |
| MaxHP | — |  |

### BP/WBP/Lobby/WBP_DestinationMarker_CRT（1件）

編集頻度：低／String Tableへ移す価値：低

| 部品 | 文章 | C++参照 |
|---|---|---|
| MarkerLabel | ガジェットラボ | ○ |

### BP/WBP/Lobby/WBP_LobbyExitConfirmation_CRT（6件）

編集頻度：低／String Tableへ移す価値：高

| 部品 | 文章 | C++参照 |
|---|---|---|
| NoLabel | いいえ |  |
| YesLabel | はい |  |
| Heading | Lobbyへ戻る | ○ |
| Warning | ステージ挑戦中の進行は破棄されます。 | ○ |
| Question | Lobbyへ戻りますか？ |  |
| Guide | 選択して決定 / 戻る操作でキャンセル | ○ |

### BP/WBP/Lobby/WBP_LobbyHUD_CRT（3件）

編集頻度：低～中／String Tableへ移す価値：中

| 部品 | 文章 | C++参照 |
|---|---|---|
| LobbyLabel | LOBBY  /  RE:BoarGetch | ○ |
| ObjectiveText | 中央のポータルへ向かう | ○ |
| ObjectiveHint | 入口の選択ボックスへ進もう | ○ |

### BP/WBP/Lobby/WBP_LobbyStageSelect_CRT（19件）

編集頻度：低～中／String Tableへ移す価値：中

| 部品 | 文章 | C++参照 |
|---|---|---|
| CarouselCurrentEmpty | PREVIEW⏎素材未登録 |  |
| CarouselCurrentLock | LOCKED |  |
| CarouselNextEmpty | PREVIEW⏎素材未登録 |  |
| CarouselNextLock | LOCKED |  |
| CarouselPreviousEmpty | PREVIEW⏎素材未登録 |  |
| CarouselPreviousLock | LOCKED |  |
| Text_StageNumber | Stage01 | ○ |
| StageName | Stage | ○ |
| CoinProgressValue | — |  |
| BookLabel | 図鑑登録 |  |
| BookProgressValue | — |  |
| DescriptionSlash | / |  |
| TargetLabel | 目標捕獲数 |  |
| TargetCount | — | ○ |
| CoinLabel | ギアチップ |  |
| Button_CancelLabel | 戻る |  |
| Button_StartLabel | 入る |  |
| GuideEnterText | で入る |  |
| GuideEscText | で戻る |  |

### BP/WBP/Lobby/WBP_StageSelectEntry（1件）

編集頻度：低／String Tableへ移す価値：低

| 部品 | 文章 | C++参照 |
|---|---|---|
| EntryButtonLabel | STAGE |  |

### BP/WBP/Menu/WBP_ControlsRow（3件）

編集頻度：中／String Tableへ移す価値：中

| 部品 | 文章 | C++参照 |
|---|---|---|
| KeyText | KEY | ○ |
| NameText | 操作名 | ○ |
| NoteText | 補足 | ○ |

### BP/WBP/Menu/WBP_Controls_CRT（14件）

編集頻度：中／String Tableへ移す価値：中

| 部品 | 文章 | C++参照 |
|---|---|---|
| BackKeyText | Esc | ○ |
| GamepadTabLabel | GAMEPAD | ○ |
| KeyboardTabLabel | KEYBOARD / MOUSE | ○ |
| BackLabel | 戻る |  |
| GadgetHeading | GADGET |  |
| GadgetSub | ガジェットギア |  |
| ManualReadOnly | 閲覧専用：キーの割り当ては変更できません |  |
| ManualLab | LAB SUPPORT |  |
| ManualKind | OPERATION MANUAL |  |
| MovementHeading | MOVEMENT |  |
| MovementSub | 移動 |  |
| SystemHeading | SYSTEM |  |
| SystemSub | システム |  |
| ManualTitle | 操作マニュアル |  |

### BP/WBP/Menu/WBP_PauseMenu_CRT（8件）

編集頻度：低／String Tableへ移す価値：高

| 部品 | 文章 | C++参照 |
|---|---|---|
| LoadoutLabel | ガジェットギア装備 |  |
| LobbyLabel | ロビーへ戻る | ○ |
| ResumeLabel | ゲームに戻る |  |
| SettingsLabel | 設定 |  |
| Heading | PAUSE | ○ |
| Caption | ゲームを一時停止しています | ○ |
| ExitNote | ロビーへ戻ると今回の挑戦を終了します |  |
| InputGuide | P / メニューボタンで再開 |  |

### BP/WBP/Menu/WBP_Settings_CRT（15件）

編集頻度：低／String Tableへ移す価値：高

| 部品 | 文章 | C++参照 |
|---|---|---|
| BackLabel | 戻る |  |
| EncyclopediaLabel | イノシシ図鑑 |  |
| Heading | 設定 | ○ |
| Caption | SYSTEM SETTINGS / AUDIO | ○ |
| BGMLabel | BGM |  |
| Text_BGMValue | 100 |  |
| SELabel | SE |  |
| Text_SEValue | 100 |  |
| Guide | 上下で選択 / 左右で音量 / 決定で切り替え | ○ |
| ControlsLabel | 操作一覧 |  |
| ControlsHint | MANUAL ▸ |  |
| TutorialLabel | チュートリアル |  |
| TutorialOffText | OFF | ○ |
| TutorialOnText | ON | ○ |
| TutorialNote | 操作やゲーム進行に関する案内を表示します。 |  |

### BP/WBP/StageFlow/WBP_GameOverEffect（2件）

編集頻度：低／String Tableへ移す価値：低

| 部品 | 文章 | C++参照 |
|---|---|---|
| WarningLabelText | ▲ VITAL SIGNAL LOST |  |
| SubLabelText | GADGET LINK // OFFLINE |  |

### BP/WBP/StageFlow/WBP_GameOver_CRT（2件）

編集頻度：低／String Tableへ移す価値：中

| 部品 | 文章 | C++参照 |
|---|---|---|
| LobbyLabel | ロビーへ戻る | ○ |
| RetryLabel | リトライ | ○ |

### BP/WBP/StageFlow/WBP_ResultBoarCard_CRT（3件）

編集頻度：低／String Tableへ移す価値：低

| 部品 | 文章 | C++参照 |
|---|---|---|
| NumberText | No.001 | ○ |
| NameText | ボア | ○ |
| SubText | Stage | ○ |

### BP/WBP/StageFlow/WBP_Result_CRT（21件）

編集頻度：低～中／String Tableへ移す価値：中

| 部品 | 文章 | C++参照 |
|---|---|---|
| CaptureRowLabel | 収容数 |  |
| ClearTimeRowLabel | クリアタイム |  |
| CoinRowLabel | ギアチップ |  |
| NewBoarEmptyText | 今回の新規登録はありません | ○ |
| Text_SaveWarning | 進行を保存できませんでした⏎○ / Enter：再試行　　× / Esc：保存せず戻る | ○ |
| Text_CapturedCount | 3 |  |
| Text_Slash | / |  |
| Text_TargetCount | 3 |  |
| ClearTimeValue | 00:00.00 |  |
| CoinPlus | + | ○ |
| SpecialCoinCountValue | 0 |  |
| KeyboardGuideSlash | / |  |
| KeyboardGuideClick | クリック |  |
| KeyboardGuideText | ロビーへ戻る |  |
| NewBoarCountPrefix | 図鑑に |  |
| NewBoarCountValue | 0 |  |
| NewBoarCountSuffix | 件登録 |  |
| NewBoarHeadingText | 新規登録ボア |  |
| PadGuideText | ロビーへ戻る |  |
| ResultsHeadingText | 捕獲結果 |  |
| StageNameText | Stage | ○ |

### BP/WBP/StageFlow/WBP_StageIntroductionTitle（2件）

編集頻度：低／String Tableへ移す価値：低

| 部品 | 文章 | C++参照 |
|---|---|---|
| StageNameText | Stage | ○ |
| TargetText | Target | ○ |

### BP/WBP/Title/WBP_SaveResetConfirm（5件）

編集頻度：低／String Tableへ移す価値：高

| 部品 | 文章 | C++参照 |
|---|---|---|
| NoLabel | キャンセル |  |
| YesLabel | 削除する |  |
| Heading | 本当にセーブデータを削除しますか？ | ○ |
| Warning | 削除したデータは元に戻せません。 | ○ |
| Guide | 選択して決定 / 戻る操作でキャンセル | ○ |

### BP/WBP/Title/WBP_SaveResetFailed（4件）

編集頻度：低／String Tableへ移す価値：高

| 部品 | 文章 | C++参照 |
|---|---|---|
| NoLabel | OK |  |
| Heading | セーブデータを削除できませんでした | ○ |
| Warning | データは変更されていません。 | ○ |
| Guide | 選択して決定 / 戻る操作で閉じる | ○ |

### BP/WBP/Title/WBP_SaveResetSucceeded（4件）

編集頻度：低／String Tableへ移す価値：高

| 部品 | 文章 | C++参照 |
|---|---|---|
| NoLabel | OK |  |
| Heading | セーブデータを削除しました | ○ |
| Warning | 初めて遊ぶときの状態に戻りました。 | ○ |
| Guide | 選択して決定 / 戻る操作で閉じる | ○ |

### BP/WBP/Title/WBP_Title（2件）

編集頻度：低／String Tableへ移す価値：低

| 部品 | 文章 | C++参照 |
|---|---|---|
| PressStartCRTText | PRESS START |  |
| PressStartLabel | PRESS START |  |

### BP/WBP/Title/WBP_TitleOptions（13件）

編集頻度：低／String Tableへ移す価値：高

| 部品 | 文章 | C++参照 |
|---|---|---|
| SEPercent | % |  |
| BGMLabel | BGM |  |
| Text_BGMValue | 100 |  |
| BGMPercent | % |  |
| SELabel | SE |  |
| Text_SEValue | 100 |  |
| ControlsLabel | 操作一覧 |  |
| ControlsHint | MANUAL ▸ |  |
| ResetLabel | セーブリセット |  |
| TutorialLabel | チュートリアル |  |
| TutorialOffText | OFF | ○ |
| TutorialOnText | ON | ○ |
| TutorialNote | 操作やゲーム進行に関する案内を表示します。 |  |

### BP/WBP/Tutorial/WBP_Tutorial_CRT（12件）

編集頻度：低／String Tableへ移す価値：低

| 部品 | 文章 | C++参照 |
|---|---|---|
| FocusMessageText | ここから装備を変更できます。 | ○ |
| CommunicationKeyText | ○ | ○ |
| GuideKeyText | R1 + □ | ○ |
| CommunicationMessageText | こちら研究所。通信テスト中です。 | ○ |
| CommunicationHeaderText | LAB SUPPORT | ○ |
| CommStatusText | LINK |  |
| CommunicationConfirmText | 閉じる | ○ |
| GuideConfirmText | 閉じる | ○ |
| GuideMessageText | ガジェットを使う | ○ |
| GuideTagText | CONTROL |  |
| CommunicationConfirmKeyText | ○ | ○ |
| GuideConfirmKeyText | ○ | ○ |

### UI/World/WBP_FacilitySign（2件）

編集頻度：低／String Tableへ移す価値：低

| 部品 | 文章 | C++参照 |
|---|---|---|
| SubtitleText | SUBTITLE | ○ |
| TitleText | 施設名 | ○ |
## 3. WBPのClass Defaultsの配列（操作一覧）

場所：`BP/WBP/Menu/WBP_Controls_CRT`のClass Defaults > `Entries`。編集頻度：中（操作を増やすたびに変わる）／String Tableへ移す価値：中

| 操作名（Label） | 補足（Note） |
|---|---|
| 移動 | |
| カメラ | |
| ジャンプ／二段ジャンプ | 空中でもう一度押すと二段ジャンプ |
| ダッシュ | 押している間 |
| ガジェットギアを使う | 装備中のガジェットギア |
| 装備スロットの切り替え | 押しながらスロット1〜4を選ぶ |
| ポーズ | |
| インタラクト | ロビー・研究所などの施設内のみ |

この表は`.uasset`に保存された文字列から読み取りました。操作名と補足の組み合わせは、保存されている順番に合わせています。

ほかのWBPとBPのClass Defaultsにある文章は、次の章の2件を除き、第1章のC++の既定値と同じです。

## 4. BPの既定値とレベルの表示文

編集頻度：低／String Tableへ移す価値：低（施設の短い表記。場所ごとに1回だけ使う）

| 場所 | 部品 | 文章 |
|---|---|---|
| BP_Portal_ToGadgetLab_Redesign | GuideMarkerLabel | ガジェットラボ |
| BP_GadgetCollectionPod | Nameplate > Subtitle | スロット 01 |
| BP_ArchiveBoarDisplay | Nameplate > Subtitle | 展示枠 02 |
| BP_ArchiveBoarDisplay | Nameplate > EmptyTitle | NO SPECIMEN |
| BP_ArchiveBoarDisplay | Nameplate > UnnamedTitle | UNREGISTERED |
| BP_Portal_GadgetTest / BP_Portal_GadgetTest_GadgetArtPass | TestSign | SELECT GADGET TO TEST |
| L_GadgetLab_Redesign_ArtPass | TestGuide_TextSource | SELECT GADGET TO TEST |
| L_GadgetLab_Redesign_ArtPass | 案内サインの見出し | MAIN LOBBY |
| L_GadgetLab_Redesign_ArtPass | 案内サインの補助文字 | メインロビーへ戻る |
| L_GadgetTest_Net | TestTitle | NET CAPTURE TEST |
| L_GadgetTest_Net | TestGuide | CAPTURE / RESET / REPEAT |
| L_GadgetTest_Net | ReturnTitle | GADGET LAB |
| L_Lobby_Redesign | GadgetSign | GADGET CHECK |
| L_Lobby_Redesign | PracticeSign | MOVE / JUMP |
| L_Lobby_Redesign | LobbyArt_Hub3_ArchiveCaption0 | RESEARCH |
| L_Lobby_Redesign | LobbyArt_Hub3_ArchiveCaption1 | FIELD ARCHIVE |
| L_Lobby_Redesign | LobbyArt_Hub3_WorkshopSubtitle | WORKSHOP / TEST |

L_Stage01、L_Stage02、L_Title、L_GadgetTest_Radar、L_Archive_Redesign_ArtPassには、レベルだけに入力された文章は見つかりませんでした。BPの文章がレベル側で上書きされている場合は、同じ内容なら省いています。

## 5. 調べた範囲と、確認できていないこと

調べた方法は、C++の検索、アセットのテキスト書き出し（UE標準のT3D）、`.uasset`に保存された日本語文字列との突き合わせの3つです。

含めていないもの：

- Editor専用のエラー文（Data Validationなど）、デバッグ表示、ログ、変数の説明文
- 初期化失敗の理由（`BoarGameMode.cpp`、`BoarFacilityGameMode.cpp`）。ログだけに出て、画面には出ない
- `unused`、`Unused`、`Dev`フォルダーと、どこからも使われていないタッチ操作用のWBP（`Input/Touch`）
- `BoarUIAuthoringLibrary`の文章。画面画像を作るEditor用の機能で、ゲームには出ない

確認できていないこと：

- **実際に画面で見えるか**。ゲームを起動していないため、非表示の部品や、画面外の看板の文章も含む可能性がある
- **「C++参照」が空欄の文章が、必ずそのまま出るか**。BPのノードから差し替えている場合は判別していない
- **BPのノードに直接入力された英数字だけの文章**。日本語の文章は突き合わせで漏れがないことを確認したが、英数字だけの文章はほかの文字列と区別できない
- **テクスチャに描かれた文字**と、ThirdPartyフォルダーの素材に含まれる文字
- ステージ番号の表示は、文章ではなく`StageId`（`Stage01`など）をそのまま出している
