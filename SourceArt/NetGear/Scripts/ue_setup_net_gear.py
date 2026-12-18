"""UE側のガジェットギア版アミ（SK_NetGear）と Material を作成・設定します（headless commandlet、再実行可）。

  MSYS_NO_PATHCONV=1 bash Tools/Verification/run_ue_py.sh "$PWD/SourceArt/NetGear/Scripts/ue_setup_net_gear.py"

- SK_NetGear を Skeletal Mesh として FBX から Import する。
  - Skeleton は既存の mushitoriami_Skeleton を共有し、Bone の名前・階層は mushitoriami と同じ。
  - PhysicsAsset も既存のものを設定する。
  - Collision は持たない（捕獲判定は BP_NetGadget の CaptureCollision のまま）。
- 外装は ボアレーダーの MI_BoarRadar_White / _Blue / _Yellow をそのまま使う（同じ製品シリーズ）。
- 発光部は MI_NetGear_Glow（M_BoarRadarSignal の子、DisplayMode 0）。後から色・強さを変えられる。
- 網は M_NetGearMesh（Masked・両面）＋ MI_NetGear_Net。
  - 網目はテクスチャなしで UV から描く（菱形・結び目）。
  - 遠くで線が消えないよう、線の太さの下限を画面のピクセル幅で取る。
- 既存の mushitoriami・BP_NetGadget・BP_Display_Net は変更しない（差し替えはユーザー確認後）。
Log: SourceArt/NetGear/Logs/ue_setup_net_gear.json

M_NetGearMesh を作り直すときは .uasset を先にディスクから消すこと（delete_all_material_expressions は commandlet で落ちる）。
"""
import os, json, traceback, unreal

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
ART = '/Game/REBoarGetch/Art/Meshes/NetGear'
MESH = 'SK_NetGear'
OLD = '/Game/REBoarGetch/Art/Meshes/Net/mushitoriami'
RADAR = '/Game/REBoarGetch/Art/Meshes/BoarRadar/'
NET_MASTER = 'M_NetGearMesh'
E, MEL = unreal.EditorAssetLibrary, unreal.MaterialEditingLibrary
TOOLS = unreal.AssetToolsHelpers.get_asset_tools()
rep = {}

# 菱形の網目：U（袋の周方向 0..1）と V（縁→先端 0..1）を格子にし、斜め 2 方向の線と交点の結び目を描く。
# 線の太さは LineWidth（格子 1 マスに対する割合）と、画面上で MinPixelWidth ピクセル分の大きい方。
NET_HLSL = r'''
float2 g = UV * float2(CellsU, CellsV);
float a = g.x + g.y;
float b = g.x - g.y;
float da = abs(frac(a + 0.5) - 0.5);
float db = abs(frac(b + 0.5) - 0.5);
float wa = max(LineWidth, fwidth(a) * MinPixelWidth);
float wb = max(LineWidth, fwidth(b) * MinPixelWidth);
float ln = max(step(da, wa), step(db, wb));
float knot = step(da, max(KnotSize, wa)) * step(db, max(KnotSize, wb));
return max(ln, knot);
'''
NET_INPUTS = ['UV', 'CellsU', 'CellsV', 'LineWidth', 'KnotSize', 'MinPixelWidth']
NET_DEFAULTS = {'CellsU': 18.0, 'CellsV': 8.0, 'LineWidth': 0.055, 'KnotSize': 0.11, 'MinPixelWidth': 0.75}


def srgb(h):
    def lin(c):
        return c / 12.92 if c <= 0.04045 else ((c + 0.055) / 1.055) ** 2.4
    return unreal.LinearColor(*[lin(int(h[i:i + 2], 16) / 255.0) for i in (0, 2, 4)], 1.0)


def vec(v):
    return [round(v.x, 3), round(v.y, 3), round(v.z, 3)]


def ensure(path, cls, factory):
    if E.does_asset_exist(path):
        return unreal.load_asset(path), False
    d, n = path.rsplit('/', 1)
    return TOOLS.create_asset(n, d, cls, factory), True


def import_mesh():
    skel = unreal.load_asset(OLD + '_Skeleton')
    pa = unreal.load_asset(OLD + '_PhysicsAsset')
    assert skel and pa, 'old skeleton / physics asset missing'
    t = unreal.AssetImportTask()
    t.set_editor_property('filename', os.path.join(ROOT, 'FBX', MESH + '.fbx'))
    t.set_editor_property('destination_path', ART)
    t.set_editor_property('destination_name', MESH)
    t.set_editor_property('replace_existing', True)
    t.set_editor_property('automated', True)
    t.set_editor_property('save', False)
    ui = unreal.FbxImportUI()
    ui.set_editor_property('import_mesh', True)
    ui.set_editor_property('import_as_skeletal', True)
    ui.set_editor_property('mesh_type_to_import', unreal.FBXImportType.FBXIT_SKELETAL_MESH)
    ui.set_editor_property('skeleton', skel)
    ui.set_editor_property('create_physics_asset', False)
    ui.set_editor_property('physics_asset', pa)
    ui.set_editor_property('import_animations', False)
    ui.set_editor_property('import_materials', False)
    ui.set_editor_property('import_textures', False)
    sd = ui.get_editor_property('skeletal_mesh_import_data')
    sd.set_editor_property('import_morph_targets', False)
    sd.set_editor_property('normal_import_method', unreal.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS)
    t.set_editor_property('options', ui)
    TOOLS.import_asset_tasks([t])
    sk = unreal.load_asset(ART + '/' + MESH)
    assert sk, 'mesh import failed'
    return sk, skel, pa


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


def build_net_master():
    """Masked・両面・Default Lit。BaseColor = NetColor、OpacityMask = Custom(菱形の網目)。"""
    m, new = ensure(ART + '/' + NET_MASTER, unreal.Material, unreal.MaterialFactoryNew())
    if not new:
        return m, False
    m.set_editor_property('blend_mode', unreal.BlendMode.BLEND_MASKED)
    m.set_editor_property('two_sided', True)
    m.set_editor_property('opacity_mask_clip_value', 0.5)
    col = p_vec(m, 'NetColor', srgb('EEECE6'), -400, -200)
    rough = p_scalar(m, 'Roughness', 0.7, -400, -50)
    custom = MEL.create_material_expression(m, unreal.MaterialExpressionCustom, -400, 200)
    custom.set_editor_property('code', NET_HLSL)
    custom.set_editor_property('description', 'NetPattern')
    custom.set_editor_property('output_type', unreal.CustomMaterialOutputType.CMOT_FLOAT1)
    ins = []
    for n in NET_INPUTS:
        ci = unreal.CustomInput()
        ci.set_editor_property('input_name', n)
        ins.append(ci)
    custom.set_editor_property('inputs', ins)
    uv = MEL.create_material_expression(m, unreal.MaterialExpressionTextureCoordinate, -900, 150)
    MEL.connect_material_expressions(uv, '', custom, 'UV')
    for i, n in enumerate(NET_INPUTS[1:]):
        p = p_scalar(m, n, NET_DEFAULTS[n], -900, 250 + 100 * i)
        MEL.connect_material_expressions(p, '', custom, n)
    MEL.connect_material_property(col, '', unreal.MaterialProperty.MP_BASE_COLOR)
    MEL.connect_material_property(rough, '', unreal.MaterialProperty.MP_ROUGHNESS)
    MEL.connect_material_property(custom, '', unreal.MaterialProperty.MP_OPACITY_MASK)
    MEL.recompile_material(m)
    assert E.save_loaded_asset(m, False), 'save ' + NET_MASTER
    return m, True


def make_mi(name, parent, vecs, scalars):
    mi, _ = ensure(ART + '/' + name, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    mi.set_editor_property('parent', parent)
    for k, v in vecs.items():
        MEL.set_material_instance_vector_parameter_value(mi, k, srgb(v))
    for k, v in scalars.items():
        MEL.set_material_instance_scalar_parameter_value(mi, k, v)
    MEL.update_material_instance(mi)
    assert E.save_loaded_asset(mi, False), 'save ' + name
    return mi


def materials():
    net_master, created = build_net_master()
    rep['net_master_created'] = created
    signal = unreal.load_asset(RADAR + 'M_BoarRadarSignal')
    assert signal, 'M_BoarRadarSignal missing (run SourceArt/Radar/Scripts/ue_setup_boar_radar.py first)'
    out = {
        'Body_White': unreal.load_asset(RADAR + 'MI_BoarRadar_White'),
        'Panel_Blue': unreal.load_asset(RADAR + 'MI_BoarRadar_Blue'),
        'Accent_Yellow': unreal.load_asset(RADAR + 'MI_BoarRadar_Yellow'),
        # ボアレーダーの Glow と同じ値から始める。状態（通常・使用・捕獲成功・Cooldown）で変えるのは後の作業。
        'Glow': make_mi('MI_NetGear_Glow', signal, {'BaseColor': '2FB8C4', 'EmissiveColor': '33E6F2'},
                        {'Roughness': 0.3, 'EmissiveIntensity': 1.6, 'SignalStrength': 0.6, 'PulseIntensity': 0.0,
                         'DisplayMode': 0.0, 'IdleLevel': 0.35}),
        'Net': make_mi('MI_NetGear_Net', net_master, {'NetColor': 'EEECE6'}, dict(NET_DEFAULTS, Roughness=0.7)),
    }
    for k, v in out.items():
        assert v, 'missing material for ' + k
    return out


def bone_dump(sk):
    eas = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    a = eas.spawn_actor_from_class(unreal.SkeletalMeshActor, unreal.Vector(0, 0, 0), unreal.Rotator(0, 0, 0))
    c = a.skeletal_mesh_component
    c.set_skeletal_mesh_asset(sk) if hasattr(c, 'set_skeletal_mesh_asset') else c.set_skeletal_mesh(sk)
    out = {}
    for i in range(c.get_num_bones()):
        n = c.get_bone_name(i)
        t = c.get_socket_transform(n, unreal.RelativeTransformSpace.RTS_COMPONENT)
        out[str(n)] = {'parent': str(c.get_parent_bone(n)), 'loc': vec(t.translation)}
    eas.destroy_actor(a)
    return out


def assign(sk, mis, skel, pa):
    arr = sk.get_editor_property('materials')
    slots = []
    for i in range(len(arr)):
        m = arr[i]                      # element copies: write each one back into the array
        name = str(m.get_editor_property('material_slot_name'))
        assert name in mis, 'unexpected slot ' + name
        m.set_editor_property('material_interface', mis[name])
        arr[i] = m
        slots.append(name)
    sk.set_editor_property('materials', arr)
    if sk.get_editor_property('physics_asset') != pa:
        sk.set_editor_property('physics_asset', pa)
    b = sk.get_bounds()
    ses = unreal.get_editor_subsystem(unreal.SkeletalMeshEditorSubsystem)
    info = {'slots': slots,
            'materials': [m.get_editor_property('material_interface').get_name() for m in sk.get_editor_property('materials')],
            'skeleton': sk.get_editor_property('skeleton').get_path_name(),
            'shares_old_skeleton': sk.get_editor_property('skeleton') == skel,
            'physics_asset': sk.get_editor_property('physics_asset').get_path_name(),
            'lods': ses.get_lod_count(sk), 'verts_lod0': ses.get_num_verts(sk, 0),
            'bounds': {'origin': vec(b.origin), 'extent': vec(b.box_extent)},
            'morph_targets': [str(n) for n in sk.get_all_morph_target_names()]}
    info['saved'] = E.save_loaded_asset(sk, False)
    return info


def main():
    try:
        sk, skel, pa = import_mesh()      # mushitoriami_Skeleton is not saved here (git shows whether it changed)
        mis = materials()
        rep['materials'] = {k: v.get_path_name() for k, v in mis.items()}
        rep['mesh'] = assign(sk, mis, skel, pa)
        new_b, old_b = bone_dump(sk), bone_dump(unreal.load_asset(OLD))
        rep['bones_new'] = new_b
        rep['bones_match_old'] = {n: {'parent_same': new_b.get(n, {}).get('parent') == v['parent'],
                                      'loc_delta': round(sum((a - b) ** 2 for a, b in zip(new_b[n]['loc'], v['loc'])) ** 0.5, 3)
                                      if n in new_b else None}
                                  for n, v in old_b.items()}
        ob = unreal.load_asset(OLD).get_bounds()
        rep['old_bounds'] = {'origin': vec(ob.origin), 'extent': vec(ob.box_extent)}
        rep['ok'] = True
    except Exception:
        rep['ok'] = False
        rep['error'] = traceback.format_exc()
        unreal.log_error(rep['error'])
    os.makedirs(os.path.join(ROOT, 'Logs'), exist_ok=True)
    with open(os.path.join(ROOT, 'Logs', 'ue_setup_net_gear.json'), 'w', encoding='utf-8') as f:
        json.dump(rep, f, indent=1, ensure_ascii=False)
    unreal.log_warning('[NetGear] COMPLETE ok=%s' % rep.get('ok'))


main()
