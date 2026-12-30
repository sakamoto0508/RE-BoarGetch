"""組み込み済みマテリアルの検査（読み取り専用。保存しない）。

対象は、プロジェクト設定の targets・パッチ記録・生成済みの M_RetroFBXPhong。それぞれについて:
  - targets に書かれた機能が、接続された状態で入っていること
  - WPO の元のチェーン（chained）が残っていること
  - テクセルスナップしたサンプラーに UV と勾配がつながっていること
  - コンパイルエラーが無いこと（シェーダーまで調べるには描画できる実行方法で動かす）
  - 記録の「付け替えたMI」が、実際のMIの親と一致すること
結果は [RetroCheck] OK/FAIL の行で出す。
"""
from pathlib import Path
import sys
import unreal
sys.dont_write_bytecode = True  # プラグインの中に __pycache__ を作らない
sys.path.insert(0, str(Path(__file__).resolve().parent))
import retro_project  # noqa: E402  同じフォルダの共通モジュール
import retro_patch  # noqa: E402
lib, mel = unreal.EditorAssetLibrary, unreal.MaterialEditingLibrary
log = lambda s: unreal.log_warning('[RetroCheck] ' + s)
retro_project.scan_plugin_content()
config, record = retro_project.load_config(), retro_project.load_record()
targets = {p: set() for p in list(record.get('materials', {})) + list(record.get('auto_targets', {})) + [retro_project.fbx_copy_path()]}
targets.update(config['targets'])
fails = missing = unchecked = 0
for path, wanted in sorted(targets.items()):
    m = unreal.load_asset(path) if lib.does_asset_exist(path) else None
    if not isinstance(m, unreal.Material):
        missing += 1
        continue
    name, problems = path.split('/')[-1], []
    present = retro_patch.features_of(m)
    if wanted - present:
        problems.append('not patched: ' + '+'.join(sorted(wanted - present)))
    if name in config['chained']:
        source = next((s for n in retro_patch.patch_nodes(m, 'snap') for pin, s, _ in retro_patch.pins(m, n) if pin == 'WPO'), None)
        if not source or source.get_name() != config['chained'][name]:
            problems.append('snap input %s != %s' % (source.get_name() if source else None, config['chained'][name]))
    for e in mel.get_material_expressions(m):
        if isinstance(e, unreal.MaterialExpressionTextureSample) and any(retro_patch.function_name(s) == 'MF_RetroTexel' for _, s, _ in retro_patch.pins(m, e) if s):
            loose = [n for n, s, _ in retro_patch.pins(m, e) if (n in ('UVs', 'Coordinates') or n.upper().startswith(('DDX', 'DDY'))) and not s]
            if loose:
                problems.append('%s missing %s' % (e.get_name(), loose))
    errors, checked = unreal.RetroRenderEditorLibrary.get_material_compile_errors(m)
    unchecked += not checked
    if errors:
        problems.append('compile %s' % [str(x) for x in errors][:1])
    fails += bool(problems)
    log('%s %s [%s] %s' % ('FAIL' if problems else 'OK', name, '+'.join(sorted(present)), '; '.join(problems)))
for path in record.get('instances', {}):
    mi = unreal.load_asset(path) if lib.does_asset_exist(path) else None
    parent = mi.get_editor_property('parent') if mi else None
    if mi and (not parent or retro_patch.package(parent) != retro_project.fbx_copy_path()):
        fails += 1
        log('FAIL record says %s is reparented, but its parent is %s' % (path, parent and retro_patch.package(parent)))
log('COMPLETE materials=%d missing=%d shader_not_checked=%d fails=%d' % (len(targets) - missing, missing, unchecked, fails))
