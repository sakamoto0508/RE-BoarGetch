# タイトル画面（Title Screen）

ゲームを起動すると最初に開く画面です。
`L_Title` を開き、タイトルムービー（`SourceArt/TitleMovie`）のイントロを流してから、ロゴ（`SourceArt/TitleLogo`）と PRESS START を出します。
決定ボタンで研究所Lobby（`L_Lobby_Redesign`）へ移ります。

## 流れ

```
起動 → L_Title（GameDefaultMap）
  Loading          … 画面は黒で覆ったまま。Widget生成、Sequence Actorの特定
  Intro            … LS_Title_Intro を先頭から再生（最初の描画で黒を 0.3秒で明ける）
                     Marked Frame「LogoIn」（12.9秒）でロゴ登場（UMG Animation 0.5秒）
                     イントロ終了 → イントロを最終フレームで止め、LS_Title_IdleLoop を0フレームから無限ループ
  WaitingForInput  … 背景ループとロゴがそろったら PRESS START を出して明滅
  Transitioning    … 決定SE、PRESS START の決定表示、既存のメニュー遷移（CRTの電源オフ 0.6秒）で Lobby を開く
```

- イントロ中に決定を押すとスキップします。イントロを最終フレームへ移して背景ループへ切り替え、ロゴがまだなら出します。
  スキップの決定でそのまま Lobby へは進みません。ロゴ登場中の連打も無視し、PRESS START が出てから押した決定で遷移します。
- イントロの終了とスキップが同じフレームに重なっても、背景ループの開始とロゴの登場は1回だけです。
- 長押し（キーリピート）は使いません。押した瞬間だけを数えます。
- 遷移中の入力は、既存の遷移処理（ACF）が止めます。遷移先が無効なときは遷移を中止し、入力待ちへ戻ります（エラーログとキャンセル音）。

## 担当

| クラス・アセット | 担当 |
| --- | --- |
| `FBoarTitleFlow`（`Source/.../Title/BoarTitleFlow.h`） | 進行段階と「1回だけ」の判定。UE の Object に依存しない純粋な C++ で、Automation Test（`REBoarGetch.Spec.TitleFlow.*`）で確かめています。 |
| `ABoarTitlePlayerController` / `BP_PC_Title` | 開始入力、Sequence の再生と切り替え、Widget の生成、Lobby への遷移。Pawn・本編の Input Mapping Context・HUD は持ちません。 |
| `UBoarTitleWidget` / `WBP_Title` | ロゴと PRESS START の表示、UMG Animation の再生。入力は受けません（Focus を持たない）。 |
| `BP_GM_Title` | `L_Title` の GameMode。Pawn なし、Controller は `BP_PC_Title`。 |
| `L_Title` | タイトルムービーの Map。イントロの Auto Play は切ってあり、Controller が準備後に再生します。 |

本編の GameMode・GameInstance にはタイトルの処理を入れていません。リトライや「ロビーへ戻る」はタイトルを経由しません（各 Controller の `LobbyLevel` は `L_Lobby_Redesign` を直接指しています）。

## 入力

| 操作 | キー |
| --- | --- |
| 決定（スキップ・開始） | 共通の決定（`BoarUIInput::IsConfirm`：ゲームパッド ○＝`Gamepad_FaceButton_Right`、Enter、Space）＋ ゲームパッドの START（`Gamepad_Special_Right`） |

`BP_PC_Title` の `Additional Start Keys` で、決定以外に開始として扱うキーを足せます。

## 音

| 音 | 状態 |
| --- | --- |
| タイトルBGM | **未設定**。使える素材がプロジェクトにありません。`L_Title` は Project Settings の Level BGMs に登録していないので、BGM は鳴りません（`bStopBGMInUnlistedLevels`）。素材を入れたら Level BGMs に `L_Title` を追加します。 |
| ロゴ登場SE | **未設定**（`BP_PC_Title` の `Logo Entrance Sound`）。素材が無いため空にしています。 |
| 決定SE | 既存の UI 決定音（`UBoarAudioManagerSubsystem::PlayUISound(Confirm)`）。 |
| イントロのSE | Sequence の Audio Track（`SourceArt/TitleMovie/README.md` の「音」）。`InportAssets`（Git管理外）の素材です。 |

## 調整のしかた

- ロゴ・PRESS START の位置・大きさ・色・UMG Animation のキーは、`Scripts/setup_title_screen.py` の定数にあります。値を変えたら再実行してください。
  エディタで `WBP_Title` を直接調整してもかまいませんが、スクリプトを再実行するとその変更は上書きされます。
- `BP_PC_Title`（Class Defaults）で調整できる項目：

| 項目 | 内容 |
| --- | --- |
| Title Widget Class | 表示する Widget（`WBP_Title`）。 |
| Intro Sequence / Background Loop Sequence | Map 上の LevelSequenceActor をこの Sequence で探します。 |
| Logo Marker Label | ロゴ登場を始める Marked Frame のラベル（`LogoIn`）。見つからなければイントロ終了時に出します。 |
| Lobby Level | 開始で遷移する Map（`L_Lobby_Redesign`）。 |
| Additional Start Keys | 決定以外に開始として扱うキー。 |
| Logo Entrance Sound | ロゴ登場時のSE（任意）。 |
| Startup Fade In Seconds | 起動時の黒を明ける時間（0.3秒）。 |

- ロゴ登場のタイミングは、`LS_Title_Intro` の Marked Frame `LogoIn` を動かして調整します（タイトルムービーの build を再実行すると 12.9秒に戻ります。`title_movie_choreo.py` の定数を変えてください）。
- 遷移の演出（時間・見た目）は、本編と共通のメニュー遷移（`EBoarLevelTransitionStyle::Menu`）の設定です。タイトルだけでは変えていません。

## スクリプト

エディタを閉じて実行します。

```
sh Tools/Verification/run_ue_py.sh "$PWD/SourceArt/TitleScreen/Scripts/setup_title_screen.py"
```

- `WBP_Title` の親を `UBoarTitleWidget` にし、ロゴ・PRESS START・UMG Animation を作ります（旧試作のメニューとその Graph は取り除きます）。
- `BP_PC_Title` の親を `ABoarTitlePlayerController` にし、Widget・Sequence・Lobby を設定します。
- `L_Title` の GameMode を `BP_GM_Title` にし、イントロの Auto Play を切ります。
- 何度実行しても同じ結果になります。

起動フローの確認（PIEなし。GameDefaultMap からゲーム（`-game`）で起動し、キー入力を送って状態遷移を記録し、連番PNGを撮ります）：

```
sh SourceArt/TitleScreen/Scripts/verify_title_flow.sh normal   # イントロ全編 → 背景ループ3周 → Enter で Lobby
sh SourceArt/TitleScreen/Scripts/verify_title_flow.sh skip     # 3秒でスキップ → 連打・長押し → ゲームパッド START で Lobby
sh SourceArt/TitleScreen/Scripts/verify_title_flow.sh race     # イントロ終了間際に ○ を長押し → Space で Lobby
sh SourceArt/TitleScreen/Scripts/verify_title_flow.sh perf     # 撮影なし・実時間でフレーム時間を計測
```

- ログは `Saved/TitleScreen/verify_<scenario>.log`、連番は `Saved/TitleScreen/frames/<scenario>/` です（Git管理外）。
- 音は確認できません（`-game` をオフスクリーンで動かすため）。決定SE・イントロのSEは PIE で確かめてください。

## 旧試作

`/Game/Level/Title`（空の Map）は、以前のタイトル試作です。起動にも遷移にも使っていません。
`WBP_Title` にあった「ゲーム開始・オンライン・設定・終了」のメニューは、今回の仕様（PRESS START のみ）に合わせて取り除きました。
