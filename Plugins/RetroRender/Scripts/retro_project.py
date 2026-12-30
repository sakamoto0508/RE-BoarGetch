"""RetroRender スクリプト共通: プラグイン内パスと、プロジェクト固有設定の読み込み。

プロジェクト固有の値（パッチ対象マテリアル、スナップ用スカラーを足す追加 MPC など）はプラグインに書かず、
プロジェクト側の JSON に置く。既定の場所は <Project>/Config/RetroRender/RetroRenderProject.json で、
コマンドライン引数 -RetroConfig=<path> で差し替えられる。パッチ記録は同じフォルダの PatchRecord.json
（-RetroRecord=<path> で差し替え可）。設定ファイルが無い場合は空として扱い、レベルスキャンだけが使える。

プロジェクトのアセットを参照するものは、プラグイン内ではなく generated_root（既定 /Game/RetroRender/Generated）に作る。
プラグインのコンテンツが /Game を参照することは無い（CheckRetroDependencies.py で検査できる）。

RetroRenderProject.json の形式:
{
  "targets": {"/Game/.../M_Foo": ["snap", "texel", "world"], ...},   # パッチ対象と機能（snap / texel / world / uv）
  "snap_collections": ["/Game/.../MPC_Foo", ...],  # 既に MPC を 2 個使うマテリアル用。MPC ごとに専用の関数を生成する
  "generated_root": "/Game/RetroRender/Generated",  # 省略可
  "chained": {"M_Foo": "MaterialExpressionAdd_5"} # CheckRetroMaterials.py: 元の WPO チェーンの検証
}
"""
from pathlib import Path
import json
import re
import sys
import unreal

# プラグインのコンテンツ（RetroRender.uplugin の CanContainContent）。プロジェクトに依存しない共有アセットだけを置く。
PLUGIN_ROOT = '/RetroRender'
DEFAULT_GENERATED_ROOT = '/Game/RetroRender/Generated'
# エンジン同梱の Interchange FBX Phong（Interchange Assets プラグイン）。複製はプロジェクト側に必要になったときだけ作る。
FBX_PHONG = '/InterchangeAssets/Materials/FBXLegacyPhongSurfaceMaterial'
FEATURES = ('snap', 'world', 'uv', 'texel')


def scan_plugin_content():
    """コマンドレット実行ではプラグインのコンテンツがアセットレジストリに未登録のことがあり、
    does_asset_exist が False になる。使う前に /RetroRender と生成先を同期スキャンしておく。"""
    unreal.AssetRegistryHelpers.get_asset_registry().scan_paths_synchronous([PLUGIN_ROOT, generated_root()], True)


def command_args():
    """エディタのコマンドライン（バッチ実行）と sys.argv（"py <file> <args>" 実行）を連結したもの。"""
    return unreal.SystemLibrary.get_command_line() + ' ' + ' '.join(sys.argv[1:])


def arg_value(name):
    m = re.search(r'-%s=(?:"([^"]+)"|(\S+))' % re.escape(name), command_args())
    return (m.group(1) or m.group(2)) if m else None


def project_dir():
    return Path(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir()))


def saved_dir():
    return Path(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_saved_dir())) / 'RetroRender'


CONFIG_PATH = Path(arg_value('RetroConfig') or project_dir() / 'Config' / 'RetroRender' / 'RetroRenderProject.json')
RECORD_PATH = Path(arg_value('RetroRecord') or CONFIG_PATH.parent / 'PatchRecord.json')


def _features(names):
    # 'snap_lp' は旧名。どの MPC の関数を使うかは、マテリアルが使っている MPC から自動で決める。
    return {'snap' if n == 'snap_lp' else n for n in names}


def load_config():
    """{'targets': {path: set(features)}, 'snap_collections': [path], 'chained': {name: expression}, 'generated_root': path}"""
    data = json.loads(CONFIG_PATH.read_text(encoding='utf-8')) if CONFIG_PATH.exists() else {}
    return {
        'targets': {path: _features(features) for path, features in data.get('targets', {}).items()},
        'snap_collections': [p.split('.')[0] for p in data.get('snap_collections', [])],
        'chained': dict(data.get('chained', {})),
        'generated_root': data.get('generated_root', DEFAULT_GENERATED_ROOT).rstrip('/'),
    }


def generated_root():
    return load_config()['generated_root']


def snap_function_path(collection_path):
    """追加 MPC 用に生成する頂点スナップ関数のパス。collection_path が None ならプラグイン標準の関数。"""
    if not collection_path:
        return PLUGIN_ROOT + '/MF_RetroVertexSnap'
    return '%s/MF_RetroVertexSnap_%s' % (generated_root(), collection_path.split('.')[0].split('/')[-1])


def fbx_copy_path():
    return generated_root() + '/M_RetroFBXPhong'


def load_record():
    return json.loads(RECORD_PATH.read_text(encoding='utf-8')) if RECORD_PATH.exists() else {}


def save_record(data):
    RECORD_PATH.parent.mkdir(parents=True, exist_ok=True)
    RECORD_PATH.write_text(json.dumps(data, ensure_ascii=False, indent=1, sort_keys=True), encoding='utf-8')
