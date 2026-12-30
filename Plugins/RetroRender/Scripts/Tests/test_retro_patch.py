"""retro_patch.py のテスト。使い捨てのマテリアルを /Game/RetroRenderTest に作り、終わったら消す。

  UnrealEditor-Cmd <Project>.uproject -run=pythonscript -script=<this> -unattended -nosplash [-NullRHI | -AllowCommandletRendering]
-NullRHI ではグラフの追加・取り外しの組み合わせを、描画できる実行方法ではシェーダーのエラー検出も調べる。
"""
from pathlib import Path
import itertools
import os
import stat
import sys
import traceback
import unreal
sys.path.insert(0, str(Path(__file__).resolve().parent.parent))
sys.dont_write_bytecode = True
import retro_project  # noqa: E402
import retro_patch as rp  # noqa: E402

lib, mel, tool = unreal.EditorAssetLibrary, unreal.MaterialEditingLibrary, unreal.RetroRenderEditorLibrary
factory = unreal.AssetToolsHelpers.get_asset_tools()
ALL = {'snap', 'world', 'uv', 'texel'}
RHI = '-nullrhi' not in unreal.SystemLibrary.get_command_line().lower()
ROOT = '/Game/RetroRenderTest' + ('Shader' if RHI else '')  # 2つの実行方法を同時に動かせるように分ける
rp.BACKUP = retro_project.saved_dir() / ('TestBackup' + ('Shader' if RHI else ''))  # 本物のバックアップと混ぜない
config = {'targets': {}, 'snap_collections': [ROOT + '/MPC_A'], 'chained': {}, 'generated_root': ROOT + '/Generated'}
retro_project.load_config = lambda: config
passed, failed = [], []
P = unreal.MaterialProperty


def check(name, ok, detail=''):
    (passed if ok else failed).append(name)
    if not ok:
        unreal.log_error('[RetroTest] FAIL %s %s' % (name, detail))


def node(m, cls, **props):
    e = mel.create_material_expression(m, getattr(unreal, 'MaterialExpression' + cls), -600, 0)
    for k, v in props.items():
        e.set_editor_property(k, v)
    return e


def link(a, b, pin, out=''):
    assert mel.connect_material_expressions(a, out, b, pin), (a.get_name(), b.get_name(), pin)


def new_material(name):
    return factory.create_asset(name, ROOT, unreal.Material, unreal.MaterialFactoryNew())


def new_collection(name):
    c = factory.create_asset(name, ROOT, unreal.MaterialParameterCollection, unreal.MaterialParameterCollectionFactoryNew())
    p = unreal.CollectionScalarParameter()
    p.set_editor_property('parameter_name', 'Foo')
    c.set_editor_property('scalar_parameters', [p])
    lib.save_loaded_asset(c)
    return c


def finish(m):
    mel.recompile_material(m)
    assert lib.save_loaded_asset(m, only_if_is_dirty=False)
    return rp.package(m)


def rich_material(name, chained=True):
    """既存のWPO・タイリング付きUV・UV未接続のサンプラー・ワールド座標・自前でMipを決めるサンプラーを持つマテリアル。"""
    m = new_material(name)
    texture = unreal.load_asset('/Engine/EngineResources/DefaultTexture')
    if chained:
        wave, up, mul = node(m, 'Sine'), node(m, 'Constant3Vector'), node(m, 'Multiply')
        link(node(m, 'Time'), wave, '')
        link(wave, mul, 'A')
        link(up, mul, 'B')
        mel.connect_material_property(mul, '', P.MP_WORLD_POSITION_OFFSET)
    uv = node(m, 'TextureCoordinate', u_tiling=3.0, v_tiling=2.0)
    a, b, c, d = (node(m, 'TextureSample', texture=texture) for _ in range(4))
    link(uv, a, 'UVs')
    mask = node(m, 'ComponentMask', r=True, g=True, b=False, a=False)
    link(node(m, 'WorldPosition'), mask, '')
    link(mask, c, 'UVs')
    d.set_editor_property('mip_value_mode', unreal.TextureMipValueMode.TMVM_MIP_BIAS)
    link(uv, d, 'UVs')
    s1, s2, s3 = node(m, 'Add'), node(m, 'Add'), node(m, 'Add')
    link(a, s1, 'A', 'RGB'), link(b, s1, 'B', 'RGB'), link(s1, s2, 'A'), link(c, s2, 'B', 'RGB'), link(s2, s3, 'A'), link(d, s3, 'B', 'RGB')
    mel.connect_material_property(s3, '', P.MP_BASE_COLOR)
    # 1つのノードの別々の出力を、同じノードの2つのピンへつなぐ（取り違えずに戻せるか）
    append = node(m, 'AppendVector')
    link(a, append, 'A', 'R'), link(a, append, 'B', 'G')
    rough = node(m, 'ComponentMask', r=True, g=False, b=False, a=False)
    link(append, rough, '')
    mel.connect_material_property(rough, '', P.MP_ROUGHNESS)
    return finish(m)


def graph(path):
    return tool.snapshot_material_graph(unreal.load_asset(path))


def test_combinations():
    path = rich_material('M_Rich')
    original = graph(path)
    orders = list(itertools.permutations(sorted(ALL))) if not RHI else [('snap', 'world', 'uv', 'texel')]
    result, entry = rp.patch(path, ALL, config, 'test')
    check('patch all features', result['decision'] == 'patched' and rp.features_of(unreal.load_asset(path)) == ALL, result)
    if RHI:
        check('shader compile was checked', entry['shader_checked'])
    full = graph(path)
    result, entry = rp.patch(path, ALL, config, 'test')
    check('second run changes nothing', result['decision'] == 'ok' and entry is None and graph(path) == full, result)
    for order in orders:
        for i, feature in enumerate(order):
            rp.unpatch(path, 'test', [feature])
            left = rp.features_of(unreal.load_asset(path))
            check('remove %s in %s' % (feature, order), left == set(order[i + 1:]), left)
        check('graph restored after %s' % (order,), graph(path) == original)
        for feature in order:
            rp.patch(path, {feature}, config, 'test')
        check('add one by one %s' % (order,), rp.features_of(unreal.load_asset(path)) == ALL)
    result, _ = rp.unpatch(path, 'test')
    check('unpatch reports identical graph', result.get('matches_original') is True, result)
    check('no RetroRender nodes left', not [e for e in mel.get_material_expressions(unreal.load_asset(path)) if rp.tagged(e)])


def test_no_wpo():
    path = rich_material('M_NoWpo', chained=False)
    original = graph(path)
    rp.patch(path, {'snap'}, config, 'test')
    rp.unpatch(path, 'test')
    check('empty WPO stays empty', graph(path) == original)


def test_preview():
    path = rich_material('M_Preview')
    before, digest = graph(path), rp.digest(rp.asset_file(path))
    decision = rp.plan(path, ALL, config)
    check('preview lists additions', decision['decision'] == 'patch' and set(decision['add']) == ALL and 'chained' in decision['detail'], decision)
    check('preview changes nothing', graph(path) == before and rp.digest(rp.asset_file(path)) == digest and not rp.is_dirty(unreal.load_asset(path)))


def test_unsupported():
    attributes = new_material('M_Attributes')
    attributes.set_editor_property('use_material_attributes', True)
    ui = new_material('M_UI')
    ui.set_editor_property('material_domain', unreal.MaterialDomain.MD_UI)
    a, b = new_collection('MPC_X'), new_collection('MPC_Y')
    # 上限の2つを、入れ子の関数の中で使っているマテリアル
    inner = factory.create_asset('MF_Inner', ROOT, unreal.MaterialFunction, unreal.MaterialFunctionFactoryNew())
    outer = factory.create_asset('MF_Outer', ROOT, unreal.MaterialFunction, unreal.MaterialFunctionFactoryNew())
    p = mel.create_material_expression_in_function(inner, unreal.MaterialExpressionCollectionParameter)
    p.set_editor_property('collection', a), p.set_editor_property('parameter_name', 'Foo')
    mel.connect_material_expressions(p, '', mel.create_material_expression_in_function(inner, unreal.MaterialExpressionFunctionOutput), '')
    call = mel.create_material_expression_in_function(outer, unreal.MaterialExpressionMaterialFunctionCall)
    call.set_editor_property('material_function', inner)
    mel.connect_material_expressions(call, '', mel.create_material_expression_in_function(outer, unreal.MaterialExpressionFunctionOutput), '')
    for f in (inner, outer):
        mel.update_material_function(f)
        lib.save_loaded_asset(f)
    full = new_material('M_TwoCollections')
    add = node(full, 'Add')
    link(node(full, 'MaterialFunctionCall', material_function=outer), add, 'A')
    link(node(full, 'CollectionParameter', collection=b, parameter_name='Foo'), add, 'B')
    mel.connect_material_property(add, '', P.MP_ROUGHNESS)
    for m, word in ((attributes, 'Material Attributes'), (ui, 'surface'), (full, 'parameter collections')):
        path = finish(m)
        before = rp.digest(rp.asset_file(path))
        result, entry = rp.patch(path, {'snap'}, config, 'test')
        check('skip with reason: ' + word, result['decision'] == 'skip' and word in result['detail'] and entry is None and rp.digest(rp.asset_file(path)) == before, result)


def test_generated_function():
    import GenerateProjectAssets as gen
    a, b = new_collection('MPC_A'), new_collection('MPC_B')
    config['snap_collections'] = [rp.package(a), rp.package(b)]
    targets = [gen.generate(p)[0] for p in config['snap_collections']]
    check('one function per collection', targets == [ROOT + '/Generated/MF_RetroVertexSnap_MPC_A', ROOT + '/Generated/MF_RetroVertexSnap_MPC_B'] and all(lib.does_asset_exist(t) for t in targets), targets)
    check('functions read their own collection', [rp.collections_used(unreal.load_asset(t)) for t in targets] == [{rp.package(a)}, {rp.package(b)}])
    check('generation is repeatable', gen.generate(rp.package(a))[1] == 'up to date', gen.generate(rp.package(a)))
    m = new_material('M_UsesBoth')
    add = node(m, 'Add')
    link(node(m, 'CollectionParameter', collection=a, parameter_name='Foo'), add, 'A')
    link(node(m, 'CollectionParameter', collection=b, parameter_name='Foo'), add, 'B')
    mel.connect_material_property(add, '', P.MP_ROUGHNESS)
    path = finish(m)
    original = graph(path)
    result, _ = rp.patch(path, {'snap'}, config, 'test')
    check('material at the limit uses the generated function', result['decision'] == 'patched' and len(rp.collections_used(unreal.load_asset(path))) == 2, result)
    check('texel is refused at the limit', rp.patch(path, {'texel'}, config, 'test')[0]['decision'] == 'skip')
    rp.unpatch(path, 'test')
    check('generated function removed cleanly', graph(path) == original)


def test_failures():
    path = rich_material('M_ReadOnly')
    file = rp.asset_file(path)
    before, digest = graph(path), rp.digest(file)
    os.chmod(file, stat.S_IREAD)
    try:
        rp.patch(path, ALL, config, 'test')
        check('read-only save raises', False)
    except Exception:
        check('read-only save raises', True)
    finally:
        os.chmod(file, stat.S_IWRITE | stat.S_IREAD)
    check('graph restored after failed save', graph(path) == before)
    check('file untouched after failed save', rp.digest(file) == digest)
    dirty = unreal.load_asset(rich_material('M_Dirty'))
    dirty.modify()
    node(dirty, 'Constant')
    try:
        rp.patch(rp.package(dirty), {'snap'}, config, 'test')
        check('unsaved changes are refused', False)
    except rp.Unsupported:
        check('unsaved changes are refused', True)
    if RHI:
        broken = new_material('M_Broken')
        custom = node(broken, 'Custom', code='return this_is_not_hlsl;', output_type=unreal.CustomMaterialOutputType.CMOT_FLOAT1)
        custom.set_editor_property('inputs', [])
        mel.connect_material_property(custom, '', P.MP_ROUGHNESS)
        path = finish(broken)
        before, digest = graph(path), rp.digest(rp.asset_file(path))
        try:
            rp.patch(path, {'snap'}, config, 'test')
            check('shader error is detected', False)
        except RuntimeError as error:
            check('shader error is detected', 'compile' in str(error), error)
        check('graph and file restored after shader error', graph(path) == before and rp.digest(rp.asset_file(path)) == digest)


def test_instances():
    if not lib.does_asset_exist(retro_project.FBX_PHONG):
        return
    make = lambda name, parent: (lambda mi: (mel.set_material_instance_parent(mi, parent), lib.save_loaded_asset(mi), mi)[-1])(
        factory.create_asset(name, ROOT, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew()))
    parent = make('MI_Parent', unreal.load_asset(retro_project.FBX_PHONG))
    child = make('MI_Child', parent)
    copy = rp.fbx_copy(config, 'test')
    check('fbx copy has all features it supports', {'snap', 'uv', 'texel'} <= rp.features_of(copy), rp.features_of(copy))
    original = rp.reparent(rp.package(parent), copy, 'test')
    check('original parent is recorded', original == retro_project.FBX_PHONG, original)
    check('second reparent is a no-op', rp.reparent(rp.package(parent), copy, 'test') is None)
    check('child follows its own parent', rp.package(child.get_editor_property('parent')) == rp.package(parent) and rp.package(child.get_base_material()) == rp.package(copy))
    rp.reparent(rp.package(parent), unreal.load_asset(original), 'test')
    check('original parent restored', rp.package(child.get_base_material()) == retro_project.FBX_PHONG)


retro_project.scan_plugin_content()
if lib.does_directory_exist(ROOT):
    lib.delete_directory(ROOT)
lib.make_directory(ROOT)
for test in (test_combinations, test_no_wpo, test_preview, test_unsupported, test_generated_function, test_failures, test_instances):
    try:
        test()
    except Exception:
        check(test.__name__, False, traceback.format_exc())
lib.delete_directory(ROOT)
unreal.log_warning('[RetroTest] COMPLETE rhi=%s passed=%d failed=%d %s' % (RHI, len(passed), len(failed), failed))
