# Boar発見アイコン（「！」）原本

Boarがプレイヤーを発見した瞬間に頭上へ出す「！」（採用案 B-2 TOY PLASTIC）。
肉厚で面取りした「！」をBlenderの正射影で斜め上から描き、面の向きごとの単色で疑似3Dにした透過PNGを、UEのBillboardに貼る。

| ファイル | 内容 |
|---|---|
| `Scripts/build_discovery_icon.py` | Blender：形・色面・濃紺の縁取りを作り、`Textures/T_BoarDiscoveryIcon.png`（256x512）と `Blend/` を出力 |
| `Scripts/setup_discovery_icon.py` | UE：Texture Import、`M_BoarDiscoveryIcon`／`MI_BoarDiscoveryIcon`／距離カーブ作成、`BP_NormalBoar` へ設定（Red／Blueは子BPで継承） |
| `Scripts/verify_discovery_icon.py` | UE：3種のBoar BPのComponent・Material・距離カーブを読み取りで確認（保存しない） |
| `Scripts/capture_discovery_icon.py` | UE：L_Stage01に3種を一時配置し、Pop／弾み／維持／Fadeを固定カメラで撮影（保存しない） |

UE側のAssetは `/Game/UI/World/DiscoveryIcon/`。表示の仕組みは `UBoarDiscoveryIconComponent`（`ABoarBase::OnPlayerDiscovered` を購読）。

## WBP（Widget Animation）ではなくBillboard＋Materialにした理由

- 「壁の向こうでは見えない」：Screen空間のWidgetComponentは深度テストされず壁越しに見える。World空間のWidgetComponentは常にカメラへ向ける処理が別に要る。Billboardは常にカメラを向き、通常の深度テストで隠れる。
- 同時に複数のBoarが発見しても、BoarごとにWidgetの描画Targetを持たずに済む（Material1枚＋MIDのみ）。
- 動き（拡大・持ち上がり・Fade）は `FBoarDiscoveryIconTimeline` の値で、BP_NormalBoarのDetailsから調整できる。計算は `FBoarDiscoveryIconCurve`（Worldを使わず、Automation Testで確認）。
- 代替案：World空間のWidgetComponent＋WBPのWidget Animation。壁越しの表示と、カメラへの向け直しを別に作る必要があるため見送った。

再生成：

```
"C:/Program Files/Blender Foundation/Blender 5.2/blender.exe" -b --python Scripts/build_discovery_icon.py
bash Tools/Verification/run_ue_py.sh "$PWD/SourceArt/BoarDiscoveryIcon/Scripts/setup_discovery_icon.py"
bash Tools/Verification/run_ue_py.sh "$PWD/SourceArt/BoarDiscoveryIcon/Scripts/verify_discovery_icon.py"
sh Tools/Verification/run_ue_gui.sh "$PWD/SourceArt/BoarDiscoveryIcon/Scripts/capture_discovery_icon.py"
```

UEのコマンドはEditorを閉じた状態で、リポジトリのルートから実行する。撮影結果は `Saved/Verification/DiscoveryIcon/`。
