# CRT UI（CRTテレビ風UI演出）

3D画面のレトロ表現（RetroRenderプラグイン、Post Process）はUMGには掛からないため、UI側のCRT表現をここで作ります。

| Phase | 画面 | 新しいWidget | 比較用に残した旧Widget |
|---|---|---|---|
| B | インゲームHUD | `WBP_PlayerHUD_CRT` | `WBP_PlayerHUD` |
| C-1 | Pause / Lobbyへ戻る確認 | `WBP_PauseMenu_CRT` / `WBP_LobbyExitConfirmation_CRT` | `WBP_PauseMenu` / `WBP_LobbyExitConfirmation` |
| C-1 | Result（NEWカード） | `WBP_Result_CRT`（`WBP_ResultBoarCard_CRT`） | `WBP_Result`（`WBP_ResultBoarCard`） |
| C-1 | GameOver | `WBP_GameOver_CRT` | `WBP_GameOver` |

## 構成

| 層 | 実体 | 役割 |
|---|---|---|
| 設定 | `UBoarCRTSettings`（Project Settings › Game › Boar CRT UI、`DefaultGame.ini`） | 既定の強さ（OFF / Weak / Medium）、強さごとのOverlay MI、信号演出Preset（Focus / Transition / Warning）、新旧画面の対応（LegacyScreenClasses） |
| 常時の質感 | `UBoarCRTImage`（Overlay用途）＋ `M_UI_CRT_Overlay` / `MI_UI_CRT_Overlay_Weak・Medium` | Panelの形（Mask）の中だけに走査線・微細ノイズ・ゆっくりしたロールを重ねる。入力は受けない |
| 信号演出 | `UBoarCRTScreen`（Retainer Box）＋ `M_UI_CRT_SignalEffect` | 表示開始・警告の短時間だけRetainし、描画済みTextureへRGB分離・水平Glitchを掛ける。通常時はRetainしない。`bPlaySignalOnShow` で表示時に自動再生（ACFの遷移終了を待つ）。`DurationScale` / `DistortionScale` で画面ごとに調整 |
| 発光 | `UBoarCRTImage`（発光用途）＋ `M_UI_CRT_Glow` / `MI_UI_CRT_Glow_*` | 選択・成功・警告の瞬間だけ、発光Maskの形を加算で光らせ、光の走査を通す。`bCollapseWhenIdle` で光っていない間は描画しない。`bPulseWithScreenSignal` で親Screenの信号に合わせて光る |
| メニュー項目 | `UBoarCRTMenuEntry`（`WBP_CRTMenuEntry`） | フォーカスの出入りで枠（`T_CRT_MenuButton` / `Selected`）・ラベル色・光の走査を切り替える。ボタンはNamed Slotに入れ、親画面のC++がそのまま名前で探せる |
| きっかけ | `UBoarHUDWidget` / `UBoarGameOverWidget` / `UBoarResultWidget` / `UBoarResultBoarCard` | 既存の値更新・選択変更・順表示の各段階から演出を呼ぶ。確定済みの値や判定には触れない |

時間はすべて実時間（Core Ticker）で進むため、Pause中やTime Dilation中も同じ長さで終わります。UI MaterialのTimeもSlateではアプリ時間なので、Pause中も走査線・ノイズは動きます。画面を閉じる・作り直すとTicker・Retain状態は解除されます。

## 作り直し手順（エディタを閉じて実行）

```
node SourceArt/CRTUI/build_textures.js
bash Plugins/ActionCameraFramework/Scripts/RunEditorPython.sh SourceArt/CRTUI/Scripts/setup_crt_ui.py
bash Plugins/ActionCameraFramework/Scripts/RunEditorPython.sh SourceArt/CRTUI/Scripts/setup_crt_screens.py
```

- `setup_crt_ui.py`：HUD（Phase B）。`setup_crt_screens.py`：Pause・確認・Result・GameOver（Phase C-1）。どちらも何度実行しても同じ結果。
- 旧Widgetは変更せず、`*_CRT` を複製から作り直します。共通の関数は `Scripts/crt_common.py`。
- 常時Overlayの値は `Scripts/tune_overlay.py`（エディタ起動中は Cmd で `py "<このファイルの絶対パス>"`）。
- Shaderの本体は `Shaders/*.hlsl`（Custom ノードへ貼り付け）。
- 調査用：`Scripts/dump_screens.py`（Widget Tree・Class Defaults・Material Parameterを書き出すだけ）。

## 比較画像（PIEを使わない）

```
sh Tools/Verification/run_ue_gui.sh "$PWD/SourceArt/CRTUI/Scripts/render_screens.py" -CRTRenderJob=<job.json>
sh Tools/Verification/run_ue_gui.sh "$PWD/SourceArt/CRTUI/Scripts/render_hud.py" -CRTRenderJob=<job.json>
node SourceArt/CRTUI/Scripts/crop.js <a.png> <out.png> x y w h scale [<b.png> ...]
```

job.jsonの書式は各スクリプトの先頭コメントを参照。ゲーム画面のスクリーンショットを背景にUE内で合成し、Widget Animation・Retainer・Core Tickerもゲームと同じ刻みで進めます。
表示開始からの経過秒ごとの連番、選択状態（`select`）、720p・1440p相当（`size` / `scale`）を撮影できます。
フォーカス・入力・ACFの遷移・BackgroundBlurはオフスクリーンでは再現しないため、実際の操作感はPIEで確認します。

## 実行中の切り替え（PIEのコンソール）

| コマンド | 内容 |
|---|---|
| `Boar.UI.CRT 0` / `1` / `2` / `-1` | OFF / Weak / Medium / Project Settingsの値 |
| `Boar.UI.CRT.Signal Focus` / `Transition` / `Warning` | 表示中の全CRT Screenへ信号演出を送る |
| `Boar.UI.LegacyHUD 1` / `0` | 旧HUD / 新HUD（その場でHUDを作り直し、現在値を再送） |
| `Boar.UI.LegacyScreens 1` / `0` | 旧画面 / 新画面（Pause・確認・Result・GameOver。次に開いた画面から反映） |
