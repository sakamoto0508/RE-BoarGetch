# ステージ開始演出（Stage Introduction）

Stage読み込み後、Gameplay開始までの演出です。
①ステージ全景 → ②特徴的な場所のカットイン（0～2カット）→ ③プレイヤーの転送と実体化 → ④TPSカメラ復帰 の順で再生します。

## 構成

| 役割 | 場所 |
| --- | --- |
| 進行（開始・スキップ・中断・GameModeへの完了通知） | `UStageIntroductionPresentationComponent`（`BP_BoarPlayerController`） |
| 見た目（カメラ・転送VFX・輪郭形成・タイトル） | `AStageIntroductionPresentationDirector` → `/Game/BP/Presentation/BP_StageIntroductionPresentation` |
| 時間配分・モード判定（純C++、Automation Testの対象） | `FStageIntroductionTimeline` |
| Mapごとのカメラ配置 | `AStageIntroductionCameraRig`（`L_Stage01` / `L_Stage02` の `Presentation` フォルダ） |
| Stage名・捕獲目標の表示 | `UBoarStageIntroductionTitleWidget` → `/Game/BP/Widget/WBP_StageIntroductionTitle` |
| 転送・実体化（ロビー到着と共通） | `/Game/DataAssets/Presentation/DA_PlayerTransfer`（`SourceArt/PlayerTransfer/README.md`） |
| 輪郭形成・実体化スキャン | `DA_PlayerTransfer` の `M_PlayerTransferForm` / `M_PlayerTransferScan`（ロビー到着と共通）。`M_StageIntroHologramForm`（`M_CaptureDataTransfer` の複製で、判定だけ反転）は以前の形成で、いまは使っていない |

Gameplayの開始（入力・Timer・AI）は `ABoarGameMode::CompleteStageIntroduction` だけが行います。
演出が完了しない場合は `StageIntroductionTimeoutSeconds` で演出を中断してから開始します。

## モード

| モード | 条件 | 構成（既定値） |
| --- | --- | --- |
| 初回 | 未クリアのStage | 全景0.8秒＋特徴的な場所0.5秒×2＋転送0.7秒＋TPS復帰0.7秒 ≒ 3.2秒 |
| 再プレイ | クリア済み（`ClearedStageIds`。訪問履歴は保存していません） | 全景0.6秒＋転送0.7秒＋TPS復帰0.6秒 ≒ 1.9秒 |
| Retry | GameOverからのRetry（遷移オプション `BoarIntro=Retry`） | 転送0.7秒＋TPS復帰0.5秒 ≒ 1.2秒 |

各モードの値は `BP_StageIntroductionPresentation` の Mode カテゴリで変えられます。全景・特徴的な場所の長さは CameraRig の各カットの Duration です。
スキップはPauseボタンです（開始演出中はPauseを開けないため）。

## 調整

- カメラ：Mapの `StageIntroductionCameraRig` を選び、Details の Overview Shot / Landmark Shots を編集します（Viewportの菱形ウィジェットでも動かせます）。座標はRigのローカル座標で、Rigは原点に置いています。
- Stageは高さ約2100～2200cmの境界壁で囲まれています。カメラは壁の内側に置いてください。

## スクリプト

Editorを閉じて実行します。

```
bash Tools/Verification/run_ue_py.sh "$PWD/SourceArt/StageIntroduction/Scripts/ue_setup_stage_introduction.py" -introstep=assets
bash Tools/Verification/run_ue_py.sh "$PWD/SourceArt/StageIntroduction/Scripts/ue_setup_stage_introduction.py" -introstep=maps
```

`maps` はCameraRigの値をスクリプトの初期値で上書きします。Editorで調整した後は再実行しないでください。

構図の確認（PIEなし、Editor Viewportの固定カメラ。出力は `Screenshots/`、git管理外）：

```
MSYS_NO_PATHCONV=1 UnrealEditor.exe REBoarGetch.uproject -ExecutePythonScript=<abs>/SourceArt/StageIntroduction/Scripts/capture_intro_shots.py -unattended -nosplash -RenderOffscreen -Windowed -ResX=1600 -ResY=900 -NoSound -IntroCapLevel=/Game/Level/L_Stage01
```
