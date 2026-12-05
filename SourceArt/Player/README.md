# Player アニメーション原本と足音Notifyの復元

Playerの歩行・走行アニメーションは `Content/InportAssets/`（`.gitignore` で管理外）にある外部・インポートアセットを使う。
ライセンス・配布方針が未確認のため、アセット本体はGitに含めない。このフォルダでGit管理するのは、
自作した原本（`Animation/`）と、管理外アセットへ後から足す設定を復元するスクリプト（`Scripts/`）だけ。

| ファイル | 内容 |
|---|---|
| `Animation/A_Player_Walk_Net.*` `A_Player_Run_Net.*` | 網を持った歩き・走りの原本（.blend / .fbx / 調整値json）。UEの `/Game/InportAssets/Animation/` へImport |
| `Animation/A_Player_BriskWalk.*` `A_Player_BriskWalk_Net.fbx` | 通常移動（500cm/s）の大股の早歩き（自作）。`/Game/Animation/Player/Locomotion/` へImport |
| `Animation/Review/` | 比較用の画像・早歩きの検証レポート |
| `Scripts/build_brisk_walk.py` | 早歩きの生成（Blender） |
| `Scripts/export_player_run.py` | 左腕の元にする走りを `Saved/PlayerRunExport/`（Git管理外）へFBXで書き出す |
| `Scripts/setup_brisk_walk.py` | 早歩きのImport・足音Notify・BlendSpaceの複製と差し替え・ABP_Playerの向け直し |
| `Scripts/restore_player_footstep_notifies.py` | 足音Notify（`AnimNotify_BoarFootstep`）を記録どおりに復元する |

## 通常移動の早歩き（A_Player_BriskWalk）

移動速度（MaxWalkSpeed 500 / ダッシュ 900cm/s）はゲームバランスのため変えず、アニメーションの歩幅を速度に合わせてある。
元の歩き（A_Player_Walk）は等倍で足が約81cm/sしか進まないため、500cm/sでは地面の上を大きく滑っていた。

- 1周期0.433秒（60fps・26フレーム）、1歩1.08m、約4.6歩/秒。常に片足以上が接地する（duty 0.53）。立脚中の足は体に対して500cm/sで後ろへ動く（UEで実測、中央値500cm/s）。
- かかと接地 → 足裏全体 → つま先の付け根で蹴り出し、と支点を地面に固定したまま転がるので、ブーツの長さも歩幅に使う。脚は2ボーンIK、腰を約7cm落として前傾する。
- 上半身（右腕・網の持ち方）は元の歩き（Net版は網を持った歩き）を同じ位相で使う。元の歩きは腰と胸が約30度ひねれた半身の構えなので、腰は正面へ戻し、胸はひねりを3割だけ残してほぼ正面にしている。
- 左腕は走り（A_Player_Run / Run_Net）の腕振りを、左足の接地をそろえて使う（元の歩きの左手は体の前で構えたままで、大股では拳がお腹の前で揺れるだけになるため）。腕の向きは体の空間で写し、肩の位置だけ合わせる。振りの大きさは走りの0.55倍（1周期の平均の向きを中心に縮める。`left_arm_swing`）。右腕の振りは14度（`arm_swing`）。
- このキャラは胴とズボンが太く、走りの腕の向きのままだと後ろへ振ったときに左の前腕・手が腰へめり込む（最大約15cm）。フレームごとに、前腕・手が胴の凸包に入らない最小の角度だけ腕を肩から外へ開き（最大約30度、後ろへ振る間だけ）、前後のフレームへなめらかにつないでいる。めり込みの深さはレポートの `left_arm_depth_cm` で確認できる（元の歩きは約0.8cm）。
- 足音Notifyは `setup_brisk_walk.py` が置く（左 0.0167秒・右 0.2333秒、かかと接地の1フレーム後）。

BlendSpaceは外部アセット（`BS_Player_Ground`・`_Net`）を変えずに `/Game/Animation/Player/Locomotion/BS_Player_Locomotion`・`_Net` へ複製し、ABP_Playerはそちらを使う。

| X（NormalizedSpeed） | 速度 | サンプル |
|---|---|---|
| 0 | 0 | A_Player_Idle ×1.0 |
| 0.163 | 81cm/s | A_Player_Walk(_Net) ×1.006（ゆっくり歩き。元のまま） |
| 1.0 | 500cm/s | **A_Player_BriskWalk(_Net) ×1.0**（元は A_Player_Run ×1.149） |
| 2.0 | 900cm/s | A_Player_Run(_Net) ×2.069（ダッシュ。元のまま） |

Pythonでサンプルを差し替えただけでは実行時の区間データが古いまま残る（元のBlendSpaceはX=1.0でWalk 90%・Idle 10%になっていた）。
`setup_brisk_walk.py` はC++の `UBoarAnimAuthoringLibrary::ResampleBlendSpace` で作り直し、`DescribeBlendWeights` でX=1.0がBriskWalk 100%になることを確かめる。

作り直す手順（Editorを閉じて、プロジェクトのルートから）：

```bash
Tools/Verification/run_ue_py.sh "$PWD/SourceArt/Player/Scripts/export_player_run.py"   # 初回のみ（走りの書き出し）
"C:/Program Files/Blender Foundation/Blender 5.2/blender.exe" -b --python SourceArt/Player/Scripts/build_brisk_walk.py -- --sheet
Tools/Verification/run_ue_py.sh "$PWD/SourceArt/Player/Scripts/setup_brisk_walk.py"
```

## 外部Playerアセット（Gitに含まれない。別途導入が必要）

次のAssetを同じパスで配置する。入手元・ライセンスはNotion「インポートアセット一覧」でも未記載のため、再配布可否を確認するまでリポジトリへ追加しない（`git add -f` しない）。

| パス（/Game/InportAssets/…） | 用途 | 参照元 |
|---|---|---|
| `Player/GreatSwordSlash_UE`（Skeletal Mesh）・`_Skeleton`・`_PhysicsAsset` | Playerの見た目・Skeleton | BP_PlayerCharacter、全Playerアニメ |
| `Player/BS_Player_Ground`・`BS_Player_Ground_Net` | 地上移動のBlendSpace（Idle / Walk / Run） | ABP_Player |
| `Animation/A_Player_Idle`・`Walk`・`Run`・`Walk_Net`・`Run_Net` | 地上移動 | 上のBlendSpace |
| `Animation/A_Player_JumpStart`・`FallLoop`・`Land`・`DoubleJump` | ジャンプ | ABP_Player |
| `Player/IK_Player`、`Animation/UnityToUEAnim/` 等 | リターゲット | 制作時のみ |

Git管理側の依存：`/Game/Animation/Player/ABP_Player`、`/Game/BP/Player/BP_PlayerCharacter`、C++の `AnimNotify_BoarFootstep`（REBoarGetchモジュール）。

## 足音Notifyの復元

外部Playerアセットを導入した後、またはWalk / Runを再インポートした後に**手動で**実行する（Editor起動時などに自動実行する仕組みは無い）。

```bash
Tools/Verification/run_ue_py.sh "$PWD/SourceArt/Player/Scripts/restore_player_footstep_notifies.py"
```

- Git Bashでプロジェクトのルートから、Editorを閉じた状態で実行する。スクリプトは絶対パスで渡す（相対パスでは見つからない）。
- 変更せずに確認だけする場合は、先頭に `BOAR_FOOTSTEP_DRY_RUN=1` を付ける。
- Editorを開いている場合は、Output LogのCmd欄で `py "<スクリプトの絶対パス>"` を実行してもよい。
- 結果は `Saved/Verification/restore_player_footstep_notifies.json` とログの `[FootstepRestore]` に出る。

### 復元する内容（固定値。実行のたびに接地時刻を推定し直さない）

各Sequenceの `Footstep` トラックに `AnimNotify_BoarFootstep` を2個ずつ置く（Volume Multiplierは既定値の1.0）。

| Sequence | 長さ | 左足（FootBone=foot_l） | 右足（FootBone=foot_r） |
|---|---|---|---|
| A_Player_Walk | 1.3667秒 | 0.3758秒 | 1.0933秒 |
| A_Player_Run | 0.5333秒 | 0.1689秒 | 0.4356秒 |
| A_Player_Walk_Net | 1.3667秒 | 0.3758秒 | 1.0933秒 |
| A_Player_Run_Net | 0.5333秒 | 0.1689秒 | 0.4356秒 |

時刻は2026-11-19に、つま先（ball）と足首（foot）がどちらも最低点付近にある瞬間（振り出し中のつま先のかすりを除外）として求めた値。発音タイミングの最終判断はPIEで行う。

### 安全のための動作

- 先に4本すべてを検査し、1本でも次に当てはまれば**何も変更せずに停止**する：Assetが無い／AnimSequenceでない／Skeletonが `GreatSwordSlash_UE_Skeleton` でない／長さが記録と1%以上違う（再インポートで尺が変わった）／記録と違う `AnimNotify_BoarFootstep` がある（手動調整を上書きしない）。
- 同じClass・時刻（±0.002秒）・FootBoneのNotifyが既にあれば追加しない。何度実行しても各Sequenceは2個のまま。
- 追加するのは足音Notifyだけ。他のNotify・トラック（既存の `1` など）・Curve・Root Motion・Sequence設定・Skeletonは変更しない。不足が無ければ保存もしない。

### 復元できないもの

- 外部Playerアセット本体（Mesh・Skeleton・アニメーション・BlendSpace）。上の表のとおり別途導入する。
- 足音の音源。BP_PlayerCharacter の Player Audio > Footstep で設定する（未設定なら鳴らないだけでエラーにはならない）。
- 長さが変わったアニメーションの接地時刻。停止したら時刻を測り直し、スクリプトの `FOOTSTEPS` を更新する。

## BlendSpaceでの二重発火について

`BS_Player_Ground` / `BS_Player_Ground_Net` は Notify Trigger Mode が **Highest Weighted Animation**（2026-11-20確認）。Walk / Runの混合中も、最も重みの大きいサンプルのNotifyだけが発火するため、WalkとRunの足音が同時に重なることは無い。
ただし、重みの最大が入れ替わる瞬間は再生位置が別のアニメへ移るため、1歩抜ける・近い間隔で2回鳴る可能性はある（PIEで確認する）。

PIEでの確認：
1. BP_PlayerCharacter の Footstep に短いクリック音などを仮に設定する。
2. Stage 1 / 2 で、歩き → 走り → 歩きと速度をゆっくり変えながら移動し、境目で足音が重なったり抜けたりしないかを聞く。
3. 必要ならコンソールで `ShowDebug ANIMATION` を実行し、BlendSpaceのサンプル重みを見ながら境目を確認する。
4. 重なりが気になる場合は、BlendSpaceを変えずに、このスクリプトで置くNotifyの Trigger Weight Threshold を上げる対応を検討する（未実装）。
