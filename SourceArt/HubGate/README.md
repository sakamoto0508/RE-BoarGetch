# ロビー（Hub）アート原本

Blender 5.2 のスクリプトで Lobby 用の Static Mesh を生成し、UE へ新規 Asset として Import する。
完成品は `Blend/`（編集用）と `FBX/`（UE 取り込み用）、確認画像は `Screenshots/`、実行ログは `Logs/` に置く。

## ロビー Gate シリーズ（Stage Select / Gadget Lab / Archive）

Gate ＝ 物理的な外装（フレーム・台座・機械部品・立体装飾）。中央の転送フィールド（Portal）はここでは作らず、別 Asset とする。

| ファイル | 内容 |
|---|---|
| `Scripts/gate_kit.py` | 共通モデリングキット（面取り付きプリミティブ、パネル Inset、Part＝1 Static Mesh、Socket / UCX、UE↔Blender 座標変換） |
| `Scripts/build_lobby_gates.py` | 3 種の Gate と可動部品を生成 → FBX 書き出し → Workbench で確認画像を描画 |
| `Scripts/ue_import_gates.py` | FBX を `/Game/Lobby/Meshes/HubGates/` へ新規 Import（既存 Gate・BP・Level は触らない） |
| `Scripts/ue_check_gate_collision.py` | Import 後の Collision 数を確認（読み取りのみ） |
| `Scripts/ue_capture_gate_preview.py` | `L_Lobby_Redesign` に一時配置してエディタ Viewport から撮影（保存しない・PIE なし） |
| `Scripts/ue_survey_gates.py` `ue_survey_lobby_classes.py` `ue_survey_portal_bps.py` | 既存 Gate・Actor 配置・Portal BP の調査（読み取りのみ） |
| `Blend/HubGates_Series.blend` | 編集用原本。Collection：`Gate_StageSelect` / `Gate_GadgetLab` / `Gate_Archive` / `Gate_Shared_RobotArm` / `Preview_NotExported` |
| `FBX/Gates/SM_HubGate_*.fbx` | 1 ファイル 1 Static Mesh。可動部品は自分の Pivot を原点にして書き出す |
| `Screenshots/gates/` | 正面・斜め・側面・背面・近景、3 種比較、ロビー配置比較、Portal 位置図。`ue/` は UE 上の撮影 |
| `Logs/build_lobby_gates.json` | Mesh ごとの Triangle 数・Material Slot・寸法・Socket・Collision 数・形状チェック、可動部品の相対配置 |

再生成（`--no-render` で画像を省略）：

```
"C:/Program Files/Blender Foundation/Blender 5.2/blender.exe" -b --factory-startup --python Scripts/build_lobby_gates.py
```

UE への Import（エディタを閉じてから。Git Bash では `MSYS_NO_PATHCONV=1` を付ける）：

```
"C:/Program Files/Epic Games/UE_5.8/Engine/Binaries/Win64/UnrealEditor-Cmd.exe" REBoarGetch.uproject -run=pythonscript -script=<abs>/Scripts/ue_import_gates.py -unattended -nop4 -nosplash
```

### 座標・Pivot の約束

- 単位 cm、UE と同じ軸：**-X が正面（プレイヤーが入ってくる側）**、Y が幅、Z が上。原点は開口部中心の床面（既存 `SM_HubGate_Stage` と同じ）。
- 共通 Portal 開口：**幅 500 × 高さ 625 cm（下が矩形・上が半円）を Gate スケール倍**。Stage Select は 1.0（500×625）、Gadget Lab / Archive は 0.8（400×500）。開口下端は台座上面 z=20。
- Portal 面は Gate ローカルの YZ 平面（X=0）。`SOCKET_PortalBase`（開口下端中央）と `SOCKET_PortalCenter`（開口中央）を 3 種すべてに持たせてあるので、共通 Portal Mesh を「500×625 の基準形 × Gate スケール」で Socket に付ければ再利用できる。
- 開口部の内側には装飾を置かない（内周の Cyan リップは 7 cm だけ内側へ張り出す）。

### Material Slot（3 種共通）

| Slot | UE Material | 用途 |
|---|---|---|
| White | `MI_HubGate_White`（既存） | 外装の主面 |
| Navy | `MI_HubGate_Navy`（既存） | 構造・台座・溝 |
| Blue | `MI_HubGate_BluePanel`（既存） | 外装パネル・外周リム |
| Yellow | `MI_HubGate_Yellow`（既存） | 継手・クランプ・関節・メダル |
| Cyan | `MI_HubGate_Cyan`（新規、`M_HubGate_Neon` の子。Intensity 2.5） | 発光パネル・リップ |
| Glass | `M_HubGate_Glass`（新規、半透明） | Archive の展示ケースのみ |

既存 MI の親 `M_FlatCol` は `Content/InportAssets/`（Git 管理外）にある点に注意。

### 可動部品と Pivot

| Mesh | Pivot | 取り付け先 |
|---|---|---|
| `SM_HubGate_StageSelect_EnergyRing` | リング中心（Z 回転用） | 本体 `SOCKET_EnergyRing` |
| `SM_HubGate_StageSelect_PlanetSymbol` | 惑星中心 | 本体 `SOCKET_PlanetSymbol` |
| `SM_HubGate_GadgetLab_Gear` | 歯車中心（X 回転用） | 本体 `SOCKET_Gear` |
| `SM_HubGate_GadgetLab_ArmBase` → `ArmUpper` → `ArmFore` → `ArmGripper` | 旋回台底 → 肩 → 肘 → 手首（関節は各部品のローカル X 軸回り） | 本体 `SOCKET_ArmL` / `SOCKET_ArmR` → 各部品の `SOCKET_Shoulder` / `SOCKET_Elbow` / `SOCKET_Wrist` |
| `SM_HubGate_Archive_Medal` | メダル中心 | 本体 `SOCKET_Medal` |

左右のアームは同じ 4 Mesh を共有する（右は Yaw 180°）。現在の姿勢の関節角は `Logs/build_lobby_gates.json` の `robot_arms`。

展示用 Socket：`SOCKET_GadgetDisplay_L/R`（Gadget Lab の展示台。本編の Gadget Mesh を Display 専用で置く）、
`SOCKET_Display_BoarFigure`（Archive の展示ケース。本編の Boar Mesh を縮小表示する。Blender の確認画像では `UEExport/Boar_Mesh.fbx` を 0.35 倍で仮置き）。

## その他（既存）

`build_gate.py`（旧 `SM_HubGate_Stage`）、`build_props.py`、`build_walls.py` と `ue_apply_*.py` は L_Lobby_Redesign のルック調整用。
