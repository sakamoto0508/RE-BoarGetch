# 外部音声（Git管理外）

BGM・SEの多くは外部の素材サイトから取得したもので、`Content/InportAssets/Audio/` に置いています。
`Content/InportAssets` は `.gitignore` の対象です。**音声ファイルとそのUEアセットはリポジトリに含まれません。**
代わりに、どの音声がどこから参照されているかを [`ExternalAudio.json`](ExternalAudio.json) に記録し、そろっているかを確認するスクリプトを置いています。

## 新しい環境での手順

1. `ExternalAudio.json` の `status` が `asset` の項目について、元の音声ファイル（`originalFile`）を `source` に書かれた取得元から入手します。
2. Unreal Editorで、`asset` に書かれた**フォルダとアセット名のとおり**にImportします。
   - 例：`/Game/InportAssets/Audio/SE/打撃1` → `Content/InportAssets/Audio/SE/` に `打撃1` という名前のSoundWaveを作ります。
   - UEはImport時に名前の記号を置き換えます。たとえば `Explosion04-1(Short).mp3` は `Explosion04-1_Short_` になります。一覧の `asset` の名前と一致しているかを確かめ、違えばリネームしてください。
   - 名前やフォルダが違うと、Blueprint・DataAsset・`Config/DefaultGame.ini` の参照が切れて無音になります（エラーにならない箇所もあります）。
3. 確認スクリプトを実行します（Unreal Editorは不要です）。

   ```powershell
   node SourceArt/Audio/Scripts/check_external_audio.js
   ```

   「問題はありません。」と出れば完了です。問題があると一覧を出して終了コード1で終わります。

## 外部音声を追加・変更したとき

- 新しい音声を `Content/InportAssets/Audio/` にImportして使い始めたら、`ExternalAudio.json` に項目を追加します。
  - `asset`：パッケージのパス（`/Game/...`、拡張子なし）
  - `status`：`asset`
  - `originalFile`：元のファイル名
  - `source`：取得元（サイト名・URL・ライセンス／クレジット表記の要否）
  - `usedBy`：参照しているアセットや設定
- 確認スクリプトは、`Config/*.ini` とGit管理下のアセットが参照している `/Game/InportAssets/Audio/...` のうち一覧に無いものを「一覧に無い参照」として報告します。コミット前に実行してください。
- 使わなくなった音声は、参照が無くなったことを確かめてから一覧から外します。

## `source` 欄について

`source`（取得元）は現在空欄です。素材の取得元とライセンス条件は、入手した本人が記入してください。
公開・配布の際にクレジット表記が必要な素材もあるため、空欄のまま配布しないでください。

## 参照するときの注意

- `Config/DefaultGame.ini` やアセットからは、必ず実体のパス（`Audio/BGM/…`・`Audio/SE/…`）で参照してください。
  音声を移動するとUEは古い場所にリダイレクタを残しますが、リダイレクタはImportで作り直せないため、新しい環境では古いパスの参照が切れます。
- `BoarAudioSettings` の SoundVolumes は、読み込んだ音声のパスと文字列で照合します。古いパス（リダイレクタ）を書くと、音は鳴っても音量設定が効きません。
