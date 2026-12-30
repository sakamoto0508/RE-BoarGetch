"""プラグインの独立性の検査（読み取り専用）。

  - /RetroRender のアセットが、プラグイン自身とエンジン以外（/Game など）を参照していないこと
  - プロジェクト設定・snap_collections が指す MPC と、生成済みの関数がそろっていること
結果は [RetroDeps] の行で出し、問題があれば FAIL になる。
"""
from pathlib import Path
import sys
import unreal
sys.dont_write_bytecode = True  # プラグインの中に __pycache__ を作らない
sys.path.insert(0, str(Path(__file__).resolve().parent))
import retro_project  # noqa: E402

ALLOWED = (retro_project.PLUGIN_ROOT + '/', '/Engine/', '/Script/')
lib = unreal.EditorAssetLibrary
registry = unreal.AssetRegistryHelpers.get_asset_registry()
retro_project.scan_plugin_content()
problems = []
options = unreal.AssetRegistryDependencyOptions(include_soft_package_references=True, include_hard_package_references=True,
                                                include_searchable_names=False, include_soft_management_references=False, include_hard_management_references=False)
packages = sorted({str(a.package_name) for a in registry.get_assets_by_path(retro_project.PLUGIN_ROOT, recursive=True)})
if not packages:
    problems.append('no plugin content found under ' + retro_project.PLUGIN_ROOT)
for name in packages:
    for dep in registry.get_dependencies(name, options) or []:
        if not str(dep).startswith(ALLOWED):
            problems.append('%s references %s' % (name, dep))
for path in retro_project.load_config()['snap_collections']:
    if not lib.does_asset_exist(path):
        unreal.log_warning('[RetroDeps] note: %s is not installed; its materials are skipped' % path)
    elif not lib.does_asset_exist(retro_project.snap_function_path(path)):
        problems.append('%s has no generated function; run GenerateProjectAssets.py' % path)
for p in problems:
    unreal.log_error('[RetroDeps] FAIL ' + p)
unreal.log_warning('[RetroDeps] COMPLETE packages=%d problems=%d' % (len(packages), len(problems)))
