# Special Coin（特別コイン）

採用デザイン「A-3' GOLD GADGET CHIP」を簡易に再現したステージ配置用のコイン。
8枚歯の金色の歯車、濃紺の円盤、浮き彫りの金色のレンチ、内周のシアンの細い発光リング、短い回路線でできている。表と裏は同じ見た目。
色（sRGB）：金 `#FFC83D`、ハイライト `#FFF2A0`、側面の陰 `#D38B00`、円盤 `#0B2A56`、リング `#5FF4FF`。

## UE Asset
| 種類 | 場所 |
|---|---|
| Mesh | `/Game/Art/Meshes/SpecialCoin/SM_SpecialCoin`（約 2,100 tris、直径 49 cm、厚さ 10 cm、Collision なし。Slot は Navy / Gold / Glow） |
| Material | `M_SpecialCoin`、`MI_SpecialCoin_Gold` / `_Navy` / `_Glow`（同じフォルダ。発光を持つのは Glow だけで、強さは控えめ） |
| VFX | `/Game/REBoarGetch/Art/VFX/SpecialCoin/NS_SpecialCoinCollect`（取得時の星 8 粒）、`NS_SpecialCoinTwinkle`（待機中のきらめき 1 粒）。どちらも `NS_CaptureImpact` を複製し、数・寿命・大きさ・重力だけを調整した。色は `User.Color` で C++ から渡す |
| BP | `/Game/BP/SpecialCoin/BP_SpecialCoin`（`ASpecialCoin` の子。CoinRoot → Visual（`USpecialCoinPresentationComponent`）→ CoinMesh。取得判定 `CollectTrigger` は CoinRoot の直下で、半径 60 cm） |
| UI アイコン | `/Game/UI/Result/T_Result_IconCoin`（既存のアセットの中身だけを新デザインに差し替えた。参照・圧縮設定は変更していない） |
| 配置 | `BP_BoarGameMode.SpecialCoinClass = BP_SpecialCoin`、`DA_Stage01Config.SpecialCoinDefinitions = Stage01_Coin_001 @ Stage01_CoinSpawn_001`（L_Stage01 の見張り台。床から 60 cm の高さ） |

## 見た目の仕組み
- 金色の陰影は頂点カラーで付けている（R：面取りのハイライト、G：側面の陰）。`M_SpecialCoin` がこれで BaseColor / HighlightColor / ShadowColor を混ぜる。
- 取得時の白金色の発光は Custom Primitive Data 0（`CollectGlow`）。`USpecialCoinPresentationComponent` が子の Mesh に値を渡すので、MID は作らない。
- 回転（144°/秒）・浮遊（±6 cm、周期 1.75 秒）・取得演出（0.5 秒）は `USpecialCoinPresentationComponent` が Visual の相対 Transform だけを動かして表現する。取得判定は動かない。調整値は BP_SpecialCoin の Visual の Details にある。
- 取得 SE は未設定（`CollectSound` の枠だけがある）。専用の SE ができたらそこに設定する。
- RetroRender の頂点スナップは、パッチを当てた親 Material にしか効かない。M_SpecialCoin にはパッチを当てていないので、コインにはポストプロセスだけがかかる。

## 再生成の手順（Editor を閉じて実行）
1. `blender -b --factory-startup --python Scripts/build_special_coin.py`（SourceArt/SpecialCoin で実行）→ `Blend/`、`FBX/SM_SpecialCoin.fbx`、`Textures/T_Result_IconCoin.png`、`Screenshots/`、`Logs/build_special_coin.json`
2. `MSYS_NO_PATHCONV=1 bash Tools/Verification/run_ue_py.sh "$PWD/SourceArt/SpecialCoin/Scripts/ue_setup_special_coin.py" -coinstep=assets`（Mesh、Material、MI、アイコン）
3. 同じコマンドを `-coinstep=niagara` で実行（VFX）
4. 同じコマンドを `-coinstep=wire` で実行（BP、GameMode、DA_Stage01Config）
5. 見た目の確認（PIE なし）：`UnrealEditor.exe REBoarGetch.uproject -ExecutePythonScript=<abs>/Scripts/capture_special_coin.py -unattended -nosplash -RenderOffscreen -Windowed -ResX=1600 -ResY=900 -NoSound` → `Screenshots/ue/`

`ue_survey_special_coin.py` は作業前に行った既存 Asset の調査（読むだけ）。
SourceArt の PNG、`Screenshots/`、`Logs/` は git の管理対象外。アイコンは手順 1 で再生成できる。

## 注意
- `M_SpecialCoin` は、既にあれば作り直さない。作り直すときは .uasset をディスクから消してから手順 2 を実行する（commandlet で `delete_all_material_expressions` を使うと落ちる）。
- 手順 3 は保存したあと、終了処理で ToolsetRegistry の Assertion により exit 3 になる。値と VM の Compile は、別のプロセスで `GetEmitterInputValues` / `GetSystemCompileState` を読んで確かめる。
- 手順 4 で `saved: false` になったら、別の UnrealEditor プロセスがファイルを開いている（ログに MoveFile Error 32 が出る）。そのプロセスが終わってから実行し直す。
- `SourceArt/ResultUI` の `build_textures.js` を再実行すると、旧デザイン（星のコイン）の `T_Result_IconCoin.png` が作られる。UE に取り込むのはこのフォルダの PNG。
