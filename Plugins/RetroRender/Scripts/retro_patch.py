"""マテリアルへの RetroRender ジオメトリ処理の追加・取り外し（ライブラリ）。PatchRetroMaterials.py から使う。

追加するノードは説明が "RetroRender ..." で始まり、強さは MPC で決まる。MPC の既定値は 0 なので、プリセットを
適用していない間のマテリアルの出力は元と同じになる:
  snap  : 既存の WPO -> MF_RetroVertexSnap -> WPO
  world : WorldPosition -> MF_RetroAffine3 -> 元の接続先
  uv    : TexCoord -> MF_RetroAffine2 -> 元の接続先
  texel : UV -> MF_RetroTexel -> サンプラー（UV と DDX/DDY）

安全のための約束:
  - 機能ごとに状態を調べ、足りないものだけを足す（同じ処理を2回入れない）。機能ごとに外せる。
  - 変更前のグラフの接続を記録し、コンパイルや保存に失敗したら、その接続へ戻す。保存するのは全て成功した後だけ。
  - 未保存の変更があるマテリアルと、対応していない構成は、理由を付けて飛ばす。
"""
from pathlib import Path
import hashlib
import shutil
import time
import unreal
import retro_project

lib, mel, tool = unreal.EditorAssetLibrary, unreal.MaterialEditingLibrary, unreal.RetroRenderEditorLibrary
WPO = unreal.MaterialProperty.MP_WORLD_POSITION_OFFSET
TAG = 'RetroRender'
AFFINE = {'world': 'MF_RetroAffine3', 'uv': 'MF_RetroAffine2'}
MAX_COLLECTIONS = 2  # UEのマテリアルが参照できる MPC の数の上限
BACKUP = retro_project.saved_dir() / 'MaterialBackup'


class Unsupported(Exception):
    """パッチの対象にできない（失敗ではない）。"""


def log(msg):
    unreal.log_warning('[RetroPatch] ' + msg)


# ---------------------------------------------------------------- グラフの読み取り
def package(obj):
    return obj.get_path_name().split('.')[0]


def desc(e):
    return str(e.get_editor_property('desc'))


def tagged(e):
    return desc(e).startswith(TAG)


def same(a, b):
    # 同じUObjectのPythonラッパーが等しいとは限らないので、パスで比べる。
    return a is not None and b is not None and a.get_path_name() == b.get_path_name()


def function_name(e):
    if not isinstance(e, unreal.MaterialExpressionMaterialFunctionCall):
        return ''
    f = e.get_editor_property('material_function')
    return f.get_name() if f else ''


def pins(m, e):
    """[(入力名, 接続元ノード, 接続元の出力名)]"""
    result = []
    for name, src in zip(mel.get_material_expression_input_names(e), mel.get_inputs_for_material_expression(m, e)):
        out = None
        if src:
            r = mel.get_input_node_output_name_for_material_expression(e, src)
            out = r[-1] if isinstance(r, tuple) else r
        result.append((name, src, out))
    return result


def consumers(m, node):
    """[(ノード, 入力名, nodeの出力名)] nodeを読んでいる入力。"""
    return [(e, name, out) for e in mel.get_material_expressions(m) for name, src, out in pins(m, e) if same(src, node)]


def wpo_source(m):
    src = mel.get_material_property_input_node(m, WPO)
    return (src, mel.get_material_property_input_node_output_name(m, WPO)) if src else (None, '')


def patch_nodes(m, feature):
    """そのfeatureとして入れた、今もつながっているノード。"""
    wpo = wpo_source(m)[0]
    found = []
    for e in mel.get_material_expressions(m):
        if not tagged(e):
            continue
        fn = function_name(e)
        match = {'snap': fn.startswith('MF_RetroVertexSnap'), 'world': fn == AFFINE['world'], 'uv': fn == AFFINE['uv'], 'texel': fn == 'MF_RetroTexel'}[feature]
        if match and (same(e, wpo) or consumers(m, e)):
            found.append(e)
    return found


def features_of(m):
    return {f for f in retro_project.FEATURES if patch_nodes(m, f)}


def collections_used(graph, seen=None):
    """マテリアル（入れ子の関数も含む）が参照している MPC のパス。"""
    seen = set() if seen is None else seen
    found = set()
    if graph.get_path_name() in seen:
        return found
    seen.add(graph.get_path_name())
    is_material = isinstance(graph, unreal.Material)
    for e in (mel.get_material_expressions(graph) if is_material else mel.get_material_function_expressions(graph)):
        if isinstance(e, unreal.MaterialExpressionCollectionParameter):
            c = e.get_editor_property('collection')
            if c:
                found.add(package(c))
        elif isinstance(e, unreal.MaterialExpressionMaterialFunctionCall):
            f = e.get_editor_property('material_function')
            while f and isinstance(f, unreal.MaterialFunctionInstance):
                f = f.get_editor_property('parent')
            if isinstance(f, unreal.MaterialFunction):
                found |= collections_used(f, seen)
    return found


# ---------------------------------------------------------------- 事前の判定
def snap_function(m, config):
    """このマテリアルに使う頂点スナップ関数のパス。登録済みの追加 MPC を使っていれば、その MPC の関数を選ぶ。"""
    used = collections_used(m)
    for collection in config['snap_collections']:
        path = retro_project.snap_function_path(collection)
        if collection in used and lib.does_asset_exist(path):
            return path, collection
    return retro_project.snap_function_path(None), retro_project.PLUGIN_ROOT + '/MPC_Retro'


def check_supported(m, wanted, config):
    if m.get_editor_property('material_domain') != unreal.MaterialDomain.MD_SURFACE:
        raise Unsupported('not a surface material')
    if m.get_editor_property('use_material_attributes'):
        raise Unsupported('Material Attributes graph (not supported)')
    used = collections_used(m)
    needed = set()
    if 'snap' in wanted:
        needed.add(snap_function(m, config)[1])
    if wanted & {'world', 'uv', 'texel'}:
        needed.add(retro_project.PLUGIN_ROOT + '/MPC_Retro')
    if len(used | needed) > MAX_COLLECTIONS:
        raise Unsupported('would use %d parameter collections (UE limit %d): %s. Register one of them in snap_collections and run GenerateProjectAssets.py'
                          % (len(used | needed), MAX_COLLECTIONS, sorted(used)))


def plan(path, wanted, config):
    """変更せずに、何をするかだけを返す。"""
    m = unreal.load_asset(path) if lib.does_asset_exist(path) else None
    if not isinstance(m, unreal.Material):
        return {'decision': 'missing', 'detail': 'not found (asset pack not installed?)', 'present': [], 'add': []}
    present = features_of(m)
    add = set(wanted) - present
    result = {'present': sorted(present), 'add': sorted(add), 'decision': 'patch' if add else 'ok', 'detail': ''}
    if not add:
        result['detail'] = 'already patched'
        return result
    try:
        check_supported(m, add, config)
    except Unsupported as reason:
        result.update(decision='skip', detail=str(reason), add=[])
        return result
    notes = ['add ' + '+'.join(sorted(add))]
    if 'snap' in add:
        notes.append(snap_function(m, config)[0].split('/')[-1])
        if wpo_source(m)[0]:
            notes.append('existing WPO is kept (chained)')
    result['detail'] = ', '.join(notes)
    return result


# ---------------------------------------------------------------- グラフの変更
def connect(a, a_out, b, b_in):
    if not mel.connect_material_expressions(a, a_out or '', b, b_in):
        raise RuntimeError('connect %s.%s -> %s.%s (inputs %s)' % (a.get_name(), a_out, b.get_name(), b_in, mel.get_material_expression_input_names(b)))


def tag(e, what):
    e.set_editor_property('desc', '%s %s' % (TAG, what))
    return e


def call(m, function_path, x, y, what):
    function = unreal.load_asset(function_path)
    if not function:
        raise RuntimeError('missing function ' + function_path)
    node = mel.create_material_expression(m, unreal.MaterialExpressionMaterialFunctionCall, x, y)
    node.set_editor_property('material_function', function)
    return tag(node, what)


def position(e):
    return mel.get_material_expression_node_position(e)


def _add_snap(m, config):
    src, out = wpo_source(m)
    x, y = position(src) if src else (-400, 600)
    snap = call(m, snap_function(m, config)[0], x + 250, y + 150, 'vertex snap')
    if src:
        connect(src, out, snap, 'WPO')
    if not mel.connect_material_property(snap, 'WPO', WPO):
        raise RuntimeError('cannot connect World Position Offset')


def _add_affine(m, nodes, feature):
    """nodes（同じ値を出すノード）の接続先を、1つのアフィン関数へつなぎ替える。"""
    users = [u for n in nodes for u in consumers(m, n)]
    if not users:
        return
    x, y = position(nodes[0])
    affine = call(m, '%s/%s' % (retro_project.PLUGIN_ROOT, AFFINE[feature]), x + 180, y + (120 if feature == 'world' else -80), 'affine ' + feature)
    connect(nodes[0], '', affine, 'Value')
    for e, name, _ in users:
        connect(affine, 'Value', e, name)


def _add_world(m):
    for node in [e for e in mel.get_material_expressions(m) if isinstance(e, unreal.MaterialExpressionWorldPosition) and not tagged(e)]:
        _add_affine(m, [node], 'world')


def _add_uv(m):
    groups = {}
    for tc in [e for e in mel.get_material_expressions(m) if isinstance(e, unreal.MaterialExpressionTextureCoordinate) and not tagged(e)]:
        key = tuple(tc.get_editor_property(p) for p in ('coordinate_index', 'u_tiling', 'v_tiling', 'un_mirror_u', 'un_mirror_v'))
        groups.setdefault(key, []).append(tc)
    for nodes in groups.values():
        _add_affine(m, nodes, 'uv')


def _add_texel(m):
    scale = next((e for e in mel.get_material_expressions(m) if tagged(e) and desc(e).endswith('texel scale')), None)
    for s in [e for e in mel.get_material_expressions(m) if isinstance(e, unreal.MaterialExpressionTextureSample) and not tagged(e)]:
        if s.get_editor_property('mip_value_mode') != unreal.TextureMipValueMode.TMVM_NONE:
            continue  # Mipを自前で指定しているサンプラーは変えない
        uv = next((p for p in pins(m, s) if p[0] in ('UVs', 'Coordinates')), None)
        if not uv:
            continue
        name, src, out = uv
        x, y = position(s)
        if src is None:
            src, out = tag(mel.create_material_expression(m, unreal.MaterialExpressionTextureCoordinate, x - 500, y + 60), 'texcoord'), ''
            src.set_editor_property('coordinate_index', s.get_editor_property('const_coordinate'))
        if scale is None:
            scale = tag(mel.create_material_expression(m, unreal.MaterialExpressionScalarParameter, x - 500, y + 160), 'texel scale')
            for prop, value in (('parameter_name', 'RetroTexelScale'), ('default_value', 1.0), ('group', 'Retro')):
                scale.set_editor_property(prop, value)
        texel = call(m, retro_project.PLUGIN_ROOT + '/MF_RetroTexel', x - 250, y + 60, 'texel')
        connect(src, out, texel, 'UV')
        connect(scale, '', texel, 'Scale')
        s.set_editor_property('mip_value_mode', unreal.TextureMipValueMode.TMVM_DERIVATIVE)
        names = mel.get_material_expression_input_names(s)
        connect(texel, 'UV', s, name)
        for axis in ('DDX', 'DDY'):
            connect(texel, axis, s, next(n for n in names if n.upper().startswith(axis)))


def _remove(m, feature):
    """featureのノードを迂回させて、入れる前の接続に戻す（ノードの削除は purge で行う）。"""
    for node in patch_nodes(m, feature):
        src, out = next(((s, o) for n, s, o in pins(m, node) if n in ('WPO', 'Value', 'UV')), (None, None))
        if src is not None and tagged(src) and desc(src).endswith('texcoord'):
            src = None  # 組み込みのときに作ったTexCoord。元は未接続だった
        users = consumers(m, node)
        if feature == 'snap' and same(wpo_source(m)[0], node):
            if src:
                mel.connect_material_property(src, out or '', WPO)
            else:
                mel.disconnect_material_property(m, WPO)
        if feature == 'texel':
            for s in {e.get_path_name(): e for e, _, _ in users}.values():
                pin = next(n for n in mel.get_material_expression_input_names(s) if n in ('UVs', 'Coordinates'))
                for axis_pin in [n for n in mel.get_material_expression_input_names(s) if n.upper().startswith(('DDX', 'DDY'))]:
                    mel.disconnect_material_expressions(s, axis_pin)
                if src:
                    connect(src, out, s, pin)
                else:
                    mel.disconnect_material_expressions(s, pin)
                s.set_editor_property('mip_value_mode', unreal.TextureMipValueMode.TMVM_NONE)
            continue
        for e, name, _ in users:
            if src:
                connect(src, out, e, name)
            else:
                mel.disconnect_material_expressions(e, name)


def purge(m):
    """どこからも読まれていない RetroRender のノードを取り除く。"""
    while True:
        wpo = wpo_source(m)[0]
        orphans = [e for e in mel.get_material_expressions(m) if tagged(e) and not same(e, wpo) and not consumers(m, e)]
        if not orphans:
            return
        tool.remove_retro_expressions(m, orphans)


# ---------------------------------------------------------------- 保存・復元
def asset_file(path):
    """パッケージのファイル（/Game だけ。それ以外は対象にしない）。"""
    return Path(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_content_dir())) / (path[len('/Game/'):] + '.uasset') if path.startswith('/Game/') else None


def digest(file):
    return hashlib.sha256(file.read_bytes()).hexdigest() if file and file.exists() else None


def backup(path, run):
    """初回の原本（MaterialBackup/）と、今回の変更前（MaterialBackup/History/<run>/）を残す。"""
    src = asset_file(path)
    if not src or not src.exists():
        return None
    rel = path[len('/Game/'):] + '.uasset'
    for dst in (BACKUP / rel, BACKUP / 'History' / run / rel):
        if not dst.exists():
            dst.parent.mkdir(parents=True, exist_ok=True)
            shutil.copy2(src, dst)
    return str(BACKUP / 'History' / run / rel)


def save(asset, path):
    """保存し、ディスク上のファイルが実際に書き換わったことまで確かめる。"""
    file = asset_file(path)
    before = file.stat().st_mtime_ns if file and file.exists() else None
    if not lib.save_loaded_asset(asset, only_if_is_dirty=False):
        raise RuntimeError('save failed (read-only or checked out elsewhere?): ' + path)
    if file and (not file.exists() or file.stat().st_size == 0 or file.stat().st_mtime_ns == before):
        raise RuntimeError('file on disk was not updated: ' + path)


def is_dirty(asset):
    names = {p.get_name() for p in unreal.EditorLoadingAndSavingUtils.get_dirty_content_packages()}
    return package(asset) in names


def change(path, edit, run, dry_run=False):
    """editでグラフを変え、コンパイル・保存まで成功したときだけ確定する。失敗したら接続を元へ戻して例外を出す。"""
    m = unreal.load_asset(path)
    if is_dirty(m):
        raise Unsupported('has unsaved changes; save or revert it first')
    before = tool.snapshot_material_graph(m)
    kept = backup(path, run)
    entry = {'time': time.strftime('%Y-%m-%d %H:%M:%S'), 'features_before': sorted(features_of(m)), 'sha256_before': digest(asset_file(path)), 'backup': kept}
    try:
        edit(m)
        mel.recompile_material(m)
        errors, checked = tool.get_material_compile_errors(m)
        if errors:
            raise RuntimeError('compile: %s' % [str(e) for e in errors][:3])
        purge(m)
        save(m, path)
    except Exception:
        if not tool.restore_material_graph(m, before):
            unreal.log_error('[RetroPatch] could not restore the graph of %s in memory; the file on disk is unchanged. Reload the asset without saving.' % path)
        raise
    entry.update(features_after=sorted(features_of(m)), sha256_after=digest(asset_file(path)), shader_checked=bool(checked))
    return before, tool.snapshot_material_graph(m), entry


def snapshot_file(path):
    return BACKUP / (path.strip('/') + '.graph.txt')


def patch(path, wanted, config, run):
    """足りない機能だけを足す。戻り値: (結果, 履歴の1件 or None)"""
    decision = plan(path, wanted, config)
    if decision['decision'] != 'patch':
        return decision, None
    add = set(decision['add'])

    def edit(m):
        # uv/world を先に入れると、texel はアフィン後のUVを読む（後から足しても同じ順になる）。
        if 'snap' in add:
            _add_snap(m, config)
        if 'world' in add:
            _add_world(m)
        if 'uv' in add:
            _add_uv(m)
        if 'texel' in add:
            _add_texel(m)

    before, _, entry = change(path, edit, run)
    if not decision['present']:
        snapshot_file(path).parent.mkdir(parents=True, exist_ok=True)
        snapshot_file(path).write_text(before, encoding='utf-8')
    entry['action'] = 'patch'
    # 対象のノードが無かった機能（例: TexCoordの無いマテリアルのuv）は入らないので、実際に入ったものを報告する。
    done = sorted(set(entry['features_after']) - set(entry['features_before']))
    decision.update(decision='patched', add=done)
    log('patched %s: %s%s' % (path, '+'.join(done) or 'nothing to add', '' if entry['shader_checked'] else ' (shader compile not checked: no RHI)'))
    return decision, entry


def unpatch(path, run, only=None):
    """機能を外す（onlyを省くと全部）。全部外したときは、最初の組み込み前に記録した接続と一致するかも返す。"""
    m = unreal.load_asset(path) if lib.does_asset_exist(path) else None
    present = features_of(m) if isinstance(m, unreal.Material) else set()
    remove = present & set(only or retro_project.FEATURES)
    if not remove:
        return {'decision': 'ok', 'detail': 'nothing to remove', 'present': sorted(present)}, None

    def edit(m):
        for feature in ('texel', 'uv', 'world', 'snap'):  # 入れた順の逆
            if feature in remove:
                _remove(m, feature)

    _, after, entry = change(path, edit, run)
    entry['action'] = 'unpatch'
    result = {'decision': 'reverted', 'detail': 'removed ' + '+'.join(sorted(remove)), 'present': entry['features_after']}
    stored = snapshot_file(path)
    if not entry['features_after'] and stored.exists():
        result['matches_original'] = entry['matches_original'] = stored.read_text(encoding='utf-8') == after
        result['detail'] += ', graph identical to the original' if result['matches_original'] else ', graph differs from the recorded original (edited after patching?)'
    log('reverted %s: %s' % (path, result['detail']))
    return result, entry


# ---------------------------------------------------------------- FBX のマテリアルインスタンス
def fbx_copy(config, run):
    """Interchange の FBX Phong をプロジェクト側へ複製し、機能を入れたもの。無ければ作る。"""
    path = retro_project.fbx_copy_path()
    if not lib.does_asset_exist(path):
        if not lib.does_asset_exist(retro_project.FBX_PHONG):
            raise Unsupported('Interchange Assets plugin is not enabled')
        lib.make_directory(retro_project.generated_root())
        if not lib.duplicate_asset(retro_project.FBX_PHONG, path) or not lib.save_asset(path, only_if_is_dirty=False):
            raise RuntimeError('cannot create ' + path)
    patch(path, {'snap', 'uv', 'texel'}, config, run)
    return unreal.load_asset(path)


def reparent(mi_path, parent, run):
    """MIの親を替えて保存する。戻り値は元の親のパス（既にその親ならNone）。"""
    mi = unreal.load_asset(mi_path)
    original = mi.get_editor_property('parent')
    if same(original, parent):
        return None
    if is_dirty(mi):
        raise Unsupported('has unsaved changes; save or revert it first')
    backup(mi_path, run)
    try:
        mel.set_material_instance_parent(mi, parent)
        save(mi, mi_path)
    except Exception:
        mel.set_material_instance_parent(mi, original)
        raise
    return package(original)
