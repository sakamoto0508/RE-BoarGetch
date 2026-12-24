# ボア種別の調整値（Tuning）

`UBoarDataAsset`の4種（Normal / PlayerAttacker / EscapeSpecialist / CageBreaker）の調整値を、Excelで横に並べて編集するためのフォルダーです。

| もの | 役割 |
|---|---|
| `/Game/REBoarGetch/DataAssets/Boar/DA_BoarDataAsset` | **正本**。ゲームが読むのはこれだけ |
| `BoarArchetypes.csv` | 一括編集用の写し。Excelで編集する |
| `Base/BoarArchetypes.base.csv` | 最後に同期した値。衝突の検出に使う。**手で編集しない** |

自動では同期しません。ExportかImportを実行したときだけ動きます。

## 使い方

Editorの**Tools**メニュー、「ボア調整値（CSV）」から実行します。結果はMessage Logの「ボア調整値の同期」とOutput Logに出ます。

| メニュー | コンソールコマンド | 動作 |
|---|---|---|
| Export（DataAsset → CSV） | `BoarTuning.Export` | DataAssetの値をCSVへ書き出す |
| Import（CSV → DataAsset） | `BoarTuning.Import` | CSVの変更をDataAssetへ取り込み、保存する |
| CSVを破棄して再生成 | `BoarTuning.Regenerate` | CSVとBaseを`Saved/DataSync/Backup/`へ退避し、DataAssetから作り直す |

### Excelで調整する

1. `BoarArchetypes.csv`をExcelで開き、種別の列（Normal～CageBreaker）の値を変える
2. 上書き保存する。形式を聞かれたら「**CSV UTF-8（コンマ区切り）**」を選ぶ
3. **Excelでファイルを閉じる**（開いたままだとImportは中止します）
4. EditorでPIEを止め、DataAssetを保存した状態で**Import**を実行する

`Description` / `Min` / `Max`はソースコードから作る参考列です。書き換えても取り込まれず、次の同期で元に戻ります。

### Editorで調整した値をCSVへ反映する

1. DataAssetを変更して保存する
2. **Export**を実行する

CSVにも未取り込みの変更があるとExportは中止します。その場合は**Import**を実行すると、両方の変更が統合されます。

### Gitに含めるもの

`DA_BoarDataAsset.uasset`、`BoarArchetypes.csv`、`Base/BoarArchetypes.base.csv`は、必ず同じコミットに入れてください。片方だけ戻すと、古い値が「変更」とみなされます。

## Importの判定

セルごとに、Baseからの変化を見て決めます。

| DataAsset | CSV | 結果 |
|---|---|---|
| そのまま | 変更 | CSVの値を採用 |
| 変更 | そのまま | DataAssetの値を維持 |
| 同じ値に変更 | 同じ値に変更 | その値を採用 |
| 別の値に変更 | 別の値に変更 | **衝突**。全体を中止 |

衝突や入力エラーが1件でもあれば、DataAsset・CSV・Baseのどれも変わりません。`0.30`と`0.3`、`TRUE`と`true`は同じ値として扱います。

## 衝突の直し方

次のように、3つの値が表示されます。

```
衝突：SightRange / Normal（Base=1200、DataAsset=1300、CSV=1400）
```

1. 採用する値を決める
2. **DataAssetの値を使う**なら、CSVのそのセルを`1300`にして保存する。**CSVの値を使う**なら、DataAssetを`1400`にして保存する
3. もう一度Importする

CSV側の変更をすべて捨ててよければ、「CSVを破棄して再生成」でも解消できます。

## 困ったとき

| 表示 | 対処 |
|---|---|
| `～に書き込めません` | Excelなどで開いていれば閉じる。読み取り専用なら解除する |
| `UTF-8として読めません` | Excelで「CSV UTF-8（コンマ区切り）」として保存し直す |
| `未知のキー` / `未知の列` | 行名や列名の変更、余分な列を元に戻す |
| `～を更新できませんでした` | ファイルを閉じて、同じ操作をもう一度実行する |
| `BoarArchetypes.base.csv がありません` | Gitから戻す。戻せなければ「CSVを破棄して再生成」 |
| `種別「～」がArchetypeSettingsに登録されていません` | DataAssetにその種別を追加する |

## 項目を追加する

1. Importして、未取り込みの変更をなくす（手順4でCSVを作り直すため）
2. `Source/REBoarGetchEditor/Private/DataSync/BoarTuningAsset.cpp`の`SyncedKeys`に変数名を足す。対応する型は`float`と`bool`だけ
3. `BoarTuningValueTests.cpp`の「15項目」の件数を直し、`REBoarGetchEditor`をビルドする
4. 「CSVを破棄して再生成」を実行する

種別（`EBoarArchetype`）を増やしたときも、DataAssetに種別を登録してから手順3・4を行います。列はenumから自動で作られます。

## 変数名を変える

CSVのキーは変数名そのものです。**先にリダイレクトを書かないと、DataAssetの値が既定値に戻ります。**

1. Importして未取り込みの変更をなくし、DataAsset・CSV・Baseをコミットする
2. `Config/DefaultEngine.ini`の`[CoreRedirects]`に追加する

   ```ini
   +PropertyRedirects=(OldName="/Script/REBoarGetch.BoarArchetypeSettings.OldName",NewName="/Script/REBoarGetch.BoarArchetypeSettings.NewName")
   ```

3. C++の変数名と`SyncedKeys`を新しい名前にして、ビルドする
4. DataAssetを開いて値が残っていることを確認し、保存する
5. 「CSVを破棄して再生成」を実行し、Gitの差分がキー名だけであることを確認する

## コマンドラインから実行する

`-unattended`を付けると、確認ダイアログを出しません。Editorを閉じてから実行してください。

```powershell
& "C:\Program Files\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor-Cmd.exe" "C:\UnrealGames\REBoarGetch\REBoarGetch.uproject" -unattended -nullrhi -nosplash "-ExecCmds=BoarTuning.Export, QUIT_EDITOR"
```

中止しても終了コードは0です。成否はログの`BoarDataSync`の行（`完了` / `中止`）で確認します。

テストは`REBoarGetch.DataSync`です。本物のDataAssetとこのフォルダーには触れません。
