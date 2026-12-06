# Cage State（檻の破壊・機能停止・復旧の演出）

檻が壊れたときの「電気ショートによる機能停止」と、復旧するときの「ホログラムによるデジタル再構築」の演出です。
HP・破壊・復旧の判定、復旧までの待ち時間（`RespawnDelay`）、Boar の解放、収容数は `ACage` が決めます。演出はその通知と復旧 Timer の残り時間に従うだけで、Gameplay の値は変えません。

## 時間配分（`FCageStatePresentationTimings`、BP_Cage の CagePresentation → State|Timing で調整）
| 時刻 | 内容 |
|---|---|
| 0.00 秒 | 破壊（`ACage` の破壊 SE）。電気が柵を走り始める |
| 0.00～0.15 秒 | 青白い放電（Arcs）が柱・上下の枠に順に現れる。Material も青白く明滅する |
| 0.15～0.25 秒 | 四隅の短い発光・火花・青白い光（Burst） |
| 0.25～0.60 秒 | 柵と上部構造が上から消える。消える位置に光る線とデータ粒子 |
| それ以降 | 台座（高さ 64 cm まで）だけが残る。ランプは消え、四隅のキャップが赤い警告灯として約 1 秒周期で点滅する（Material の Time。C++ では点滅させない）。常に出し続ける Particle はない |
| 復旧の 0.8 秒前 | 台座の再起動（シアンの明滅）。再構築 SE（`ReconstructSound`、未設定） |
| 復旧の 0.6 秒前 | 今の檻と同じ形のシアンのホログラムが現れ、下から実体化していく（0.1 秒前に組み上がる） |
| 0.00 秒（復旧） | `ACage` の復旧（復旧 SE）。元の Material へ戻し、台座から青白いリングが広がる（0.25 秒） |

- 復旧までの残り時間は `ACage::GetRespawnRemainingSeconds()`（復旧 Timer）だけを正本にしています。Pause や Stage 停止（Clear／GameOver）で Timer が止まると、ホログラムもその位置で止まります。見た目だけが先に復旧することはありません。
- 復旧待ちが 1.4 秒（消失 0.6 秒＋再構築 0.8 秒）より短いときは、順序を保ったまま全体を縮めます。0 秒なら破壊側の演出を省き、復旧リングだけを出します。
- 復旧の直後にまた壊れても、前回の演出は引き継ぎません。檻ごとに Component が独立しているので、複数の檻は互いに影響しません（MPC は使っていません）。
- Retry・Level 遷移・Actor 破棄（EndPlay）では、差し替えた Material を戻し、再構築の VFX を止めます。

## 見た目の仕組み
- 破壊中だけ、檻のすべての StaticMeshComponent（`SM_Cage` と旧格子 Mesh `cage`）の全 Slot を `MI_CageFrameState` の MID に差し替えます。Mesh は分割していません。
  - Actor 原点からの高さで実体を切り取ります。`SM_Cage` は `DisabledBaseHeight`（64 cm）より下を台座として残し、他の Mesh はすべて消えます。残したい Mesh には Tag `CageKeepWhenBroken` を付けます。
  - 切り取った上は、今の檻と同じ Mesh をホログラム（4x4 の固定スクリーンドア＋走査線、シアンの発光）で描きます。形が今のモデルとずれることはありません。
  - 元の色は元 Material の `Tint`（SM_Cage）か `DiffuseColor`（旧格子 Mesh）から引き継ぎます。
  - RetroRender の頂点スナップ（`MF_RetroVertexSnap`）は `M_Cage_Navy` から複製した配線をそのまま使っています。
- 復旧時は元の Material に戻すので、通常時の描画は今までと同じです。

## UE Asset
| 種類 | 場所 |
|---|---|
| Material | `/Game/Art/Materials/Cage/M_CageFrameState`、`MI_CageFrameState`（色・強さ・点滅周期・走査線は MI で調整） |
| VFX Material | `/Game/REBoarGetch/Art/VFX/Cage/M_CageElectricArc`（放電）、`M_CageDataBit`（データ粒子）。火花・発光・リングは既存の `M_CageExplosionSpark` / `Flash` / `Shock` を色を変えて使う |
| VFX | `NS_CageShortCircuit`（Arcs / Flash / Sparks / Light / Bits）、`NS_CageReconstruct`（Bits）、`NS_CageRestoreRing`（Ring / Sparkle）。同じフォルダ。World Space で檻の原点に出し、大きさ・時刻は C++ が User 変数で渡す |
| 旧 VFX | `NS_CageBreak`（爆発）は削除せずに残してあるが、どこからも使っていない |

## 再生成の手順（Editor を閉じて実行）
1. `MSYS_NO_PATHCONV=1 bash Tools/Verification/run_ue_py.sh "$PWD/SourceArt/CageState/Scripts/ue_setup_cage_state.py" -cagestep=materials`
2. 同じコマンドを `-cagestep=niagara` で実行（VM の Compile 結果は `Saved/CageState_niagara.txt` の `GetSystemCompileState`）
3. シェーダーの確認：`UnrealEditor-Cmd REBoarGetch.uproject -run=pythonscript -script=<abs>/Scripts/ue_verify_cage_state_shaders.py -unattended -nosplash -AllowCommandletRendering -abslog=<log>`（`-NullRHI` を付けない）。ログに `Failed to compile Material` が無ければ成功
4. BP_Cage の確認と保存し直し：`run_ue_py.sh` で `Scripts/ue_wire_cage_state.py` → `Logs/ue_wire_cage_state.json`
5. 見た目の確認（PIE なし）：`UnrealEditor.exe REBoarGetch.uproject -ExecutePythonScript=<abs>/Scripts/capture_cage_states.py -unattended -nosplash -RenderOffscreen -Windowed -ResX=1600 -ResY=900 -NoSound -CageCapMode=states` → `Screenshots/ue/states_*.png`。Editor では Tick しないので Niagara は写らない。警告灯は点灯側で止めて撮る

`ue_survey_cage*.py` は作業前に行った既存 Asset の調査（読むだけ）。`Screenshots/` と `Logs/` は確認用の出力で、git の管理対象外です。

## 注意
- Material は既にあれば作り直しません。作り直すときは .uasset をディスクから消してから手順 1 を実行します（commandlet で `delete_all_material_expressions` を使うと落ちます）。`MI_CageFrameState` は親を参照し直すだけなので消さなくてよいです。
- 旧格子 Mesh（`/Game/InportAssets/檻/cage`）は git の管理対象外の InportAssets にあります。この Mesh が無い環境では、`SM_Cage` だけが状態演出の対象になります。
- 再構築 SE（`ReconstructSound`）は未設定です。専用の SE ができたら BP_Cage の CagePresentation に設定します。破壊・復旧の SE は `ACage` の `DestroyedSound` / `RestoredSound` のままです。
