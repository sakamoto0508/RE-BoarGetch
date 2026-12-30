# Retro Render

ゲームの3D描画を PS1 / N64 / PS2 / CRT 風に、UMGのUIをレトロなテレビ・端末風にする Unreal Engine 用プラグインです。
3DとUIは別々の機能で、片方だけでも使えます。**有効にするまで、何も変わりません。**

Fabの「Retro Render」の公開仕様を参考にした独自実装で、製品のコードやアセットは含みません。

| | |
|---|---|
| バージョン | 1.1 |
| 対応エンジン | Unreal Engine 5.8（5.8.3で確認） |
| 確認済みの環境 | Windows 11 / DirectX 12 / Shader Model 6。Editor、Development、Shipping。他のプラットフォームは未確認 |
| 必須の依存 | なし（Python Editor Script Plugin と Editor Scripting Utilities は、マテリアルのパッチを使うときだけ必要） |

## インストール

1. このフォルダを `<プロジェクト>/Plugins/RetroRender` に置く。
2. **Edit › Plugins** で **Retro Render** を有効にして、エディタを再起動する。

ソースだけの配布物を使うとき（`Binaries` が無いとき）は、C++プロジェクトとしてビルドします。Gitから取得するときは、先に `git lfs pull` を実行してください（`Content` の `.uasset` がポインタのままだと読み込めません）。

## Quick Start

### UIをレトロにする

1. 既にあるWidget Blueprintを開く。
2. Paletteの **Retro UI › Retro UI Retainer Box** を追加する。
3. 今あるCanvas Panelなどを、その中へ入れる（Hierarchyで右クリック › **Wrap With…** でも可）。
4. Detailsの **Preset** で見た目を選ぶ。
5. **Effect Strength** で強さを調整する。

![Designerでのプレビュー](Resources/Images/RetroUI_Designer.png)

マテリアルやBlueprintの作業は要りません。中のボタン・入力・バインディング・アニメーションはそのまま動きます。

### 3Dをレトロにする

- 試す：ゲーム中のコンソールで `Retro.Preset PS1`、`Retro.CRT 1`
- ゲーム全体に常に適用する：**Project Settings › Plugins › Retro Render** で **Auto Apply In Game** をオンにして、**Default Preset** を選ぶ。PS1などの低解像度の見た目をくっきり出すには、**Allow Global Render Overrides** もオンにする
- レベルごとに調整する：**Tools › Retro Render** のパネルでプリセットを選び、レベルに **Retro Render Settings** を置く

![3Dのプリセット](Resources/Images/Retro3D_Presets.png)

左上から順に、元の描画、PS1、N64、PS2、CRT、PS1＋CRT。

## Retro UI

![UIのプリセット](Resources/Images/RetroUI_Presets.png)

左上から順に、元のUI、Green Terminal、Amber Terminal、Color CRT、Retro Pixel、Green Terminalの色を赤に変えたもの。

| Preset | 見た目 |
|---|---|
| OFF（初期値） | 元のUI。オフスクリーン描画をしないので、余分な負荷も無い |
| Green Terminal | 緑の単色、走査線、軽いノイズ、蛍光体のにじみ |
| Amber Terminal | アンバーの単色、走査線、軽いノイズ、周辺減光 |
| Color CRT | RGBの蛍光体、走査線、軽い色収差と色にじみ |
| Retro Pixel | 粗い画素、減色、ディザ |
| Custom | **Parameters** を自由に調整する。直前に選んでいたプリセットの値から始まる |

- **色だけ変える**：**Tint** のチェックを入れて色を選ぶ。
- **自分のプリセットを保存する**：Content Browserで **Miscellaneous › Data Asset › Retro UI Preset Data** を作り、Customの **Custom Preset Asset** に設定する。複数のUIで共有できる。
- **長さの単位**：PixelSizeなどのpxは設計上のpx。DPI Scaleに合わせて拡大・縮小する。
- **湾曲**（Curvature）：見た目の位置とクリックの位置がずれるので、標準プリセットでは使わない。操作しない表示専用のUIで、**Allow Curvature**（詳細設定）をオンにして使う。
- **描き直しの間隔**：標準は毎フレーム。**Update Interval**（詳細設定）を増やすと軽くなるが、ホバーやアニメーションの見た目が遅れる。

### 実行中に変える（Blueprint / C++）

Retro UI Retainer Boxの **Is Variable** をオンにして、次の関数を呼びます。

| 関数 | 内容 |
|---|---|
| `SetRetroEnabled` / `IsRetroEnabled` | 設定を保ったまま、オン・オフする |
| `SetPreset` / `GetPreset` | プリセット |
| `SetEffectStrength` / `GetEffectStrength` | 強さ（0〜1） |
| `SetTint` / `ClearTint` | 色を変える／プリセットの色へ戻す |
| `SetParameters` / `GetParameters` | 値をまとめて設定（Customになる）／取得 |
| `SetCustomPresetAsset` | 保存したプリセットを使う |
| `ResetRetroUI` | Designerで設定した状態へ戻す |
| `IsEffectActive` | 今、効果が掛かっているか |

例：警告のときだけ赤くする（C++は `Build.cs` に `"RetroRender"` を追加）。

```cpp
#include "UI/RetroUIRetainerBox.h"

UPROPERTY(meta=(BindWidget)) TObjectPtr<URetroUIRetainerBox> RetroUI;

void UMyHud::SetWarning(bool bWarning)
{
	if (bWarning) RetroUI->SetTint(FLinearColor::Red);
	else RetroUI->ClearTint();
}
```

設定はWidgetごとに独立しています。

## 3D

| Preset | 仮想行 | RGBの段階 | 主な特徴 |
|---|---|---|---|
| PS1 | 240 | 32 | ディザ、頂点スナップ、アフィン、テクセル、反射・AO・雲を停止 |
| N64 | 240 | 32 | 3点フィルタ、フォグ、ミップのぼかし |
| PS2 | 448 | 256 | 弱いディザ、ソフト |
| CRT | 200 | 256 | 走査線、蛍光体、湾曲、色にじみ |

CRTは、どのプリセットにも重ねられます（CRT Overlay）。プリセットをOFFにしてCRTだけを重ねることもできます。

### 実行中に変える（Blueprint / C++）

`URetroRenderWorldSubsystem`（World Subsystem）から操作します。

```cpp
#include "Rendering/RetroRenderComponent.h"
#include "Rendering/RetroRenderWorldSubsystem.h"

URetroRenderWorldSubsystem* Retro = GetWorld()->GetSubsystem<URetroRenderWorldSubsystem>();
Retro->EnableRetroRender(ERetroRenderPreset::PS1, /*bCRTOverlay=*/true);
Retro->GetRenderer()->SetParameter(TEXT("VertexSnapStrength"), 0.5f);
Retro->DisableRetroRender(); // 元の描画に戻す
```

- 1つのWorldで働く描画は1つだけ。今の持ち主が消えると、残りへ引き継ぐ。
- 変えたコンソール変数・Material Parameter Collection・雲の表示は、無効化・破棄・レベル移動のときに元へ戻す。

コンソール：`Retro.Enable 0|1`、`Retro.Preset OFF|PS1|N64|PS2|CRT`、`Retro.CRT 0|1`、`Retro.Set <名前> <値>`

### Project Settings › Plugins › Retro Render

全て初期値では何もしません。

| 項目 | 初期値 | 内容 |
|---|---|---|
| Auto Apply In Game | オフ | 全てのゲームのWorldに自動で適用する |
| Default Preset / Default CRT Overlay | OFF / オフ | 自動で適用する見た目 |
| Excluded Maps | なし | 自動で適用しないマップ |
| Project Presets | なし | プロジェクトのプリセット。空なら標準の値を使う |
| Allow Global Render Overrides | オフ | アンチエイリアスや描画解像度など、プロセス全体の設定をプリセットが変えることを許可する |
| Additional Parameter Collections | なし | `MPC_Retro` のほかに値を書き込むMPC（下記） |
| Notify Unpatched Materials | オフ | 形状の処理が入っていないマテリアルを、レベルを開いたときに知らせる |

### 頂点スナップ・アフィン・テクセル（任意）

この3つは、マテリアルに処理を追加した物体にだけ効きます。画素化・減色・CRTには不要です。

1. **Python Editor Script Plugin** と **Editor Scripting Utilities** を有効にする。
2. レベルを開き、**Tools › Retro Render › Look** の **Scan Level Materials** で対象を確認する（何も変更しない）。
3. **Patch Level Materials** で追加する。外すときは **Remove Patches**。

どちらも、予定を表示して確認してから実行します。追加しても、Retro Renderが無効の間は見た目が変わりません。変更前のファイルを `Saved/RetroRender/MaterialBackup` に残し、失敗したときは元のグラフへ戻します。空・エンジンのマテリアル・Material Attributesのグラフは対象外です。

自分でマテリアルを作るときは、`MF_RetroVertexSnap`・`MF_RetroAffine2`／`3`・`MF_RetroTexel` を直接使えます。

<details>
<summary>一括で管理する・MPCを既に2つ使っているマテリアル</summary>

`<プロジェクト>/Config/RetroRender/RetroRenderProject.json` に対象を書き、`Scripts/PatchRetroMaterials.py` を実行します（形式は `Scripts/retro_project.py`、引数は各スクリプトの先頭を参照）。

1つのマテリアルが使えるMPCは2つまでです。既に2つ使っているマテリアルには、次の手順でスナップを追加できます。

1. そのMPCを `snap_collections` に書き、`Scripts/GenerateProjectAssets.py` を実行する（専用の関数を `/Game/RetroRender/Generated` に作る）。
2. 同じMPCを **Additional Parameter Collections** に登録する。

</details>

## エディタのツール（Tools › Retro Render）

- **Look**：プリセットの切り替えと全パラメータの調整。**Save to Project Presets** で、標準の値を変えずにプロジェクトのプリセットとして保存する。
- **Textures**：選んだテクスチャを低解像度・減色・最近傍にする。**Revert** で戻せる。
- **Meshes**：三角形を減らした `_Retro` メッシュを作って置き換える。**Restore** で戻せる。同名の別アセットは上書きしない。
- **比較と撮影**：`Retro Compare Actor` を置き、ゲーム中に Ctrl+Alt+F7。

## パッケージ

特別な設定は要りません。必要なアセットは、エディタモジュールがクックに自動で加えます。Pythonはパッケージに不要です。

Blueprint専用プロジェクトでも使えます。ただしプラグインのコードを実行ファイルに入れるビルドが走るので、Visual StudioのC++ビルド環境が必要です。

他のプロジェクトへ配る形は、Git Bashで次のように作れます（ビルド・不要なファイルの除去・`.uplugin` の調整）。

```
Scripts/BuildDistribution.sh <出力先>/RetroRender
```

UATの `BuildPlugin` だけで作ると、`.uplugin` から `"EnabledByDefault": false` が消えます。Blueprint専用プロジェクトのパッケージが「module 'RetroRender' could not be found」で起動しなくなるので、書き戻してください。

## 負荷の目安

RTX 4060 Laptop、パッケージ版での実測です（全画面のWidgetを1つ包んだとき）。

| Retro UI | GPU時間 | Render Target |
|---|---|---|
| OFF | 差なし | なし |
| 各プリセット 1280×720 | +0.06〜0.09 ms | 3.5 MB |
| 各プリセット 2560×1440 | +0.23〜0.28 ms | 14 MB |

3Dは、物が少ない検証用のシーン（1280×720、1フレーム約3.6 ms）で、CRTは差がほぼ無く、PS1・N64は反射・AO・雲などを止めるぶん0.4 msほど軽くなりました。止まる処理の量はゲームによって違うので、自分のシーンで測ってください。

Retro UIの負荷は画面上の大きさに比例します。たくさんの小さなWidgetを別々に包むより、まとめて1つで包む方が軽くなります。

## 制限

- 画面の湾曲を使うと、クリックの位置は補正されません。
- Retro UIの中のツールチップやドロップダウンは、別のウィンドウに描かれるため効果が掛かりません。
- Retro UIの効果は、中のWidgetの外側（Widgetの矩形の外）には広がりません。
- ブラー（Background Blur）をRetro UIの中に置くと、背後のゲーム画面はぼけません（Retainer Box共通の制限）。
- 頂点スナップは、Material Attributesを使うマテリアルに自動では追加できません。
- 画素化は描画の負荷を下げません。下げるには、プリセットの **Low Resolution Render** を使います（ゲーム中のみ）。
- Skeletal Meshの減ポリゴンには対応していません。

## 困ったとき

| 症状 | 確認すること |
|---|---|
| 何も変わらない | 初期設定では無効。`Retro.Preset PS1` で試す。UIは **Preset** がOFFのままでないか |
| PS1なのに、にじんで見える | **Allow Global Render Overrides** がオフ（TSR／TAAが画素を混ぜる） |
| 頂点が揺れない・テクスチャが歪まない | マテリアルに処理が入っていない（Scan Level Materials） |
| エディタで初めてRetro UIを使うと、一瞬UIが消える | シェーダーのコンパイル中。終わると表示される。パッケージでは起きない |
| `M_RetroPost`／`M_RetroUI` が無いというログ | `Content` が欠けているか、Git LFSのポインタのまま |
| Blueprint専用プロジェクトのパッケージで「module 'RetroRender' could not be found」 | `RetroRender.uplugin` に `"EnabledByDefault": false` があるか（上の「パッケージ」を参照） |
| Patchのボタンが動かない | Python Editor Script Plugin と Editor Scripting Utilities を有効にする |

## 開発者向け

`Scripts/RunTests.sh`（Git Bash）が自動テストを実行します。`--rendered` を付けると、描いた画素も調べます。

| 場所 | 内容 |
|---|---|
| `Source/RetroRender` | Runtime。`Rendering/` が3D、`UI/` がRetro UI |
| `Source/RetroRenderEditor` | パネル、テクスチャ・メッシュのツール、クックへの追加 |
| `Shaders/*.hlsl` | `M_RetroPost`・`M_RetroUI` の中身。変更したら `SetupRetroAssets.py`・`SetupRetroUIAssets.py` でマテリアルを作り直す |
| `Scripts/Tests/test_retro_patch.py` | マテリアルのパッチと復元のテスト |

`SetupRetroAssets.py` は、既存の関数の入出力ノードを再利用します。作り直すと、使っているマテリアルの接続が外れるためです。変更後は `CheckRetroMaterials.py` で確認してください。
