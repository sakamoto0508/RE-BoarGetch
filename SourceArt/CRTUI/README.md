# CRT UI（CRTテレビ風UI演出）

3D画面のレトロ表現（RetroRenderプラグイン、Post Process）はUMGには掛からないため、UI側のCRT表現をここで作ります。

| Phase | 画面 | 新しいWidget | 比較用に残した旧Widget |
|---|---|---|---|
| B | インゲームHUD | `WBP_PlayerHUD_CRT` | `WBP_PlayerHUD` |
| C-1 | Pause / Lobbyへ戻る確認 | `WBP_PauseMenu_CRT` / `WBP_LobbyExitConfirmation_CRT` | `WBP_PauseMenu` / `WBP_LobbyExitConfirmation` |
| C-1 | Result（NEWカード） | `WBP_Result_CRT`（`WBP_ResultBoarCard_CRT`） | `WBP_Result`（`WBP_ResultBoarCard`） |
| C-1 | GameOver | `WBP_GameOver_CRT` | `WBP_GameOver` |
| C-2 | Stage Select | `WBP_LobbyStageSelect_CRT` | `WBP_LobbyStageSelect` |
| C-3 | Lobbyの目的表示 | `WBP_LobbyHUD_CRT` | `WBP_LobbyHUD`（`Boar.UI.LegacyHUD`） |
| C-3 / C-4 | 装備端末（Gadget Lab、C-4からステージ中Pauseの装備も） | `WBP_GadgetLoadout_CRT`（解放・Test対象の行は施設だけ。場面ごとの制限はC++のPresenter） | `WBP_GadgetLoadout` |
| C-3 | Archive：図鑑 / 展示選択 | `WBP_BoarEncyclopedia_CRT` / `WBP_ArchiveDisplaySelection_CRT`（`WBP_ArchiveBoarCard_CRT`） | `WBP_BoarEncyclopedia` / `WBP_ArchiveDisplaySelection` |
| C-4 | 設定（Title・Lobby・Pause共通） | `WBP_Settings_CRT`（BGM・SE音量と戻るだけ。項目・保存は旧画面と同じ） | `WBP_Settings` |
| C-5 | World Space UI：檻HPゲージ | `WBP_CageHealth_CRT`（低HP警告をパネル外形の赤い縁取りに）＋ `MI_WorldUI_CageGauge` | `WBP_CageHealth` |
| C-5 | World Space UI：施設サイン | `WBP_FacilitySign`・`M_FacilityUI_Widget` をその場で調整（副題の書体・大きさ、色のガンマ） | （gitの履歴） |

## 構成

| 層 | 実体 | 役割 |
|---|---|---|
| 設定 | `UBoarCRTSettings`（Project Settings › Game › Boar CRT UI、`DefaultGame.ini`） | 既定の強さ（OFF / Weak / Medium）、強さごとのOverlay MI、信号演出Preset（Focus / Transition / Warning）、新旧画面の対応（LegacyScreenClasses） |
| 常時の質感 | `UBoarCRTImage`（Overlay用途）＋ `M_UI_CRT_Overlay` / `MI_UI_CRT_Overlay_Weak・Medium` | Panelの形（Mask）の中だけに走査線・微細ノイズ・ゆっくりしたロールを重ねる。入力は受けない |
| 信号演出 | `UBoarCRTScreen`（Retainer Box）＋ `M_UI_CRT_SignalEffect` | 表示開始・警告の短時間だけRetainし、描画済みTextureへRGB分離・水平Glitchを掛ける。通常時はRetainしない。`bPlaySignalOnShow` で表示時に自動再生（ACFの遷移終了を待つ）。`DurationScale` / `DistortionScale` で画面ごとに調整 |
| 発光 | `UBoarCRTImage`（発光用途）＋ `M_UI_CRT_Glow` / `MI_UI_CRT_Glow_*` | 選択・成功・警告の瞬間だけ、発光Maskの形を加算で光らせ、光の走査を通す。`bCollapseWhenIdle` で光っていない間は描画しない。`bPulseWithScreenSignal` で親Screenの信号に合わせて光る |
| メニュー項目 | `UBoarCRTMenuEntry`（`WBP_CRTMenuEntry`） | フォーカスの出入りで枠（`T_CRT_MenuButton` / `Selected`）・ラベル色・光の走査を切り替える。ボタンはNamed Slotに入れ、親画面のC++がそのまま名前で探せる |
| 一覧行・ボタン（施設系） | `WBP_CRTListFrame`（`UBoarCRTMenuEntry`、伸縮するBox描画、未解放でLock）／`WBP_CRTListEntry`（`UBoarLoadoutEntry`の行） | Gadget Lab・図鑑の一覧、設定画面の音量行、施設画面のボタンの共通の枠。長いラベルは行の幅で「…」省略（全文は詳細欄）。枠の中にSliderがあれば、つまみも選択でシアン→アンバー（`NormalAccentColor` / `SelectedAccentColor`） |
| 音量スライダー | `T_CRT_SliderSegment`（目盛り、Progress Barの横方向の繰り返し）／`T_CRT_SliderThumb`（つまみ） | 量のバー（`BGMFillBarName` / `SEFillBarName`）は表示だけで、音量を変えるのはSliderだけ |
| タグ演出 | `UBoarCRTFeedbackLibrary::PlayCRTFeedback(Widget, Tag)`、各CRT部品の `FeedbackTags` / `FeedbackSignal` | 画面のC++はタグ（Select / Unlock / Assign / Equip / Change）を送るだけ。同じ画面で行ごとに光らせるときは「Change.BGM」のように「.」で行の名前を付ける。光らせる部品はWBP側で決めるので、部品の改名で演出が黙って止まらない |
| きっかけ | `UBoarHUDWidget` / `UBoarGameOverWidget` / `UBoarResultWidget` / `UBoarResultBoarCard` / `UBoarLobbyWidget`（Stage Select：表示・左右切替・出発。Widget名はClass Defaultsの Stage Select|CRT） | 既存の値更新・選択変更・順表示の各段階から演出を呼ぶ。確定済みの値や判定には触れない |

時間はすべて実時間（Core Ticker）で進むため、Pause中やTime Dilation中も同じ長さで終わります。UI MaterialのTimeもSlateではアプリ時間なので、Pause中も走査線・ノイズは動きます。画面を閉じる・作り直すとTicker・Retain状態は解除されます。

## World Space UI（Phase C-5）

ゲーム中のRetroRender（既定 PS1＋CRT Overlay）は、Tonemapper後のPost Processとして画面全体に掛かります。World Space（WidgetComponent）のUIは3Dの面として描かれるので、
画素化（240行）・32段階の色とディザ・走査線がそのまま掛かります。そのためWorld UIには走査線・ノイズを描き込まず、太い形・はっきりした明暗だけで作ります（二重掛けを避けるため）。
画面のUMG（HUD・各画面）はPost Processの後に描かれるので、上の表のCRT部品で質感を付けています。

| 対象 | 実体 | 内容 |
|---|---|---|
| 色（共通） | `M_WorldUI_Widget`（新規、Masked・Unlit）／`M_FacilityUI_Widget`（Translucent） | WidgetComponentのRender Target（`SlateUI`）はガンマ空間の値なので、2.2乗して線形へ戻してから `Intensity` を掛けます。エンジン既定の `Widget3DPassThrough` はそのまま出すため、紺のパネルが灰色に、黄・赤が白っぽく抜けていました |
| 檻HPゲージ | `UCageVisualComponent`（`GaugeWidgetClass` = `WBP_CageHealth_CRT`、`GaugeMaterial` = `MI_WorldUI_CageGauge`） | 閾値・色・点滅速度・被弾の長さ・手動再描画（変化があるときだけRequestRedraw）は変えていません。被弾の白はRGBで混ぜます（HSVだとシアン→白の途中が紫になるため）。低HPの警告（`PulseIndicator`）は `T_WorldUI_GaugeAlertRim`（パネル外形の縁取り）で、不透明度は0.35〜1.0 |
| 施設サイン | `AFacilitySign`（文字面 `WBP_FacilitySign`） | 文字面は内容が変わったときだけ描き直します（Manually Redraw。`ApplyLayout` でRequestRedraw）。副題はM PLUS 1p ExtraBold、施設ラベル9cm・銘板7cm。2.2乗で暗くなる副題の分だけ `Intensity` を上げています（施設ラベル2.0・銘板1.6） |
| 操作案内（Interact） | なし | 現在のLevelに、Interactの操作案内（E / ○）を表示するWorld UI・HUDはありません（Portal・入口はTrigger＋Interact入力のみ）。新しい常時HUDは追加していません |

作り直し：`node SourceArt/CRTUI/build_world_textures.js` のあと `setup_world_ui.py`（下の手順の最後）。

比較画像（固定カメラのEditorビューポート、PIEなし）：

```
sh Tools/Verification/run_ue_gui.sh "$PWD/SourceArt/CRTUI/Scripts/capture_world_ui.py" -WUITag=after [-WUISet=cage|signs] [-WUIGauge=/Game/BP/Widget/WBP_CageHealth -WUIMaterial=default]
sh Tools/Verification/run_ue_gui.sh "$PWD/SourceArt/CRTUI/Scripts/render_cage_gauge.py" -WUITag=after -WUIGauge=/Game/BP/Widget/WBP_CageHealth_CRT
node SourceArt/CRTUI/Scripts/sheet.js <sheet.json>
```

- `capture_world_ui.py`：Stage01・Stage02の檻ゲージ（通常・被弾・中・低・低の点滅の暗い側、近・中・遠、地面を背景にした見下ろし、720p・1440p）と、Gadget Lab・Archiveのサインを、RetroRender OFF / PS1＋CRT（プラグインの `RetroRenderActor` を一時的に置いたEditorプレビュー）で撮ります。Levelは保存しません。
  オフスクリーンのEditorではWidgetComponentがTickされないため、撮る直前に `BoarUIAuthoringLibrary.DrawVerificationWidgetComponent` で描かせ、ゲージの値は `SetVerificationCagePresentation` で渡します。
- 制限：ゲーム中の低解像度描画（`r.ScreenPercentage`）はEditorプレビューでは使われません。Editorのアイコン（ライト・音源）が写ります。ArchiveのサインはBeginPlay後に個体名が入るため、Editorでは仮の文字です。Stage01の広場で見通せるのは檻から30m程度までです。

## 作り直し手順（エディタを閉じて実行）

```
node SourceArt/CRTUI/build_textures.js
bash Plugins/ActionCameraFramework/Scripts/RunEditorPython.sh SourceArt/CRTUI/Scripts/setup_crt_ui.py
bash Plugins/ActionCameraFramework/Scripts/RunEditorPython.sh SourceArt/CRTUI/Scripts/setup_crt_screens.py
bash Plugins/ActionCameraFramework/Scripts/RunEditorPython.sh SourceArt/CRTUI/Scripts/setup_fonts.py
bash Plugins/ActionCameraFramework/Scripts/RunEditorPython.sh SourceArt/CRTUI/Scripts/setup_crt_stageselect.py
bash Plugins/ActionCameraFramework/Scripts/RunEditorPython.sh SourceArt/CRTUI/Scripts/setup_crt_facility.py
bash Plugins/ActionCameraFramework/Scripts/RunEditorPython.sh SourceArt/CRTUI/Scripts/setup_crt_settings.py
node SourceArt/CRTUI/build_world_textures.js
bash Plugins/ActionCameraFramework/Scripts/RunEditorPython.sh SourceArt/CRTUI/Scripts/setup_world_ui.py
```

- `setup_crt_ui.py`：HUD（Phase B）。`setup_crt_screens.py`：Pause・確認・Result・GameOver（Phase C-1）。`setup_crt_stageselect.py`：Stage Select（Phase C-2）。`setup_crt_facility.py`：Lobby・Gadget Lab・Archive（Phase C-3、C-4のEquipの光・展示カードの写真欄を含む）。`setup_crt_settings.py`：設定画面と、設定・ステージ中の装備画面の割り当て（Phase C-4）。`setup_world_ui.py`：World Space UI（Phase C-5）。どれも何度実行しても同じ結果。
- `setup_fonts.py`：Dela Gothic One（`SourceArt/Fonts/DelaGothicOne`、取得元は同フォルダの `SOURCE.md`）から `/Game/UI/Fonts/DelaGothicOne_Font` を作り、旧Font（git管理外の `/Game/InportAssets/Font/...`）の参照を移します。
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
表示開始からの経過秒ごとの連番、選択状態（`select`）、720p・1440p相当（`size` / `scale`）、指定秒の操作（`actions`、例 `[1.0, "NextStage"]`）を撮影できます。Stage Selectのジオラマを撮るときは `"map": "/Game/Level/L_Lobby_Redesign"` を指定します（照明が要るため）。施設系の画面はEditor Worldに進行データが無いので、`fill` で仮の文字・一覧を入れて見た目だけを比べます（`Scripts/make_c3_jobs.js` / `make_c4_jobs.js`。設定画面の量のバー・つまみは `percents`）。
フォーカス・入力・ACFの遷移・BackgroundBlurはオフスクリーンでは再現しないため、実際の操作感はPIEで確認します。

## 実行中の切り替え（PIEのコンソール）

| コマンド | 内容 |
|---|---|
| `Boar.UI.CRT 0` / `1` / `2` / `-1` | OFF / Weak / Medium / Project Settingsの値 |
| `Boar.UI.CRT.Signal Focus` / `Transition` / `Warning` | 表示中の全CRT Screenへ信号演出を送る |
| `Boar.UI.LegacyHUD 1` / `0` | 旧HUD / 新HUD（その場でHUDを作り直し、現在値を再送） |
| `Boar.UI.LegacyScreens 1` / `0` | 旧画面 / 新画面（Pause・確認・Result・GameOver・Stage Select・装備・図鑑・展示選択・設定。次に開いた画面から反映） |
