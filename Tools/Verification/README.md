# 検証スクリプト（Tools/Verification）

RE:BoarGetchの回帰確認に使うスクリプトです。回帰テストの正本は`Source/REBoarGetch/Private/Tests`のC++ Automation Testで、ここにあるのはそれを実行・補完する道具です。

- どれも**手動で実行**します。ビルドやEditor起動時に自動では動きません。
- 実行結果（ログ・JSON・隔離したセーブ）はすべて`Saved/Verification/`へ出力します。`Saved/`はGit管理外です。
- 2026-11-02に`Source/REBoarGetch/Verification/`（ローカル管理）からGit履歴をもとに復元し、現在の構成に合わせて修正しました。**修正後はどのスクリプトも実行していないため、すべて動作未検証です。**

## 必要な環境

| 項目 | 内容 |
|---|---|
| OS / シェル | Windows。`.ps1`はWindows PowerShell 5.1以上、`.sh`はGit Bash（`cygpath`を使用） |
| Unreal Engine | `REBoarGetch.uproject`の`EngineAssociation`（現在5.8）。場所は`FindEngine.ps1`が解決 |
| Editorの状態 | 対象プロジェクトのEditorを閉じた状態で実行（アセットのファイルロックを避けるため） |
| ビルド | `REBoarGetchEditor`をビルド済みであること |
| Python（`VerifyPublicApi.py`のみ） | Python 3とGit。PATHの`python`がMicrosoft Storeのスタブの場合は、UE同梱の`Engine/Binaries/ThirdParty/Python3/Win64/python.exe`を使う |
| UE Plugin | Python Editor Script Plugin（`run_ue_*.sh`から実行するスクリプト） |

### エンジンの場所

`FindEngine.ps1`が次の順で探し、エンジンのルートを出力します。

1. 環境変数`UE_ENGINE_DIR`（例：`C:\Program Files\Epic Games\UE_5.8`）
2. Epic Launcherのインストール情報（`%ProgramData%\Epic\UnrealEngineLauncher\LauncherInstalled.dat`の`UE_<バージョン>`）
3. レジストリ（`HKLM\SOFTWARE\EpicGames\Unreal Engine\<バージョン>`、ソースビルドは`HKCU\Software\Epic Games\Unreal Engine\Builds`）

見つからない場合はErrorで終了します。そのときは`UE_ENGINE_DIR`を設定してください。

## スクリプト一覧

| ファイル | 目的 | 副作用 |
|---|---|---|
| `VerifyPhase.ps1` | `REBoarGetch.Spec`の全Automation Testを実行し、`BlueprintAllowList.txt`のBlueprintをコンパイル | Editorをヘッドレスで2回起動。アセット・セーブの保存なし。ログを出力 |
| `BlueprintAllowList.txt` | `VerifyPhase.ps1`がコンパイルするBlueprint一覧 | なし（データ） |
| `PieSmoke.py` | L_Stage01 / L_GadgetLab / L_GadgetTest_Net / L_ArchiveをPIEで開き、Pause・Loadout・端末・入力ロックを確認 | PIEとLevel読み込み。アセットは保存しない。セーブは`-UserDir`の隔離先へコピーして使う |
| `StageSelectPieSmoke.py` | L_Lobbyのステージ選択（カルーセル、ロック表示、Start遷移）をPIEで確認 | PIEとStage遷移。一時的なStageConfigはメモリ上だけ。セーブは`-UserDir`の隔離先だけに書く |
| `VerifyPublicApi.py` | Blueprintから見えるUPROPERTY/UFUNCTIONと、セーブ形式に関わるソースが比較元から変わっていないか確認 | 読み取りのみ（`git show`） |
| `run_ue_py.sh` | Pythonスクリプトをヘッドレス（NullRHI）のCommandletで実行 | 実行するスクリプト次第 |
| `run_ue_gui.sh` | Pythonスクリプトを画面外描画のEditorで実行（PIEが必要なスクリプト用） | 実行するスクリプト次第 |
| `FindEngine.ps1` | エンジンの場所を出力（上記） | なし |
| `ue_log_checks.sh` | `run_ue_*.sh`が読み込むログ判定（既知エラーの例外、クラッシュ検出） | なし |
| `check_smoke_result.py` | PIEスモークの結果JSONを検証（`run_ue_gui.sh`がUE同梱Pythonで実行） | なし（読み取りのみ） |

## 実行例

プロジェクトのルートで実行します。

```powershell
# Automation Test一式とBlueprintコンパイル。-Phaseはログ名の区別に使う番号です。
powershell -ExecutionPolicy Bypass -File Tools\Verification\VerifyPhase.ps1 -Phase 1
```

```bash
# PIEスモーク。-UserDirは必須です（隔離されていなければ、PIEを始める前にErrorで止まります）。
Tools/Verification/run_ue_gui.sh Tools/Verification/PieSmoke.py -UserDir="$(cygpath -m "$PWD/Saved/Verification/PieSmokeUser")"
```

```bash
Tools/Verification/run_ue_gui.sh Tools/Verification/StageSelectPieSmoke.py -UserDir="$(cygpath -m "$PWD/Saved/Verification/StageSelectPieUser")"
```

```bash
# 比較元は必須です。PRの確認ではマージ先（origin/main）を指定します。
python Tools/Verification/VerifyPublicApi.py --baseline origin/main --stage-select
```

## 出力先

| 出力 | 場所 |
|---|---|
| `VerifyPhase.ps1`のログ | `Saved/Verification/Phase<N>-Tests.log`、`Phase<N>-Blueprint.log` |
| `run_ue_*.sh`のログ | `Saved/Verification/<スクリプト名>.log`、`<スクリプト名>_gui.log` |
| PIEスモークの結果 | `Saved/Verification/PieSmokeResults.json`、`StageSelectPieSmokeResults.json` |
| 隔離したセーブ | `Saved/Verification/PieSmokeUser/`、`StageSelectPieUser/` |

## 結果の見方

- **`VerifyPhase.ps1`**：最後まで進めば成功です。失敗時は例外で止まり、ログの場所を表示します。成功とみなす条件は次のとおりです。
  - テスト実行のEditorが終了コード0で終わること（このログには終了時サマリーが無く、既知エラーだけとは証明できないため例外は設けません）
  - `Automation Test Queue Empty N tests performed`のNが期待件数と一致し、期待するテスト名（`Private/Tests`の`IMPLEMENT_SIMPLE_AUTOMATION_TEST("REBoarGetch.Spec.…")`）がすべて`Result={Success}`で完了していること。0件ならErrorにします。Complex TestやSpecが追加された場合は自動計算できないため、`-ExpectedTests`で件数を指定するよう求めます（その場合は名前ではなく件数で照合します）。
  - クラッシュ、Assertion、Python例外がログに無いこと
  - AllowListの全アセットが存在すること
  - AllowListにはMaterial・DataAsset・StateTreeも含まれ、`CompileAllBlueprints`はそれらをコンパイルしません。そこで`.uasset`に生成クラス名（`<アセット名>_C`）を持つものだけをBlueprintとして扱います（2026-11-02時点で49件中43件）。
  - ログの`Loading and Compiling: '<パス>'`から求めたコンパイル済みの集合が、このBlueprintの集合と一致すること。漏れも余分もそれぞれ表示し、0件なら失敗にします。あわせて、エラー・警告が0件であること。
  - `.uasset`がGit LFSのポインタのまま（`git lfs pull`をしていない）の場合は、Blueprintかどうか判定できないためErrorで止まります。
  - Commandletの終了コードが1のときは、下記「既知エラーの例外」を満たす場合だけ成功として扱います。
- **既知エラーの例外**（`VerifyPhase.ps1`のBlueprintコンパイルと`run_ue_*.sh`で共通。判定は`ue_log_checks.sh`とVerifyPhase.ps1内の同じ条件）：終了コード1を成功にするのは、次をすべて満たすときだけです。
  - 終了コードがちょうど1
  - ログが閉じられ（`Log file closed`）、終了時サマリー（`Warning/Error Summary (Unique only)` … `Failure - N error(s)`）が記録されている
  - 既知の`GameFeatureData`設定エラーが実際に記録され、ログ中の`: Error:`行がすべてその既知エラーである
  - サマリーより前のError行数がNと一致する
  - Python例外、クラッシュ、Assertionが無い
  - Editor（GUI）実行のログには終了時サマリーが無いため、この例外は事実上Commandletだけに適用されます。判定できない場合は非0のままにします。
- **PIEスモーク**（`run_ue_gui.sh`から`PieSmoke.py` / `StageSelectPieSmoke.py`を実行した場合）：次をすべて満たすときだけ成功です。判定は`check_smoke_result.py`が行います。
  - UEが正常終了（0、または上記の例外）し、ログにPython例外・クラッシュが無い
  - `Saved/Verification/<スクリプト名>Results.json`が今回の実行で作られている（実行前に削除し、`-VerificationRunId`で渡した実行IDとJSONの`run_id`が一致することを確認）
  - JSONを解析でき、`error`が`null`、`complete`が`true`（最後のステップまで到達）
  - `required`の必須項目がすべて`passed`に含まれる（セーブの隔離、各Levelで進行が変わらないこと、Start遷移など）
  - `user_save_files_unchanged`が`true`（通常のセーブが実行前後で同じ）
  - ログには`[RefactorPIE] COMPLETE`または`[StageSelectPIE] COMPLETE`も出ます。`-VerificationQuit`（`run_ue_gui.sh`が付けます）があれば、終了後にEditorを閉じます。
- **`run_ue_py.sh` / `run_ue_gui.sh`の終了コード**：UEの終了コードを保存してから返します。ログが作られていない、またはPython例外・クラッシュ・Assertionがある場合は、UEが0で終わっても1を返します。実行前に、そのスクリプトのログ（と結果JSON）だけを削除し、古いファイルと取り違えないようにしています。PIEスモーク以外のGUIスクリプトには、結果JSONを求めません。
- **`VerifyPublicApi.py`**：変更を見つけると`AssertionError`で止まります。すべて一致すれば各ファイルの`preserved` / `unchanged`を出力します。

## 安全性

- 通常のセーブ（`Saved/SaveGames`）は読み取りだけで、削除も上書きもしません。PIEスモークは、通常のセーブのハッシュが実行前後で同じことを確認します。
- PIEスモークは`-UserDir`が隔離先を指していることを確認してから開始します。テスト用スロットの削除も隔離先でだけ行います。
- アセットの保存・削除・移動は行いません。`StageSelectPieSmoke.py`はEditorの`bThrottleCPUWhenNotForeground`を一時的にオフにし、終了時に戻します。
- `run_ue_py.sh`と`run_ue_gui.sh`は渡されたスクリプトをそのまま実行します。Asset変更を含むスクリプト（Plugin側の`SetupRetroAssets.py`など）を渡す場合は、そのスクリプトの副作用を確認してから実行してください。

## 現在の検証状況

| ファイル | 状況 |
|---|---|
| 全ファイル | **動作未検証**（2026-11-02の修正後は一度も実行していません。構文の静的確認のみ） |
| `PieSmoke.py` | 修正前の版は2026-10-02に4 Level・34項目で成功した記録があります（[2026-10-02時点の作業報告](https://github.com/sakamoto0508/RE-BoarGetch/blob/8a7b236/Source/REBoarGetch/RefactorReport.md)）。修正後は、対象Levelの変更（`Stage1`→`L_Stage01`）と`-UserDir`による隔離を加えています。 |
| `StageSelectPieSmoke.py` | Widget名（`Text_StageStatus`など）は、2026-10-03時点のWBP構成を前提にしています。 |

## 旧パスとの対応

過去の作業報告（`Source/REBoarGetch/RefactorReport.md`、`StageSelectRefactorReport.md`。現在は削除済みで、Git履歴のコミット`8a7b236`・`ae069f4`で参照できます）にある`Verification/<ファイル名>`は、現在は`Tools/Verification/<ファイル名>`です。報告書の中のコマンドは当時の記録で、`-ExpectedTests 8`などの値も当時のものです。
