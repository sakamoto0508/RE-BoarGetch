# Project Doctor 0.1.0

アセット参照、モーション、Niagaraの問題をまとめて調べるUnreal Engineプラグイン。
Pythonだけで動くので、ビルドもVisual Studioも要らない。アセットは変更しない。UE 5.8向け。

## 導入

1. エディタを閉じる。
2. 以前の `AssetDoctor`、`MotionDoctor`、`NiagaraDoctor` を入れていたら、`Plugins/` から削除する。
3. `ProjectDoctor` フォルダをプロジェクトの `Plugins/` に置き、プロジェクトを開く。

必要なPython Editor Script PluginとNiagaraToolsetsは自動で有効になる。

## 使い方

- `Tools > プロジェクト全体を検査`: 3種類すべてを調べる。
- `Tools > 選択中のアセットを検査`: 選んだAnim SequenceとNiagara Systemだけを調べる。

結果はブラウザで開く。同じ内容が `Saved/ProjectDoctor/report.html` と `report.md` に残る。
「情報」は最初は隠れているので、必要なときに「情報も表示」を押す。

## 検査内容

| 種類 | 見つけるもの |
|---|---|
| アセット参照 | C++と設定ファイルのパス切れ、残ったリダイレクタ、重複したフォルダ、未使用の候補 |
| モーション | 関節の跳ね、ループの継ぎ目、足滑り、ルートの飛び、移動速度の目安 |
| Niagara | 消えない設定、出始めの遅れ、粒子数、マテリアルの不備、未定義のUser Parameter |

しきい値は仮の値。`motion.py` と `niagara.py` の `Limits` で変える。

## 知っておくこと

- 未使用の候補には、文字列を連結して読み込むものやAsset Managerで集めるものも含まれる。消す前に必ず確認する。
- 重複したフォルダは、名前と種類だけで判断する。中身は比べない。
- ループかどうかと足の骨は、名前からも判断する。判断の結果はレポートに表示する。
- 空中だけのモーションは、足滑りを誤検出する。
- Niagaraの粒子数と時間は設定値からの見積もりで、実際の負荷ではない。計算できない値は推測せず、その旨を表示する。
- NiagaraToolsetsは実験的機能で、エンジンの更新で形式が変わることがある。読み取った元の値は `Saved/ProjectDoctor/niagara_raw.json` に残る。
- Rendererの数を調べるとき、Output Logにエラーが出ることがある。検査結果には影響しない。

## 構成

- `assets.py` `motion.py` `niagara.py` `expression.py`: 判定。Unrealに依存しない。
- `read_*.py` `editor.py`: Unrealからの読み取りとメニュー。
- `sections.py` `report.py`: レポート。
- テスト: `python -m unittest discover -s Tests` (Unrealは不要)
