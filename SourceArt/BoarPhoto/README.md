# BoarPhoto（ボア個体写真）

図鑑・展示選択・リザルトで使う、7体分の個体写真です。テーマは「研究所が記録したボアの生態・行動写真」です。
写真は1個体につき1枚で、`StageConfig` の `BoarSpawnDefinitions[].EncyclopediaPhoto` に設定します。3画面とも同じTextureを使います（画面ごとに複製しません）。

撮影は、ゲームの実アセット（同じMesh、Normal・`MI_Boar_Blue`・`MI_Boar_Red`、既存のアニメーション）だけを使い、UEのゲームマップ上で行います。
撮影中にマップへ一時Actorを置きますが、マップは保存しません。

## ファイル

| 場所 | 内容 |
|---|---|
| `Scripts/capture_boar_photos.py` | UEで撮影します（SceneCapture2D、2048²、LDR）。出力は `Saved/Verification/BoarPhoto/raw/<個体ID>.png`。撮影設定（ポーズ・時刻・場所・向き）は先頭の `SHOTS` にあります |
| `Scripts/make_boar_photos.js` | raw画像を512²へ縮小し（段階的に半分ずつ）、`Textures/` と比較シート `Preview/BoarPhoto_Comparison.png` を書き出します |
| `Scripts/ue_setup_boar_photos.py` | Commandletで、`/Game/UI/BoarPhoto/T_BoarPhoto_<個体ID>` へのImport、StageConfigへの設定、図鑑と展示カードの写真枠をScaleBoxで包む作業を行います。何度実行しても同じ結果になります |
| `Scripts/render_boar_photo_screens.py` | 図鑑・展示選択・リザルトカードの実際のWidgetをPNGへ描き、表示を確認します。出力は `Saved/Verification/BoarPhoto/screens/` で、何も保存しません |
| `Textures/T_BoarPhoto_<個体ID>.png` | Importの元画像（512×512、文字・枠・ノイズなし） |
| `Preview/BoarPhoto_Comparison.png` | 7枚の比較（等倍、リザルトの174px、展示の136px） |

## 撮影の決まり

- 全個体で正方形・512²に揃えます。被写体の大きさは、Meshの範囲からカメラ距離を決めて揃えます（`FILL`）。画角は38°です。
- 補助光は撮影時だけ置きます（PointLight、影なし、カメラの上）。マップの照明は変更しません。
- 背景は、その個体が出るステージのSpawn地点付近で撮ります。
- ポーズは既存のアニメーションの1フレームを止めて使います（`override_animation_data`）。性格や設定は追加しません。

| 個体 | 色 | ポーズ（アニメーション・時刻） | 場所 |
|---|---|---|---|
| Stage01_Boar_001 | Normal | 警戒（Alert 0.30） | Stage01 |
| Stage01_Boar_002 | Normal | 走り（Run 0.17） | Stage01 |
| Stage01_Boar_003 | Normal | 突進の予備動作（AttackTelegraph 0.70） | Stage01 |
| Stage02_Boar_001 | Normal | 歩き（Walk 0.12） | Stage02 |
| Stage02_Boar_002 | Normal | 切り返しの踏ん張り（PivotBrace 0.25） | Stage02 |
| Stage02_Boar_003 | Red | 突進（Charge 0.10） | Stage02 |
| Stage02_Boar_004 | Blue | 疲労（Tired 0.50） | Stage02 |

## 撮り直し

UEエディタを閉じてから、Git Bashでプロジェクトのルートから実行します。

```sh
# 1. 撮影（一部の個体だけなら -BoarPhotoOnly=Stage01_Boar_002,Stage02_Boar_004）
sh Tools/Verification/run_ue_gui.sh "$PWD/SourceArt/BoarPhoto/Scripts/capture_boar_photos.py"
# 2. 512²化と比較シート
node SourceArt/BoarPhoto/Scripts/make_boar_photos.js
# 3. Import・StageConfigへの設定・写真枠
sh Tools/Verification/run_ue_py.sh "$PWD/SourceArt/BoarPhoto/Scripts/ue_setup_boar_photos.py"
# 4. 3画面の表示確認
sh Tools/Verification/run_ue_gui.sh "$PWD/SourceArt/BoarPhoto/Scripts/render_boar_photo_screens.py"
```

GUIのエディタは、出力を書き終えた後の終了時に落ちることがあります（既知の問題です）。出力が揃っていれば問題ありません。

## Textureの設定

既存のUI用Texture（`T_Result_*`）と同じ設定です。Compression は UserInterface2D、LOD Group は UI、Mipなし、sRGB。

## 写真枠

写真は正方形で、図鑑の写真枠（480×170）と展示カードの枠は横長です。引き伸ばさないように、
`WBP_BoarEncyclopedia_CRT` の `Image_Photo` を `PhotoFit`、`WBP_ArchiveBoarCard_CRT` の `Portrait` を `PortraitFit` というScaleBox（ScaleToFit）で包みました。
配置・大きさ・CRT表現は変えていません。写真が無い個体は、従来どおりの表示（「???」、「写真未登録」と仮画像）になります。
