# Playerの接地面別足音（Tools/Footstep）

Playerの足音を、足元の地面のSurface Typeに応じて切り替えるためのアセット設定スクリプトです。ボアの足音は対象外です。

## 仕組み

1. 歩行・走行Animationの接地フレームにある`AnimNotify_BoarFootstep`が通知する。
2. `UPlayerFootstepAudioComponent`が足のBone位置から下へ1本だけLine Traceし、当たった面のPhysical MaterialからSurface Typeを得る。
3. `BP_PlayerCharacter`の **Player Audio > Footstep Surface** から、そのSurface Typeの音源を選ぶ（未登録・音源なし・材質未設定・Trace失敗は既定の**Footstep**）。
4. `BoarAudioManagerSubsystem`へ再生を要求する。

## Surface Type

`Config/DefaultEngine.ini`の`[/Script/Engine.PhysicsSettings]`（Project Settings > Physics > Physical Surface）で定義しています。

| Surface Type | 名前 | Physical Material | 主な地面Material |
|---|---|---|---|
| SurfaceType1 | Grass | `PM_Footstep_Grass` | `MI_Grass_Stage01`、`MI_S01R_GrassLight` |
| SurfaceType2 | Dirt | `PM_Footstep_Dirt` | `MI_Ground_Stage01_Damp`、`MI_Ground_Stage01_Dry` |
| SurfaceType3 | Rock | `PM_Footstep_Rock` | `MI_S01_Nature_Cliff`、`MI_S01_Quality_Stone`、`MI_RockCliffs`、`MI_Rock` |
| SurfaceType4 | Wood | `PM_Footstep_Wood` | `MI_S01R_Wood*`、`MI_TreeTrunk`、`MI_PineTreeTrunk`、`MI_TreeWood` |
| SurfaceType5 | LabFloor | `PM_Footstep_LabFloor` | Lobbyの`MI_HubFloor_Tile`・`MI_Hub_*`・`MI_HubGate_*`、Stageの`MI_S01_Quality_*`（研究施設・檻の広場） |

Physical Materialは`/Game/REBoarGetch/Physics/Footstep/`にあり、摩擦・反発などはエンジン既定値のままです（Surface Typeだけが異なります）。Material InstanceはPhys Materialと**Override Phys Material**の両方を設定しています（Overrideが無いと親Materialの値が使われます）。

`InportAssets`配下のMaterial（`MI_S01R_*`、`MI_Rock*`、`MI_*Tree*`）はGit管理外のため、この割り当てはローカルにだけ残ります。別環境では`PlayerFootstepSurfaces.py`の`apply`を実行し直してください。割り当てが無い地面でも既定の足音で鳴ります。

## 音源の差し替え

1. 音源をImportする（例：`/Game/REBoarGetch/Audio/SE/Player/Footstep/`）。
2. `BP_PlayerCharacter`のClass Defaults > **Player|Audio > Player Audio > Footstep Surface > Surface Footsteps**で、対象Surfaceの**Sounds**へ追加する。複数入れると1歩ごとに選び直し、直前と同じ音は避けます。
3. 音量・高さは項目ごとの**Volume Multiplier**・**Pitch Multiplier**、1歩ごとの揺らぎは**Footstep Volume Variation**・**Footstep Pitch Variation**で調整します。揺らぎを持つSound Cueを使う場合は揺らぎを1〜1にして二重に揺らさないでください。

## スクリプト

エディターを閉じてから、プロジェクトのルートで実行します。

```bash
PFS_STEP=apply  Tools/Verification/run_ue_py.sh "$(cygpath -m "$PWD/Tools/Footstep/PlayerFootstepSurfaces.py")"
PFS_STEP=verify Tools/Verification/run_ue_py.sh "$(cygpath -m "$PWD/Tools/Footstep/PlayerFootstepSurfaces.py")"
```

| Step | 内容 | 副作用 |
|---|---|---|
| `apply` | Physical Materialの作成、地面Materialへの割り当て、Surface Footstepsの項目追加 | 変更があるアセットだけ保存。再実行しても既存の音源設定は消えません |
| `verify` | 割り当て・Physical Materialの値・Player Audioの読み戻し | なし |

結果は`Saved/Verification/PlayerFootstepSurfaces_<step>.json`に出力します。

## 実際の地面での判定の確認

ヘッドレスEditorではWorldがTickしないため、Mapと一緒に初めて読み込まれたPhysical MaterialがScene Queryに反映されず、地面を調べても正しい結果になりません。実際の判定は`-game`で対象Levelを開き、調査用テストで確認します（合否は出さず、Surface Typeごとの点数をログへ出します）。

```bash
MSYS_NO_PATHCONV=1 "<Engine>/Binaries/Win64/UnrealEditor-Cmd.exe" "$(cygpath -m "$PWD/REBoarGetch.uproject")" /Game/REBoarGetch/Levels/Stage01/L_Stage01 \
  -game -unattended -NullRHI -nosplash -nosound "-ExecCmds=Automation RunTests REBoarGetch.Survey.FootstepSurfaces" \
  "-TestExit=Automation Test Queue Empty" -abslog="$(cygpath -m "$PWD/Saved/Verification/FootstepSurvey.log")"
grep -a FootstepSurvey Saved/Verification/FootstepSurvey.log
```
