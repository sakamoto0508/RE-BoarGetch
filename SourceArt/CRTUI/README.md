# CRT UI（CRTテレビ風UI演出）

3D画面のレトロ表現（RetroRenderプラグイン、Post Process）はUMGには掛からないため、UI側のCRT表現をここで作ります。
Phase Bの代表画面はインゲームHUD（`WBP_PlayerHUD_CRT`）です。旧HUD `WBP_PlayerHUD` は比較用にそのまま残しています。

## 構成

| 層 | 実体 | 役割 |
|---|---|---|
| 設定 | `UBoarCRTSettings`（Project Settings › Game › Boar CRT UI、`DefaultGame.ini`） | 既定の強さ（OFF / Weak / Medium）、強さごとのOverlay MI、信号演出Preset（Focus / Transition / Warning） |
| 常時の質感 | `UBoarCRTImage`（Overlay用途）＋ `M_UI_CRT_Overlay` / `MI_UI_CRT_Overlay_Weak・Medium` | Panelの形（Mask）の中だけに走査線・微細ノイズ・ゆっくりしたロールを重ねる。入力は受けない |
| 信号演出 | `UBoarCRTScreen`（Retainer Box）＋ `M_UI_CRT_SignalEffect` | 表示開始・警告の短時間だけRetainし、描画済みTextureへRGB分離・水平Glitchを掛ける。通常時はRetainしない |
| 発光 | `UBoarCRTImage`（発光用途）＋ `M_UI_CRT_Glow` / `MI_UI_CRT_Glow_*` | 選択・成功・警告の瞬間だけ、発光Maskの形を加算で光らせ、光の走査を通す |
| きっかけ | `UBoarHUDWidget` | 既存の値更新（体力・捕獲数・選択スロット）の変化から演出を呼ぶ。Tickで監視しない。表示開始はACFの遷移が終わってから |

時間はすべて実時間（Core Ticker）で進むため、Pause中も同じ長さで終わります。画面を閉じる・作り直すとTicker・Retain状態は解除されます。

## 作り直し手順（エディタを閉じて実行）

```
node SourceArt/CRTUI/build_textures.js
bash Plugins/ActionCameraFramework/Scripts/RunEditorPython.sh SourceArt/CRTUI/Scripts/setup_crt_ui.py
```

`setup_crt_ui.py` は何度実行しても同じ結果になります（Texture・Material・MI・`WBP_PlayerHUD_CRT`・`BP_BoarPlayerController` の参照）。
Shaderの本体は `Shaders/*.hlsl`（Custom ノードへ貼り付け）。

## 比較画像（PIEを使わない）

```
sh Tools/Verification/run_ue_gui.sh "$PWD/SourceArt/CRTUI/Scripts/render_hud.py" -CRTRenderJob=<job.json>
node SourceArt/CRTUI/Scripts/crop.js <a.png> <out.png> x y w h scale [<b.png> ...]
```

job.jsonの書式は `render_hud.py` の先頭コメントを参照。ゲーム画面のスクリーンショットを背景にUE内で合成するため、半透明の見え方はゲームと同じBlendです。
信号演出の途中（`after` 秒後）や、`events`（体力減少・捕獲・スロット切替）による演出も撮影できます。

## 実行中の切り替え（PIEのコンソール）

| コマンド | 内容 |
|---|---|
| `Boar.UI.CRT 0` / `1` / `2` / `-1` | OFF / Weak / Medium / Project Settingsの値 |
| `Boar.UI.CRT.Signal Focus` / `Transition` / `Warning` | 表示中の全CRT Screenへ信号演出を送る |
| `Boar.UI.LegacyHUD 1` / `0` | 旧HUD / 新HUD（その場でHUDを作り直し、現在値を再送） |
