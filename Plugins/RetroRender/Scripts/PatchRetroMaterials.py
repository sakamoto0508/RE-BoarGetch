"""プロジェクトの親マテリアルに RetroRender のジオメトリ処理を追加する／外す（実処理は retro_patch.py）。

  UnrealEditor-Cmd <Project>.uproject -run=pythonscript -script=<this> -unattended -nosplash -AllowCommandletRendering [引数]

  （引数なし）        RetroRenderProject.json の targets に、足りない機能だけを追加する
  -RetroPreview       何も変えず、予定だけを出す（どの操作にも付けられる）
  -RetroUnpatch       追加したものを外し、付け替えたMIの親を元の親へ戻す
  -RetroMaterials=/Game/A,/Game/B   対象をこの一覧だけにする
  -RetroFeatures=snap,texel         追加する／外す機能をこれだけにする（snap / world / uv / texel）
  -RetroReparent=/Game/MI_A,...     FBXから作られたMIの親を、機能入りの複製（生成先の M_RetroFBXPhong）へ替える
  -RetroLevelScan [-RetroDryRun]    エディタで開いているレベルのマテリアルを対象にする（パネルのボタンと同じ）

MIの親は、-RetroReparent かレベルのパッチで指定されたものだけを替える。シェーダーのエラーまで確かめるには、
描画できる実行方法（-AllowCommandletRendering かエディタ）で動かす。-NullRHI ではグラフの変換エラーだけを調べる。

記録は <Project>/Config/RetroRender/PatchRecord.json:
  materials   {パス: 入っている機能}
  instances   {MIのパス: 替える前の親}      … 取り外しで正確に元の親へ戻すため
  auto_targets {パス: 機能}                 … レベルのパッチで見つけたもの
  history     [{時刻, 対象, 前後の機能, 前後のファイルのSHA256, バックアップの場所}]（新しいものから200件）
原本のファイルとグラフの接続は <Project>/Saved/RetroRender/MaterialBackup に残す。
"""
from pathlib import Path
import json
import sys
import time
import unreal

sys.dont_write_bytecode = True  # プラグインの中に __pycache__ を作らない
sys.path.insert(0, str(Path(__file__).resolve().parent))
import retro_project  # noqa: E402  同じフォルダの共通モジュール
import retro_patch  # noqa: E402
if '-run=pythonscript' not in unreal.SystemLibrary.get_command_line().lower():
    # エディタを開いたままスクリプトを更新しても、新しい内容で動くようにする。
    import importlib
    importlib.reload(retro_project)
    importlib.reload(retro_patch)

lib = unreal.EditorAssetLibrary
log = retro_patch.log
MAX_HISTORY = 200


def load_record():
    record = retro_project.load_record()
    if record.get('version') != 2:
        # 旧形式: reparented の一覧（元の親は全て FBX Phong）と patched だけを持つ。
        record = {'version': 2, 'materials': {}, 'history': [], 'auto_targets': record.get('auto_targets', {}),
                  'instances': {p: retro_project.FBX_PHONG for p in record.get('reparented', [])}}
    return record


def sync_record(record):
    """記録を実際のアセットの状態に合わせる（手で直した・別の環境へ移した場合のずれを残さない）。"""
    copy = retro_project.fbx_copy_path()
    for mi_path in list(record['instances']):
        mi = unreal.load_asset(mi_path) if lib.does_asset_exist(mi_path) else None
        parent = mi.get_editor_property('parent') if mi else None
        if mi and (not parent or retro_patch.package(parent) != copy):
            log('record: %s is not reparented any more; dropped' % mi_path)
            del record['instances'][mi_path]


def remember(record, path, entry):
    if entry:
        record['history'] = [dict(entry, path=path)] + record['history'][:MAX_HISTORY - 1]


def scan_level():
    """エディタで開いているレベルが使う {ベースマテリアルのパス: 使用数} と、FBXから作られたプロジェクトのMI。"""
    world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    bases, instances = {}, set()
    for actor in unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors():
        for comp in actor.get_components_by_class(unreal.PrimitiveComponent):
            for i in range(comp.get_num_materials()):
                mi = comp.get_material(i)
                base = mi.get_base_material() if mi else None
                if not base:
                    continue
                path = retro_patch.package(base)
                bases[path] = bases.get(path, 0) + 1
                if path == retro_project.FBX_PHONG and isinstance(mi, unreal.MaterialInstanceConstant) and mi.get_path_name().startswith('/Game/'):
                    # 親子のMIでは、FBX Phongを直接の親に持つものだけを替える。
                    while retro_patch.package(mi.get_editor_property('parent')) != path:
                        mi = mi.get_editor_property('parent')
                    instances.add(retro_patch.package(mi))
    return world.get_name() if world else '?', bases, sorted(p for p in instances if p.startswith('/Game/'))


def run_patch(paths, record, config, run, preview, results):
    for path, features in paths.items():
        try:
            if preview:
                results[path] = retro_patch.plan(path, features, config)
                continue
            results[path], entry = retro_patch.patch(path, features, config, run)
            remember(record, path, entry)
        except retro_patch.Unsupported as reason:
            results[path] = {'decision': 'skip', 'detail': str(reason)}
        except Exception as error:
            results[path] = {'decision': 'failed', 'detail': str(error)[:300]}
            unreal.log_error('[RetroPatch] %s: %s' % (path, error))


def run_reparent(instances, record, config, run, preview, results):
    if not instances:
        return
    if preview:
        for path in instances:
            results[path] = {'decision': 'reparent', 'detail': 'FBX instance -> ' + retro_project.fbx_copy_path()}
        return
    try:
        copy = retro_patch.fbx_copy(config, run)
    except Exception as error:
        for path in instances:
            results[path] = {'decision': 'skip', 'detail': str(error)}
        return
    for path in instances:
        try:
            parent = unreal.load_asset(path).get_editor_property('parent')
            if retro_patch.package(parent) not in (retro_project.FBX_PHONG, retro_project.fbx_copy_path()):
                raise retro_patch.Unsupported('parent is %s, not the FBX Phong material' % retro_patch.package(parent))
            original = retro_patch.reparent(path, copy, run)
            if original:
                record['instances'][path] = original
            results[path] = {'decision': 'reparented' if original else 'ok', 'detail': 'original parent ' + (original or record['instances'].get(path, '?'))}
        except Exception as error:
            results[path] = {'decision': 'failed', 'detail': str(error)[:300]}


def run_unpatch(paths, instances, features, record, run, preview, results):
    for path in instances:
        original = record['instances'].get(path)
        if preview:
            results[path] = {'decision': 'reparent', 'detail': 'back to ' + str(original)}
            continue
        parent = unreal.load_asset(original) if original and lib.does_asset_exist(original) else None
        if not parent or not lib.does_asset_exist(path):
            results[path] = {'decision': 'failed', 'detail': 'original parent not found: %s' % original}
            continue
        try:
            retro_patch.reparent(path, parent, run)
            del record['instances'][path]
            results[path] = {'decision': 'reparented', 'detail': 'back to ' + original}
        except Exception as error:
            results[path] = {'decision': 'failed', 'detail': str(error)[:300]}
    for path in paths:
        try:
            if preview:
                m = unreal.load_asset(path) if lib.does_asset_exist(path) else None
                present = retro_patch.features_of(m) if isinstance(m, unreal.Material) else set()
                results[path] = {'decision': 'unpatch' if present & set(features) else 'ok', 'detail': 'has ' + ('+'.join(sorted(present)) or 'nothing')}
                continue
            results[path], entry = retro_patch.unpatch(path, run, features)
            remember(record, path, entry)
        except Exception as error:
            results[path] = {'decision': 'failed', 'detail': str(error)[:300]}
            unreal.log_error('[RetroPatch] %s: %s' % (path, error))


def main():
    retro_project.scan_plugin_content()
    args, config, record = retro_project.command_args(), retro_project.load_config(), load_record()
    listed = lambda name: [p for p in (retro_project.arg_value(name) or '').split(',') if p]
    level_scan, unpatch = '-RetroLevelScan' in args, '-RetroUnpatch' in args
    preview = '-RetroPreview' in args or '-RetroDryRun' in args
    materials, features = listed('RetroMaterials'), listed('RetroFeatures')
    bad = set(features) - set(retro_project.FEATURES)
    if bad:
        raise ValueError('unknown features %s (use %s)' % (sorted(bad), '/'.join(retro_project.FEATURES)))
    run, results, uses, level = time.strftime('%Y%m%d_%H%M%S'), {}, {}, ''
    sync_record(record)

    targets = dict(config['targets'])
    for path, names in record['auto_targets'].items():
        targets.setdefault(path, {'snap' if n == 'snap_lp' else n for n in names})
    if level_scan:
        level, uses, instances = scan_level()
        targets = {}
        for path in sorted(uses):
            if path == retro_project.FBX_PHONG:
                continue
            if not path.startswith('/Game/'):
                results[path] = {'decision': 'skip', 'detail': 'engine/plugin content'}
            elif 'sky' in path.split('/')[-1].lower():
                results[path] = {'decision': 'skip', 'detail': 'sky (must not wobble)'}
            else:
                targets[path] = {'snap'}
        run_patch(targets, record, config, run, preview, results)
        run_reparent(instances, record, config, run, preview, results)
        for path, result in results.items():
            if result['decision'] == 'patched' and path != retro_project.fbx_copy_path():
                record['auto_targets'][path] = result['add']
    else:
        if materials:
            targets = {p: targets.get(p, {'snap'}) for p in materials}
        if unpatch:
            known = list(targets) + ([] if materials else [p for p in record['materials'] if p not in targets])
            if not materials and lib.does_asset_exist(retro_project.fbx_copy_path()) and not features:
                known.append(retro_project.fbx_copy_path())
            run_unpatch(known, [] if materials or features else list(record['instances']), features or retro_project.FEATURES, record, run, preview, results)
        else:
            reparent = listed('RetroReparent')
            if not reparent or materials:
                run_patch({p: (set(features) or f) for p, f in targets.items()}, record, config, run, preview, results)
            run_reparent(reparent, record, config, run, preview, results)

    if not preview:
        for path in set(results) | set(record['materials']):
            m = unreal.load_asset(path) if lib.does_asset_exist(path) else None
            present = sorted(retro_patch.features_of(m)) if isinstance(m, unreal.Material) else []
            if present:
                record['materials'][path] = present
            elif m:
                record['materials'].pop(path, None)
        retro_project.save_record(record)
    for path, result in results.items():
        result['uses'] = uses.get(path, 0)
    file = retro_project.saved_dir() / ('LevelScan.json' if level_scan else 'PatchResult.json')
    file.parent.mkdir(parents=True, exist_ok=True)
    file.write_text(json.dumps({'level': level, 'dry_run': preview, 'materials': results}, ensure_ascii=False, indent=1), encoding='utf-8')
    counts = {}
    for path, result in results.items():
        counts[result['decision']] = counts.get(result['decision'], 0) + 1
        if result['decision'] != 'ok':
            log('  [%s] %s: %s' % (result['decision'], path, result['detail']))
    log('COMPLETE%s %s errors=%d' % (' (preview)' if preview else '', counts, counts.get('failed', 0)))


main()
if '-RetroQuit' in unreal.SystemLibrary.get_command_line():
    unreal.SystemLibrary.quit_editor()
