# CSVで編集するデータ（Tuning）

DataAssetの一部を、Excelでまとめて編集するためのフォルダーです。

- [ボア種別の調整値](#ボア種別の調整値)（`BoarArchetypes.csv`）
- [表示テキスト](#表示テキスト)（`UITexts.csv`）
- [CSV化されていない表示テキストの一覧](UITextInventory.md)

# ボア種別の調整値

`UBoarDataAsset`の4種（Normal / PlayerAttacker / EscapeSpecialist / CageBreaker）の調整値を、Excelで横に並べて編集します。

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

テストは`REBoarGetch.DataSync`です。本物のDataAssetとこのフォルダーは変更しません。

# 表示テキスト

チュートリアル、目的表示、ステージ、ボア図鑑、ガジェット、各画面の文章を、1つのCSVで編集します。

| もの | 役割 |
|---|---|
| 下の表のDataAsset | **正本**。ゲームが読むのはこれだけ |
| `UITexts.csv` | 一括編集用の写し。Excelで編集する |
| `Base/UITexts.base.csv` | 最後に同期した文章。衝突の検出に使う。**手で編集しない** |

| Keyの先頭 | DataAsset | 項目 |
|---|---|---|
| `Tutorial` | DA_TutorialCatalog | Header（見出し）、Message（本文） |
| `Objective` | DA_TutorialCatalog | Title、Hint |
| `Stage` | DA_Stage01Config、DA_Stage02StageConfig | DisplayName、Description |
| `Boar` | 同上 | EncyclopediaName、EncyclopediaDescription、EncyclopediaTraits |
| `Gadget` | DA_Gadget、DA_Gadget_BoarRadar | DisplayName、RoleText、Description、TeaserText |
| `Screen` | 使用中の全WBP、BP_GM_GadgetTest_Radar、BP_StageEntrance_Stage01_Redesign | Class Defaultsにある文章。操作一覧は`Entries.（Input Action名）.Label`と`.Note` |
| `Layout` | 使用中の全WBP | Designerで部品に入力した文章。Keyの最後は部品の名前 |

`Screen`と`Layout`の正本はWBPやBPです。以下の説明の「DataAsset」は、これらにも当てはまります。

- 対象のWBPは、`/Game/REBoarGetch/`から自動で見つけます。新しいWBPも、次のExportかImportでCSVに加わります。`Unused`と`Dev`フォルダーは除きます
- 実行中に必ず別の文章へ差し替わる部品（体力の数字、ステージ名など）は、直しても画面に出ないため含みません
- 部品やWBPの名前、操作一覧のInput Actionを変えると、Keyも変わります
- WBPを開いたままImportすると、Designerの見た目には開き直すまで反映されません

## 表示テキストの使い方

Editorの**Tools**メニュー、「表示テキスト（CSV）」から実行します。結果はMessage Logの「表示テキストの同期」とOutput Logに出ます。

| メニュー | コンソールコマンド | 動作 |
|---|---|---|
| Export（DataAsset → CSV） | `BoarUIText.Export` | DataAssetの文章をCSVへ書き出す |
| Import（CSV → DataAsset） | `BoarUIText.Import` | 変更の一覧を確認してから、DataAssetへ取り込んで保存する |
| CSVを破棄して再生成 | `BoarUIText.Regenerate` | CSVとBaseを`Saved/DataSync/Backup/`へ退避し、DataAssetから作り直す |

### Excelで文章を直す

1. `UITexts.csv`をExcelで開き、**Text列だけ**を直す。セル内の改行は`Alt+Enter`。文章を消したいときは、セルを空にする
2. 上書き保存する。形式を聞かれたら「**CSV UTF-8（コンマ区切り）**」を選ぶ
3. **Excelでファイルを閉じる**
4. EditorでPIEを止め、DataAssetを保存した状態で**Import**を実行する
5. 変更前後の一覧を確かめて「はい」を選ぶ。「いいえ」なら何も変わらない

`Key`は変えないでください。`Location`と`Placeholders`は参考列です。書き換えても取り込まれず、警告が出て、次の同期で元に戻ります。

Gitには、変更されたDataAsset、`UITexts.csv`、`Base/UITexts.base.csv`を同じコミットに入れてください。

## 行の増減

**行はCSVでは増減できません。** DataAssetで項目を追加・削除してから、Exportしてください。

| 状態 | 動作 |
|---|---|
| DataAssetに項目を追加した | CSVに行が増える |
| DataAssetから項目を消し、CSVの行は変えていない | CSVから行が消える |
| DataAssetから項目を消したが、CSVの行は変更済み | 中止。CSVの行を消すか、文章をBaseと同じに戻す |
| CSVの行だけを消した | 中止。行を戻す |
| CSVに知らないKeyがある | 中止。行を消す |

DataAsset内の並べ替えは、CSVに影響しません。IDを変えると、古い行が消えて新しい行が増えます。先にImportして、未取り込みの変更をなくしてから変えてください。

別のDataAssetを対象にするときは、`Source/REBoarGetchEditor/Private/DataSync/BoarUITextAsset.cpp`の`SyncedAssetPaths`に追加してビルドし、Exportします。対象にしないDataAssetは`ExcludedAssetPaths`に入れます。どちらにもなければ警告が出ます。

WBP以外のBlueprintを対象にするときは、同じファイルの`SyncedBlueprintPaths`に追加します。実行中に差し替わる部品は`GetRuntimeTexts`に追加すると、CSVに出なくなります。

## プレースホルダー

`{Input}`や`{TargetCaptureCount}`は、ゲーム中にボタン名や数へ置き換わる目印です。**文章の中で動かすのは自由ですが、消す、増やす、名前を変えるとImportは中止します。** 文章全体を空にするのは構いません。 大文字と小文字も区別します。`Screen`では`{0}`のような番号を使います。使われている名前は`Placeholders`列で確認できます。

増減が必要なときは、C++側の対応を確かめてから、DataAssetで変更してExportします。

`Tutorial`の`Message`、`Objective`の`Hint`、`Screen`のプレースホルダーがある文章では、`{`と`}`の対応も検査します。文字として`{`を出すときは`` `{ ``と書きます。

## 表示テキストの衝突の直し方

同じ文章をDataAssetとCSVの両方で別々に変えると、衝突になります。1件でも衝突やエラーがあれば、全DataAsset・CSV・Baseのどれも変わりません。

```
衝突：Stage/Stage01/Description（Base=「3体を捕獲しよう」、DataAsset=「3体捕まえよう」、CSV=「3体を探そう」）
```

1. 採用する文章を決める
2. **DataAssetの文章を使う**なら、CSVのそのセルを同じ文章にして保存する。**CSVの文章を使う**なら、DataAssetを同じ文章にして保存する
3. もう一度Importする

表示の`⏎`は改行を表します。CSV側の変更をすべて捨ててよければ、「CSVを破棄して再生成」でも解消できます。

## 表示テキストで困ったとき

| 表示 | 対処 |
|---|---|
| `文章を空にします` | 警告だけ。消すつもりがなければ、確認で「いいえ」を選び、文章を戻す |
| `文章が空白だけです` | 空にするなら、セルの空白や改行も消す |
| `元の文章が空のため、プレースホルダー～` | 警告だけ。ゲーム画面で、ボタン名や数字に置き換わるか確かめる |
| `プレースホルダーがDataAssetと違います` | 表示された`{～}`を元に戻す |
| `Excelのエラー値` | 先頭が`=`などの文章が数式になっている。元の文章を、先頭に`'`を付けて入力し直す |
| `数式、数値、日付などに変わるおそれ` | 警告だけ。Excelで保存した後、その行の文章が変わっていないか確かめる |
| `～を保存できませんでした` | 原因を取り除き、もう一度Importする。保存済みのDataAssetはそのままで、残りから再開する |
| `String Tableを参照しているため` | そのDataAssetの文章はCSVでは扱えない |
| `IDが重複しています` / `が空です` | DataAssetのIDを直す |
| `対象にも対象外にも登録されていません` | 警告だけ。上の「行の増減」のとおり、どちらかの一覧に追加する |
| `UITexts.base.csv がありません` | Gitから戻す。戻せなければ「CSVを破棄して再生成」 |

コマンドラインでは、上のボア調整値と同じ方法で`BoarUIText.Export`などを指定します。`-unattended`では確認ダイアログを出さず、変更の一覧をログに出して取り込みます。成否は`BoarUITextSync`の行で確認します。
