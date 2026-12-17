"""UE側の特別コインAssetを作成・設定します（headless commandlet、Editorを閉じて実行、再実行可）。

  bash Tools/Verification/run_ue_py.sh SourceArt/SpecialCoin/Scripts/ue_setup_special_coin.py -coinstep=<step>

step
  assets  : SM_SpecialCoin（FBX、Collisionなし、頂点カラー＝金色の面の陰影マスク）を Import、
            M_SpecialCoin（なければ作成）と MI_SpecialCoin_Gold／Navy／Glow を作成して Slot へ設定、
            Result／Stage Select の既存アイコン T_Result_IconCoin を新デザインの PNG で置き換え（参照・設定は維持）
  niagara : NS_CaptureImpact（既存の小さな星の弾け）を複製して NS_SpecialCoinCollect（取得時8粒）と
            NS_SpecialCoinTwinkle（待機中の1粒、ほぼ静止）を作り、数・寿命・大きさだけを調整
  wire    : BP_SpecialCoin（ASpecialCoin の子）を作成し Visual（USpecialCoinPresentationComponent）→ Mesh を構成、
            BP_BoarGameMode.SpecialCoinClass と DA_Stage01Config.SpecialCoinDefinitions（Stage01_Coin_001 / Stage01_CoinSpawn_001）を設定
Log: SourceArt/SpecialCoin/Logs/ue_setup_special_coin_<step>.json

niagara は保存後の終了処理で ToolsetRegistry の Assertion（Index >= 0）により exit 3 になるが、保存は済んでいる。
値とVMのCompileは別プロセスで GetEmitterInputValues／GetSystemCompileState を読んで確かめること。
M_SpecialCoin を作り直すときは .uasset を先にディスクから消すこと（delete_all_material_expressions は commandlet で落ちる）。
"""
import os, sys, json, traceback, unreal

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
_ARGS = sys.argv[1:] + unreal.SystemLibrary.get_command_line().split()
STEP = next((a.split('=', 1)[1] for a in _ARGS if a.startswith('-coinstep=')), None) or next((a for a in sys.argv[1:] if a in ('assets', 'niagara', 'wire')), 'assets')
ART = '/Game/REBoarGetch/Art/Meshes/SpecialCoin'
VFX = '/Game/REBoarGetch/Art/VFX/SpecialCoin'
BP_DIR, BP_NAME = '/Game/REBoarGetch/BP/SpecialCoin', 'BP_SpecialCoin'
ICON = '/Game/REBoarGetch/UI/Result/T_Result_IconCoin'
GAMEMODE = '/Game/REBoarGetch/BP/GameMode/BP_BoarGameMode'
STAGE_CONFIG = '/Game/REBoarGetch/DataAssets/StageConfig/DA_Stage01Config'
COIN_DEF = ('Stage01_Coin_001', 'Stage01_CoinSpawn_001')
TRIGGER_RADIUS = 60.0   # cm。コイン半径25cm＋手を伸ばした程度。見張り台の上でPlayerが触れる大きさ
E, MEL = unreal.EditorAssetLibrary, unreal.MaterialEditingLibrary
TOOLS = unreal.AssetToolsHelpers.get_asset_tools()
TS = 'NiagaraToolsets.NiagaraToolset_System'
rep = {'step': STEP}


def srgb(h):
    def lin(c):
        return c / 12.92 if c <= 0.04045 else ((c + 0.055) / 1.055) ** 2.4
    return unreal.LinearColor(*[lin(int(h[i:i + 2], 16) / 255.0) for i in (0, 2, 4)], 1.0)


def ensure(path, cls, factory):
    if E.does_asset_exist(path):
        return unreal.load_asset(path), False
    d, n = path.rsplit('/', 1)
    return TOOLS.create_asset(n, d, cls, factory), True


# ---------------------------------------------------------------- assets
def import_mesh():
    t = unreal.AssetImportTask()
    t.set_editor_property('filename', os.path.join(ROOT, 'FBX', 'SM_SpecialCoin.fbx'))
    t.set_editor_property('destination_path', ART)
    t.set_editor_property('destination_name', 'SM_SpecialCoin')
    t.set_editor_property('replace_existing', True)
    t.set_editor_property('automated', True)
    t.set_editor_property('save', False)
    ui = unreal.FbxImportUI()
    ui.set_editor_property('import_mesh', True)
    ui.set_editor_property('import_materials', False)
    ui.set_editor_property('import_textures', False)
    ui.set_editor_property('import_as_skeletal', False)
    sd = ui.get_editor_property('static_mesh_import_data')
    sd.set_editor_property('combine_meshes', True)
    sd.set_editor_property('auto_generate_collision', False)     # 取得判定はActorのSphere。見た目にCollisionは持たせない
    sd.set_editor_property('generate_lightmap_u_vs', False)      # 動く小物で静的ライトを焼かない
    sd.set_editor_property('normal_import_method', unreal.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS)
    sd.set_editor_property('vertex_color_import_option', unreal.VertexColorImportOption.REPLACE)
    t.set_editor_property('options', ui)
    TOOLS.import_asset_tasks([t])
    sm = unreal.load_asset(ART + '/SM_SpecialCoin')
    assert sm, 'mesh import failed'
    return sm


def p_vec(m, name, color, x, y):
    e = MEL.create_material_expression(m, unreal.MaterialExpressionVectorParameter, x, y)
    e.set_editor_property('parameter_name', name)
    e.set_editor_property('default_value', color)
    return e


def p_scalar(m, name, value, x, y):
    e = MEL.create_material_expression(m, unreal.MaterialExpressionScalarParameter, x, y)
    e.set_editor_property('parameter_name', name)
    e.set_editor_property('default_value', value)
    return e


def node(m, cls, x, y, a=None, b=None, alpha=None):
    e = MEL.create_material_expression(m, cls, x, y)
    for pin, src in (('A', a), ('B', b), ('Alpha', alpha)):
        if src is not None:
            MEL.connect_material_expressions(src[0], src[1], e, pin)
    return e


def build_master():
    """不透明・Default Lit。金色の陰影（頂点カラーR＝面取りのハイライト、G＝側面の陰）と取得時の白金色の発光（Custom Primitive Data）。"""
    path = ART + '/M_SpecialCoin'
    m, new = ensure(path, unreal.Material, unreal.MaterialFactoryNew())
    if not new:
        return m, False
    vc = MEL.create_material_expression(m, unreal.MaterialExpressionVertexColor, -1400, 0)
    base = p_vec(m, 'BaseColor', srgb('FFC83D'), -1400, 200)
    hi = p_vec(m, 'HighlightColor', srgb('FFF2A0'), -1400, 400)
    lo = p_vec(m, 'ShadowColor', srgb('D38B00'), -1400, 600)
    tone1 = node(m, unreal.MaterialExpressionLinearInterpolate, -1100, 300, (base, ''), (hi, ''), (vc, 'R'))
    tone = node(m, unreal.MaterialExpressionLinearInterpolate, -900, 400, (tone1, ''), (lo, ''), (vc, 'G'))
    glow = p_scalar(m, 'CollectGlow', 0.0, -1400, 800)
    glow.set_editor_property('use_custom_primitive_data', True)
    glow.set_editor_property('primitive_data_index', 0)
    flash = p_vec(m, 'FlashColor', srgb('FFF6D2'), -1400, 1000)
    base_out = node(m, unreal.MaterialExpressionLinearInterpolate, -600, 300, (tone, ''), (flash, ''), (glow, ''))
    self_illum = p_scalar(m, 'SelfIllumination', 0.12, -1100, 700)
    emissive_k = p_scalar(m, 'EmissiveStrength', 0.0, -1100, 800)
    k = node(m, unreal.MaterialExpressionAdd, -900, 750, (self_illum, ''), (emissive_k, ''))
    em_base = node(m, unreal.MaterialExpressionMultiply, -700, 650, (tone, ''), (k, ''))
    flash_k = p_scalar(m, 'FlashEmissive', 2.0, -1100, 1100)
    gk = node(m, unreal.MaterialExpressionMultiply, -900, 1000, (glow, ''), (flash_k, ''))
    em_flash = node(m, unreal.MaterialExpressionMultiply, -700, 950, (flash, ''), (gk, ''))
    em = node(m, unreal.MaterialExpressionAdd, -450, 800, (em_base, ''), (em_flash, ''))
    metal = p_scalar(m, 'Metallic', 0.3, -600, 500)
    rough = p_scalar(m, 'Roughness', 0.45, -600, 600)
    MEL.connect_material_property(base_out, '', unreal.MaterialProperty.MP_BASE_COLOR)
    MEL.connect_material_property(em, '', unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    MEL.connect_material_property(metal, '', unreal.MaterialProperty.MP_METALLIC)
    MEL.connect_material_property(rough, '', unreal.MaterialProperty.MP_ROUGHNESS)
    MEL.recompile_material(m)
    assert E.save_loaded_asset(m, False), 'save M_SpecialCoin'
    return m, True


# 色は仕様のHex（sRGB）。発光はシアンのリングだけ控えめに持たせ、金色は暗所で沈まない程度の自己照明に留める。
INSTANCES = {
    'Gold': {'vec': {'BaseColor': 'FFC83D', 'HighlightColor': 'FFF2A0', 'ShadowColor': 'D38B00'},
             'scalar': {'Metallic': 0.3, 'Roughness': 0.45, 'SelfIllumination': 0.12, 'EmissiveStrength': 0.0, 'FlashEmissive': 2.0}},
    'Navy': {'vec': {'BaseColor': '0B2A56', 'HighlightColor': '0B2A56', 'ShadowColor': '0B2A56'},
             'scalar': {'Metallic': 0.0, 'Roughness': 0.6, 'SelfIllumination': 0.05, 'EmissiveStrength': 0.0, 'FlashEmissive': 1.0}},
    'Glow': {'vec': {'BaseColor': '5FF4FF', 'HighlightColor': '5FF4FF', 'ShadowColor': '5FF4FF'},
             'scalar': {'Metallic': 0.0, 'Roughness': 0.5, 'SelfIllumination': 0.0, 'EmissiveStrength': 1.5, 'FlashEmissive': 2.0}},
}


def build_instances(master):
    out = {}
    for slot, p in INSTANCES.items():
        mi, new = ensure(ART + '/MI_SpecialCoin_' + slot, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
        mi.set_editor_property('parent', master)
        for k, v in p['vec'].items():
            MEL.set_material_instance_vector_parameter_value(mi, k, srgb(v))
        for k, v in p['scalar'].items():
            MEL.set_material_instance_scalar_parameter_value(mi, k, v)
        MEL.update_material_instance(mi)
        assert E.save_loaded_asset(mi, False), 'save ' + slot
        out[slot] = mi
    return out


def assign_slots(sm, mis):
    slots = []
    for i, s in enumerate(sm.get_editor_property('static_materials')):
        name = str(s.get_editor_property('material_slot_name'))
        assert name in mis, 'unexpected slot ' + name
        sm.set_material(i, mis[name])
        slots.append(name)
    body = sm.get_editor_property('body_setup')
    agg = body.get_editor_property('agg_geom') if body else None
    b = sm.get_bounding_box()
    info = {'slots': slots, 'tris': sm.get_num_triangles(0), 'verts': sm.get_num_vertices(0),
            'bounds_cm': [[round(b.min.x, 1), round(b.min.y, 1), round(b.min.z, 1)], [round(b.max.x, 1), round(b.max.y, 1), round(b.max.z, 1)]],
            'simple_collision': {k: len(agg.get_editor_property(k)) if agg else 0 for k in ('box_elems', 'sphere_elems', 'convex_elems')}}
    info['saved'] = E.save_loaded_asset(sm, False)
    return info


def replace_icon():
    tex = unreal.load_asset(ICON)
    keys = ('compression_settings', 'lod_group', 'mip_gen_settings', 'srgb', 'never_stream', 'address_x', 'address_y')
    before = {k: str(tex.get_editor_property(k)) for k in keys} if tex else None
    t = unreal.AssetImportTask()
    t.set_editor_property('filename', os.path.join(ROOT, 'Textures', 'T_Result_IconCoin.png'))
    t.set_editor_property('destination_path', ICON.rsplit('/', 1)[0])
    t.set_editor_property('destination_name', 'T_Result_IconCoin')
    t.set_editor_property('replace_existing', True)
    t.set_editor_property('replace_existing_settings', False)
    t.set_editor_property('automated', True)
    t.set_editor_property('save', False)
    TOOLS.import_asset_tasks([t])
    tex = unreal.load_asset(ICON)
    # replace_existing_settings=False で既存のUI用設定（圧縮・LOD Group等）を維持する。前後を記録して確かめる
    after = {k: str(tex.get_editor_property(k)) for k in keys}
    size = [tex.blueprint_get_size_x(), tex.blueprint_get_size_y()]
    return {'before': before, 'after': after, 'size': size, 'saved': E.save_loaded_asset(tex, False)}


# ---------------------------------------------------------------- niagara
LOG = []


def call(tool, args):
    r = unreal.ToolsetRegistry.execute_tool(TS, tool, json.dumps(args))
    err = r.get_editor_property('error')
    if str(err):
        LOG.append('%s ERR %s %s' % (tool, err, json.dumps(args)[:300]))
    val = r.get_value_as_json_string()
    data = json.loads(val) if val else None
    return json.loads(data) if isinstance(data, str) else data


def ref(sys_path, emitter, script='', module='', inputs=None):
    return {'system': {'refPath': sys_path}, 'emitterName': emitter, 'scriptName': script, 'moduleName': module,
            'rendererIndex': -1, 'inputNameStack': inputs or []}


def f(v):
    return {'struct': {'refPath': '/Script/Niagara.NiagaraFloat'}, 'value': {'value': v}}


def i32(v):
    return {'struct': {'refPath': '/Script/Niagara.NiagaraInt32'}, 'value': {'value': v}}


def vec3(x, y, z):
    return {'struct': {'refPath': '/Script/CoreUObject.Vector3f'}, 'value': {'x': x, 'y': y, 'z': z}}


def tune(path, omni, ribbon):
    sp = path + '.' + path.rsplit('/', 1)[1]

    def setin(em, script, module, names, data):
        call('SetStackInputData', {'stackInputRef': ref(sp, em, script, module, names), 'inputData': data})

    for em, p in (('OmnidirectionalBurst', omni), ('Ribbon_Trail_Leader', ribbon)):
        setin(em, 'EmitterUpdateScript', 'SpawnBurst_Instantaneous', ['Spawn Count'], i32(p['count']))
        if p['count'] == 0:
            continue
        setin(em, 'ParticleSpawnScript', 'InitializeParticle', ['Uniform Sprite Size Min'], f(p['size'][0]))
        setin(em, 'ParticleSpawnScript', 'InitializeParticle', ['Uniform Sprite Size Max'], f(p['size'][1]))
        setin(em, 'ParticleSpawnScript', 'InitializeParticle', ['Lifetime Min'], f(p['life'][0]))
        setin(em, 'ParticleSpawnScript', 'InitializeParticle', ['Lifetime Max'], f(p['life'][1]))
        setin(em, 'ParticleSpawnScript', 'ShapeLocation', ['Sphere Radius'], f(p['radius']))
        setin(em, 'ParticleUpdateScript', 'GravityForce', ['Gravity'], vec3(0, 0, p['gravity']))
        setin(em, 'ParticleUpdateScript', 'Drag', ['Drag'], f(p['drag']))
        if 'speed' in p:
            setin(em, 'ParticleSpawnScript', 'AddVelocity', ['Velocity Speed', 'Minimum'], f(p['speed'][0]))
            setin(em, 'ParticleSpawnScript', 'AddVelocity', ['Velocity Speed', 'Maximum'], f(p['speed'][1]))
    state = call('GetSystemCompileState', {'system': {'refPath': sp}})
    return state


def niagara():
    src = '/Game/REBoarGetch/Art/VFX/Capture/NS_CaptureImpact'
    out = {}
    # 取得：金色〜白の星を6〜10粒（ここでは8）、0.3〜0.45秒。Ribbonは短い光の尾を2本だけ残す。
    # 待機：1粒だけ、その場でScaleの変化（テンプレートのScaleSpriteSize）とFadeで0.2〜0.3秒。
    plans = {
        'NS_SpecialCoinCollect': ({'count': 8, 'size': (8.0, 14.0), 'life': (0.3, 0.45), 'radius': 12.0, 'gravity': -60.0, 'drag': 2.5},
                                  {'count': 2, 'size': (8.0, 11.0), 'life': (0.25, 0.35), 'radius': 10.0, 'gravity': -60.0, 'drag': 2.5}),
        'NS_SpecialCoinTwinkle': ({'count': 1, 'size': (14.0, 18.0), 'life': (0.22, 0.28), 'radius': 0.0, 'gravity': 0.0, 'drag': 0.0,
                                   'speed': (0.0, 0.0)},
                                  {'count': 0}),
    }
    for name, (omni, ribbon) in plans.items():
        path = VFX + '/' + name
        if not E.does_asset_exist(path):
            assert E.duplicate_asset(src, path), 'duplicate ' + name
        state = tune(path, omni, ribbon)
        out[name] = {'compile': state, 'saved': E.save_asset(path, False)}
    out['log'] = LOG
    return out


# ---------------------------------------------------------------- wire
SDS = None


def handles(bp):
    lib = unreal.SubobjectDataBlueprintFunctionLibrary
    out = {}
    for h in SDS.k2_gather_subobject_data_for_blueprint(bp):
        o = lib.get_object(lib.get_data(h))
        if o:
            out[o.get_name().replace('_GEN_VARIABLE', '')] = (h, o)
    return out


def add_comp(bp, parent_handle, cls, name):
    hs = handles(bp)
    if name in hs:
        return hs[name]
    lib = unreal.SubobjectDataBlueprintFunctionLibrary
    h, fail = SDS.add_new_subobject(unreal.AddNewSubobjectParams(parent_handle=parent_handle, new_class=cls, blueprint_context=bp))
    assert not str(fail), fail
    SDS.rename_subobject(h, unreal.Text(name))
    return h, lib.get_object(lib.get_data(h))


def wire():
    global SDS
    SDS = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
    path = BP_DIR + '/' + BP_NAME
    if E.does_asset_exist(path):
        bp = unreal.load_asset(path)
    else:
        fac = unreal.BlueprintFactory()
        fac.set_editor_property('parent_class', unreal.SpecialCoin)
        bp = TOOLS.create_asset(BP_NAME, BP_DIR, unreal.Blueprint, fac)
    hs = handles(bp)
    root_h = hs['CoinRoot'][0]
    vis_h, vis = add_comp(bp, root_h, unreal.SpecialCoinPresentationComponent, 'Visual')
    _, mesh = add_comp(bp, vis_h, unreal.StaticMeshComponent, 'CoinMesh')
    # 待機中の星・反射（sparkle_effect／twinkle_effect）は ue_setup_coin_sparkle.py の wire が設定する。
    vis.set_editor_property('collect_effect', unreal.load_asset(VFX + '/NS_SpecialCoinCollect'))
    # 専用の取得SEは未制作（仕様：無断で仮SEへ置き換えない）。CollectSoundは空のまま。
    mesh.set_editor_property('static_mesh', unreal.load_asset(ART + '/SM_SpecialCoin'))
    mesh.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
    mesh.set_collision_profile_name('NoCollision')
    mesh.set_editor_property('can_ever_affect_navigation', False)
    mesh.set_editor_property('generate_overlap_events', False)
    trig = handles(bp)['CollectTrigger'][1]
    trig.set_editor_property('sphere_radius', TRIGGER_RADIUS)
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    assert E.save_loaded_asset(bp, False), 'save BP'
    cls = unreal.load_object(None, path + '.' + BP_NAME + '_C')

    gm_bp = unreal.load_asset(GAMEMODE)
    gm = unreal.get_default_object(unreal.load_object(None, GAMEMODE + '.BP_BoarGameMode_C'))
    gm_before = str(gm.get_editor_property('special_coin_class'))
    gm.set_editor_property('special_coin_class', cls)
    unreal.BlueprintEditorLibrary.compile_blueprint(gm_bp)
    gm_saved = E.save_loaded_asset(gm_bp, False)

    da = unreal.load_asset(STAGE_CONFIG)
    defs = list(da.get_editor_property('special_coin_definitions'))
    if not any(str(d.get_editor_property('special_coin_id')) == COIN_DEF[0] for d in defs):
        d = unreal.SpecialCoinDefinition()
        d.set_editor_property('special_coin_id', COIN_DEF[0])
        d.set_editor_property('spawn_point_id', COIN_DEF[1])
        defs.append(d)
        da.set_editor_property('special_coin_definitions', defs)
    da_saved = E.save_loaded_asset(da, False)

    hs = handles(bp)
    cdo = unreal.get_default_object(cls)
    return {'bp': path, 'components': sorted(hs.keys()),
            'trigger_radius': handles(bp)['CollectTrigger'][1].get_editor_property('sphere_radius'),
            'gamemode': {'before': gm_before, 'after': str(gm.get_editor_property('special_coin_class')), 'saved': gm_saved},
            'stage01_coins': [[str(x.get_editor_property('special_coin_id')), str(x.get_editor_property('spawn_point_id'))]
                              for x in unreal.load_asset(STAGE_CONFIG).get_editor_property('special_coin_definitions')],
            'da_saved': da_saved, 'cdo': str(cdo)}


try:
    if STEP == 'assets':
        sm = import_mesh()
        master, created = build_master()
        rep['master'] = {'path': master.get_path_name(), 'created': created}
        rep['mesh'] = assign_slots(sm, build_instances(master))
        rep['icon'] = replace_icon()
    elif STEP == 'niagara':
        rep['niagara'] = niagara()
    else:
        rep['wire'] = wire()
    rep['ok'] = True
except Exception:
    rep['error'] = traceback.format_exc()
os.makedirs(os.path.join(ROOT, 'Logs'), exist_ok=True)
open(os.path.join(ROOT, 'Logs', 'ue_setup_special_coin_%s.json' % STEP), 'w').write(json.dumps(rep, indent=1, default=str))
unreal.log_warning('[SpecialCoin] setup COMPLETE ' + STEP)
