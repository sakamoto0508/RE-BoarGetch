# CSV化されていない表示テキストの一覧

2026-12-25に調べた結果です。画面の文章は`UITexts.csv`で編集できます。ここには、CSVに含まれないものだけを載せます。

| 置き場所 | 件数 | 編集する場所 |
|---|---|---|
| 1. 共通の文章とキー名 | 56 | Project Settings > Game > Boar UI Text |
| 2. 施設の看板と表示 | 14 | BPのClass Defaults |
| 3. BPの部品とレベルに置いた文字 | 17 | 各BP、各レベル |

どれも編集頻度は低い見込みです。String Tableへ移す価値は、1が中（複数の画面で共用し、翻訳の対象になる）、2と3は低（短い英字表記で、1か所だけで使う）と見込んでいます。実際の編集回数を数えたものではありません。

## 1. 共通の文章とキー名

- 「未登録」「写真未登録」「矢印キー」「方向キー」「未設定」「?」と、キーの区切り方2件
- ボアの種類名4件：Normal、Player Attacker、Escape Specialist、Cage Breaker
- コントローラー、マウス、キーボードのキー名44件：○、×、左スティック、左クリック、Shiftなど

## 2. 施設の看板と表示

| クラス | 文章 |
|---|---|
| GadgetCollectionPod | {0} / {1}、UNLOCKED、LOCKED、UNREGISTERED |
| HubPortal | {0}  {1}、READY、LOCKED、TEST : {0}{1}、 - Level未登録、SELECT GADGET TO TEST |
| NetPracticeBoar | NET TARGET、CAPTURE OK |
| BoarGadgetHologramDisplay | 現在の試用対象、未選択 |

## 3. BPの部品とレベルに置いた文字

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

## 含めていないもの

- 実行中にC++が別の文章へ差し替える、WBPの仮の文字
- Editor専用のエラー文とデバッグ用の文字
- 画像に描かれた文字
