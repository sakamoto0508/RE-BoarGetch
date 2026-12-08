# プレイヤー転送・実体化演出（共通）

プレイヤーが別の場所から転送されてくる演出です。ロビーへの到着（タイトルから・ステージから）とステージ開始の転送で、同じAssetを使います。
どの経路も同じ1.2秒の流れです。ステージクリア時の転送（消える側）も同じAssetを逆向きに使います（下の「ステージクリア」）。

| 時刻 | 区間 | 見た目 |
| --- | --- | --- |
| 0.00～0.30秒 | エネルギー収束 | 足元に白い芯＋シアンの光の大きなリングが灯り、渦を巻く光の筋と粒が体の軸へ集まる。光柱が立つ |
| 0.30～0.55秒 | 輪郭形成 | 発光したプレイヤーの輪郭がグリッド状に現れ、セルが点いていく（光の筋は細く流れ込み続ける） |
| 0.55～0.70秒 | 転送フラッシュ・実体化 | 強い閃光とリングの拡散、飛び散る光。白いスキャン線が頭から足元へ下り、通った所から実体化する |
| 0.70～1.20秒 | 残留エネルギー | 体に残った発光が引き、光の粒が揺らぎながら昇って消え、足元のリングが薄れて通常状態へ戻る |

## 構成

| 役割 | 場所 |
| --- | --- |
| 見た目の定義（VFX・Material・SE・色・区間の割合） | `UBoarPlayerTransferProfile` → `/Game/DataAssets/Presentation/DA_PlayerTransfer` |
| Playerの隠し・輪郭形成・実体化スキャン・残留の発光・復元（値型、各Directorが所有） | `FBoarPlayerMaterialization` |
| 輪郭形成（同じ姿勢の代理Meshへ掛ける） | `/Game/REBoarGetch/Art/VFX/PlayerTransfer/M_PlayerTransferForm` |
| 実体化スキャンと残留の発光（元のMeshのOverlay） | `/Game/REBoarGetch/Art/VFX/PlayerTransfer/M_PlayerTransferScan` |
| 転送VFX | `/Game/REBoarGetch/Art/VFX/PlayerTransfer/NS_PlayerTransfer`（足元・拡がる・スキャンのリングは `M_PlayerTransferRing`。`MI_PlayerTransferRing` は旧リングで、いまはどのEmitterも使っていない） |
| ロビー到着の進行（入力ロック・タイムアウト・中断） | `ULobbyArrivalPresentationComponent`（`BP_BoarPlayerController`） |
| ロビー到着の見た目 | `ALobbyArrivalPresentationDirector` → `/Game/BP/Presentation/BP_LobbyArrivalPresentation` |
| ステージ開始の転送 | `AStageIntroductionPresentationDirector` の転送区間（`SourceArt/StageIntroduction/README.md`） |
| ステージクリアの転送（消える側） | `AStageClearPresentationDirector` の発光・分解区間（`BP_StageClearPresentation` の Transfer Profile） |

ロビー到着は、遷移オプション `BoarArrival=Title|Stage` があるときだけ再生します（`ABoarTitlePlayerController::BeginLobbyTransition` と
`ABoarPlayerController::ReturnToLobby` が付けます）。施設ポータルからの帰還、Mapの直接起動、PIEでロビーを開いたときは再生しません。
ステージ進行を持つLevel（`ABoarGameMode`）では、ロビー到着の演出は動きません。

## 時間

| 経路 | 長さ（既定値） | 値の場所 |
| --- | --- | --- |
| タイトル → ロビー | 転送0.7秒＋残留0.5秒 ＝ 1.2秒 | `BP_LobbyArrivalPresentation` の From Title Timing |
| ステージ → ロビー | 転送0.7秒＋残留0.5秒 ＝ 1.2秒 | `BP_LobbyArrivalPresentation` の From Stage Timing |
| ロビー → ステージ | 転送0.7秒（どのモードも）＋TPS復帰0.7 / 0.6 / 0.5秒（初回 / 再プレイ / Retry、残留はこの間に引く） | `BP_StageIntroductionPresentation` の Mode |

転送区間の中の割合は `DA_PlayerTransfer` の Timing で共通です（Form Start 0.43＝0.30秒で輪郭形成の開始、Solidify Start 0.79＝0.55秒でフラッシュと実体化スキャン）。
残留の長さは `DA_PlayerTransfer` の VFX Tail Duration（0.5秒）です。これらの値は `ue_setup_player_transfer.py` の TRANSFER_SECONDS / FORM_SECONDS / FLASH_SECONDS / TAIL_SECONDS から設定します。
ロビー到着は、遷移の画面効果（ACF）が開き終わるまで時間を進めません。入力は演出の終わりで解放し、6秒（`TimeoutSeconds`）で必ず打ち切ります。

## ステージクリア

`BP_StageClearPresentation` の Transfer Profile に `DA_PlayerTransfer` を設定すると、勝利ポーズの後の消失がこの演出になります（到着の逆の順）。

| 区間（BPのTimelineが呼ぶ関数） | 見た目 |
| --- | --- |
| 発光 `BeginGlow(RampDuration)` | エネルギー収束。足元のリングと光の筋が集まり、体が発光する（`M_PlayerTransferScan` を全身に、強さを上げる） |
| 分解の開始 `BeginDissolve(Duration)` | 転送フラッシュ。白いスキャン線が頭から足元へ下り、通った所からグリッドの輪郭に変わる（Durationの最初の20%） |
| 分解の残り | グリッドの輪郭（`M_PlayerTransferForm` の代理Mesh）が薄れて消える（Durationの70%で消え切る） |
| 消失の後 | 残留エネルギー。光の粒が昇り、リングが薄れる（`DA_PlayerTransfer` の VFX Tail Duration） |

長さは従来どおり `BP_StageClearPresentation` のTimelineが決めます（`DA_PlayerTransfer` の Timing の割合は使いません）。
色・大きさ・VFX・Materialは `DA_PlayerTransfer` のものを使い、SEはクリア演出側の既存の設定のままです。
Transfer Profile が設定されている間、Directorの Data Material・Transfer VFX・Data Fragment VFX・Glow Material（旧来の消失演出）は使いません。
Transfer Profile を空にすると旧来の消失演出に戻ります。設定は `ue_setup_player_transfer.py -ptstep=assets` が行います。

## Editorでの調整

- 色・大きさ・SE：`DA_PlayerTransfer`（Color / Core Color / VFX Scale / Start Sound / Materialize Sound）
- フラッシュ・残留粒子の量や強さ：`NS_PlayerTransfer` の User Parameters
  （ConvergeRate・ConvergeRadius・StreakSize・GatherRate・GatherSize・RingSize・PillarOpacity・FlashSize・FlashOpacity・FlashRingSize・
  ScanRingSize・SparkCount・MoteCount・MoteSize）。
  User.Color / CoreColor / Radius / Height / FormTime / FlashTime / ScanDuration / TailDuration は C++ が毎回上書きするため、ここでは変えません。
- 輪郭のグリッド：`M_PlayerTransferForm` / `M_PlayerTransferScan` の GridCell（セルの大きさcm）・LineWidth（線の太さ）、スキャン線の太さは BandWidth。
- リングの形（半径・白い芯の幅・シアンの光の広がり・内側の光・明るさ）：`M_PlayerTransferRing` の Radius / CoreWidth / GlowWidth / InnerFill / Intensity。
  Material（Ring / Form / Scan）は既存なら作り直さないため、スクリプトでコードや既定値を変えたときは、その `.uasset` を消してから `vfx` を実行します。
- 経路ごとの長さ：上の表の値。ロビー到着を止める場合は `BP_BoarPlayerController` の LobbyArrivalPresentation → Enabled をOFF。

SE：開始は `SFX_Capture_Transfer`（捕獲転送と同じ音）、実体化は `Cyber15-4__mp3cut_net_`（クリア演出の転送完了と同じ外部音声、`SourceArt/Audio/ExternalAudio.json`）。
残留粒子が消えるときの音は、合う既存の音が無いため未設定です。

## スクリプト

Editorを閉じて実行します。再実行しても同じ結果になります（`vfx` はNiagaraの値を作り直すため、Editorで変えたUser Parameterの既定値は戻ります）。

```
bash Tools/Verification/run_ue_py.sh "$PWD/SourceArt/PlayerTransfer/Scripts/ue_setup_player_transfer.py" -ptstep=vfx
bash Tools/Verification/run_ue_py.sh "$PWD/SourceArt/PlayerTransfer/Scripts/ue_setup_player_transfer.py" -ptstep=assets
```

3つの遷移の確認動画（PIEなし、`-game` の固定タイムステップで実際の遷移を撮る。出力は `Preview/`、git管理外）。

```
sh SourceArt/PlayerTransfer/Scripts/capture_player_transfer.sh
```

ステージクリアは `-PlayerTransferClips=stage_clear` を付けたときだけ撮ります（ステージで通常の捕獲と同じ経路でBoarを檻へ入れてClearさせる。進行セーブは撮影後に戻す）。
到着先を最初のLevelとして直接撮る（遷移の画面効果なし）：`PT_MAP='/Game/Level/L_Lobby_Redesign?BoarArrival=Stage' sh ...capture_player_transfer.sh -PlayerTransferDirect=return`（title / return / stage）。
`-PlayerTransferTrace=1` で1枚ごとのWorld時刻と到着演出の段階をログへ出します。

注意（2026-12-08時点）：
- UMGのアニメーション（ステージ名の表示など）はSlateの実時間で進むため、動画では実際より速く写ります。長さはログで確かめてください。
- この撮影方法（エディタのバイナリでの `-game`）では、輪郭形成（`M_PlayerTransferForm` の代理Mesh）が写らないことがあります。
  初回使用時のシェーダー準備が形成区間（約0.3秒）に間に合わず、準備前は描画が省かれます（`r.PSOPrecache.ProxyCreationWhenPSOReady=0` では既定Materialの灰色で写る）。
  一時停止して数秒待つと正しく写ることは確認済みです。ステージ開始演出の既存のホログラムも同じです。見た目はPIEで確認してください。
- ロビーでは、この撮影方法だとNiagaraが一切写りません（2026-12-09確認）。転送VFXだけでなく既存の `NS_CaptureTeleport` も同じで、
  Componentは再生中・描画判定ありです。霧を消しても、生成後に実時間で6秒待っても変わらず、原因は未特定です。ロビーでの見た目はPIEで確認してください。
  ステージでは同じVFXが写ります（リング・光柱・フラッシュ）。
