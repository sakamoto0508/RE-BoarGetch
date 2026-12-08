# タイトルムービー（Title Movie）

タイトル画面の背景で流すリアルタイムのLevel Sequenceです。
起動直後に **イントロ（15秒）** を1回流し、その後は **背景ループ（20秒）** を繰り返します。
コンセプトは「ドタバタ捕獲劇」で、イノシシ3体（どれも通常のボアの見た目）をプレイヤーが網を持って追いかけます。

ロゴと PRESS START はこのMapには入れていません。UMG側で重ねます（後述の `LogoIn` マーカーを参照）。

## アセット

| アセット | 役割 |
| --- | --- |
| `/Game/Level/L_Title` | `L_Stage01` をテンプレートにして作ったタイトル用のMapです。ゲーム用のActor（PlayerStart・NavMesh・SpawnPoint・檻・ステージ導入カメラ）は除いてあり、GameModeは `BP_GM_Title`（タイトル画面の進行、`SourceArt/TitleScreen` を参照）です。`L_Stage01` 本体は変更していません。 |
| `/Game/Cinematics/Title/LS_Title_Intro` | イントロです。15秒、450フレーム（30fps）。最後のフレームで止まります（Pause At End）。Auto Play は切ってあり、タイトル画面のControllerが再生します。 |
| `/Game/Cinematics/Title/LS_Title_IdleLoop` | 背景ループです。20秒、600フレーム。無限ループします（Loop Count -1）。 |
| `/Game/Cinematics/Title/BP_TitleMovieBoar` | 見た目だけのイノシシです。SkeletalMesh、足元の土煙（`NS_FootstepDust` ×3）、急ブレーキの土煙、「！」アイコン（`MI_BoarDiscoveryIcon` のBillboard）を持ちます。 |
| `/Game/Cinematics/Title/BP_TitleMoviePlayer` | 見た目だけのプレイヤーです。網は別の SkeletalMeshActor で、`hand_r_net_socket` に付けています。 |

演出用のActorは、AI・NavMesh・入力・当たり判定・捕獲・HUDを持ちません。位置・アニメーション・表示・エフェクトは、すべてSequenceのキーで動かします。
`PlayerCharacter` と `BoarBase` には手を入れていません。

L_Title 内の演出用Actorは、Outliner の `TitleMovie` フォルダにまとめてあります（ラベルは `TitleMovie_*`、Actor Tag は `TitleMovie`）。

## カット構成（イントロ）

| カット | 時間（秒） | 内容 |
| --- | --- | --- |
| CUT01 | 0.0–3.0 | 全景をクレーンで見下ろします。群れが歩き出します。ステージ手前の木の上は高いまま通り、最後に下がります。 |
| CUT02 | 3.0–5.0 | 走る群れを横から並走して撮ります。 |
| CUT03 | 5.0–6.15 | イノシシの顔のアップです。急ブレーキの後に「！」が出て、発見SEが鳴ります。 |
| CUT04 | 6.15–11.0 | 追いかけっこです（3カット）。9.5秒に網を振り、イノシシがかわします。 |
| CUT05 | 11.0–12.9 | イノシシがカメラへ突進し、顔で画面を塞いでワイプします。 |
| CUT06 | 12.9–15.0 | Stage 1 の広い画です。上側の空をロゴと PRESS START に空けています。 |

CUT06（12.9–15.0秒）は、背景ループの 17.9–20.0秒と同じ動きです。
そのため、イントロの最後のフレームと背景ループの最初のフレームで、キャラクターの位置とアニメーションの位相がつながります。

背景ループは CUT06 のカメラ1台で、プレイヤーとボア3体が楕円のコースを2周し、8.0秒に網を振ります。
カメラはゆっくり揺れます。風車の羽根は 36°/秒 で回るので、20秒で羽根の向きもそろいます。

## タイトル画面との関係

イントロ・背景ループの再生と切り替え、ロゴ・PRESS START の表示は、タイトル画面（`SourceArt/TitleScreen/README.md`）の `ABoarTitlePlayerController` が行います。

- 両方の LevelSequenceActor（`TitleMovie_LS_Intro` / `TitleMovie_LS_IdleLoop`）は Map に置いてあり、Controller は Sequence アセットで探します。
- イントロの終了（またはスキップ）で、イントロを最終フレームへ移して Stop し、背景ループを 0フレームから再生します。
  Intro は Pause At End で止まるので、Stop しないと評価が続きます。同じActorを2つのSequenceが動かすと値が平均され、キャラクターが小さい円を回ったり、進行方向と違う向きで走ったりします。
- `LS_Title_Intro` の 12.9秒（387フレーム）の Marked Frame `LogoIn` で、ロゴの登場が始まります。
- Sequence の設定で、プレイヤーとHUDを隠し、入力を無効にしています。
- `capture_title_movie.sh` は GameMode を `GameModeBase` に差し替えて開くので、タイトル画面の進行は動きません（撮影はSequenceだけを1フレームずつ進めます）。

## 音

| 音 | 時間 | アセット |
| --- | --- | --- |
| 発見SE | イントロ 5.05秒 | `/Game/InportAssets/Audio/SE/soundshelfstudio-ui-enemy-detected-alert-535381`（音量0.6） |
| 網を振る音 | イントロ 9.5＋0.68秒、ループ 8.0＋0.68秒 | `/Game/InportAssets/Audio/SE/Motion-Swish02-1`（音量2.19） |

`InportAssets` はGit管理外です。別の環境では、このフォルダを入れないと音が鳴りません。

タイトルBGM、足音、ロゴのSEは、プロジェクトに使える素材が無いため入れていません。

## 土煙（Niagara）

走りの土煙は `NS_FootstepDust`、踏ん張りの土煙は `NS_BoarBrakeDust` を、演出用BPのNiagara Componentから出しています（`Dust0`～`Dust5`、`BrakeDust`・`BrakeDust1`）。
ゲーム本編のように足音ごとには出ません。次の制約があるためです。

- Niagara System Track は Sequence 全体で評価され、Trackの最初の Section しか使いません。1つの Component には「1つの区間」しか割り当てられません（同じ Component に Track を複数足すと、互いに止め合います）。
- `NS_FootstepDust` は1回のBurstの後、Loop Duration（1.5秒）が終わるまで完了しません。

そのため、走っている1区間につき2つの Component を0.75秒ずらして起動し、区間の初めに土煙を出しています（Age Update Mode は Tick Delta Time）。
1体が持てる区間は3つ、踏ん張りは2回までです。超えると build がエラーで止まります。
足音ごとに出すには、Sequencer の Event Track（Director Blueprint）から Spawn するか、間隔の短い土煙のNiagaraを別に用意する必要があります（どちらも未実装）。


## 性能

計測方法と結果（2026-12-08、エディタのバイナリで `-game`・1920×1080・オフスクリーン）は、作業報告にまとめています。

- 演出用Actorはすべて Map に置いてあり、再生中に Spawn・Load・検索はしません。
- 背景ループを3周させても、Actor・Component・Niagara Component・Audio Component の数は増えませんでした。
- 初回は各 Niagara System の初回起動時のコンパイル（エディタのバイナリのみ）で、20～50ms のヒッチが出ます。パッケージ版では出ない想定です（未確認）。

## 調整のしかた

振り付け・カメラ・タイミングは、すべて `Scripts/title_movie_choreo.py` の定数にあります（Unreal に依存しない純粋な Python）。
値を変えたら build を再実行してください。Sequence の中身（Binding・Track・Key）は毎回作り直します。
エディタで直接キーを編集した場合、build を再実行するとその変更は消えます。

- 足が滑らないように、移動速度 ÷ `FOOT_SPEED` でアニメーションの再生速度を決めています。速度を変えるときは `FOOT_SPEED` の表を参照してください。
- 地面の高さは build 時に Line Trace で取っています。キャラクターのコースを変えたら、`Saved/TitleMovie/build_report.json` の `ground.misses` が 0 であることと、`z_step_max` が大きくなっていないことを確かめてください。

## スクリプト

エディタを閉じて実行します（L_Title を開いたままだと保存できません）。スクリプトのパスは絶対パスで渡してください。

```
Tools/Verification/run_ue_gui.sh "$PWD/SourceArt/TitleMovie/Scripts/build_title_movie.py"
```

- `L_Title` が無ければ `L_Stage01` から作ります。既にあれば作り直さず、演出用のActorだけをそろえます。
- このスクリプトが作った印（Metadata Tag `TitleMovieGenerated`）の無い同名アセットがある場合は、上書きせずに止まります。
- 結果は `Saved/TitleMovie/build_report.json` に出ます（キー数・地面のTraceの失敗数・各キャラクターの高さの段差など）。

確認用の連番PNG・動画（PIEなし。L_Title をゲーム（`-game`）で開き、固定タイムステップ 1/30秒で再生して1フレームずつ撮ります）：

```
sh SourceArt/TitleMovie/Scripts/capture_title_movie.sh
node SourceArt/TitleMovie/Scripts/compose_preview.js
"C:/Program Files/Blender Foundation/Blender 5.2/blender.exe" -b --factory-startup --python "$PWD/SourceArt/TitleMovie/Scripts/encode_preview.py"
```

- `capture_title_movie.sh` は `-TitleMovieRes=960x540`、`-TitleMovieSequences=intro,loop` を受け付けます。ログは `Saved/TitleMovie/capture_title_movie.log` です。
- エディタの Sequencer で時刻を飛ばして撮ると、SkeletalMesh の姿勢が更新されません。歩きや走りが止まって写り、土煙も出ません。そのため、ゲームで再生したものを撮ります。RetroRender の画面効果も、ゲームと同じように写ります。
- `compose_preview.js` は、仮のロゴ（`SourceArt/TitleLogo/Textures/T_TitleLogo.png`）を重ねた連番とGIFを作ります。ロゴの重ね方は確認用の仮のもので、本番はUMGで作ります。
- `encode_preview.py` はBlender内蔵のFFmpegでMP4にします（音は入りません）。
- 出力は `SourceArt/TitleMovie/Preview/` で、Git管理外です。
