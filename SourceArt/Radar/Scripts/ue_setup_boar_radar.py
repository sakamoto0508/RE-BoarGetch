"""UE側のボアレーダー本体 Mesh と Material を作成・設定します（headless commandlet、再実行可）。

  MSYS_NO_PATHCONV=1 bash Tools/Verification/run_ue_py.sh "$PWD/SourceArt/Radar/Scripts/ue_setup_boar_radar.py"

- SM_BoarRadar を FBX から Import（Collision なし・Lightmap UV 生成なし・Nanite なし。手持ちの見た目専用）
- 外装（白・青・黄）は既存の M_RecoveryBatteryCell（単色・不透明）を親にした MI で色だけ変える
- 発光部（センサー・サイドライン）と波形モニターは新規 M_BoarRadarSignal を親にした MI
    EmissiveColor / EmissiveIntensity / SignalStrength / PulseIntensity を後から BP・MID で動かせる
    DisplayMode 0 = 一様に光る（Glow）、1 = UV 0..1 の表示面に波形とグリッドを描く（Screen）
    今は静止表示（Time 未使用、波形の位相は WavePhase で固定）
- 既存 BP（BP_BoarRadarGadget 等）への設定や Catalog 登録はしない
Log: SourceArt/Radar/Logs/ue_setup_boar_radar.json

M_BoarRadarSignal を作り直すときは .uasset を先にディスクから消すこと（delete_all_material_expressions は commandlet で落ちる）。
"""
import os, json, traceback, unreal

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
ART = '/Game/REBoarGetch/Art/Meshes/BoarRadar'
MESH = 'SM_BoarRadar'
MASTER = 'M_BoarRadarSignal'
SOLID_MASTER = '/Game/REBoarGetch/Art/Meshes/RecoveryBattery/M_RecoveryBatteryCell'
E, MEL = unreal.EditorAssetLibrary, unreal.MaterialEditingLibrary
TOOLS = unreal.AssetToolsHelpers.get_asset_tools()
rep = {}

# 表示面の UV は Blender 側 screen_uv() と対応（表示面 0..1、ガラス縁は範囲外、その他の Screen 面は (-1,-1)）。
# Blender のプレビュー画像 wave_image() と同じ式。
SIGNAL_HLSL = r'''
float inside = step(0.0, UV.x) * step(UV.x, 1.0) * step(0.0, UV.y) * step(UV.y, 1.0);
float u = saturate(UV.x);
float amp = lerp(0.05, 0.30, saturate(SignalStrength));
float env = sin(u * 3.14159265);
float wave = 0.5 + amp * env * (0.7 * sin(u * 6.2831853 * 2.5 + WavePhase) + 0.3 * sin(u * 6.2831853 * 6.0 + 1.7 * WavePhase));
float ln = saturate(1.0 - abs(UV.y - wave) / max(LineWidth, 1e-4));
ln *= ln;
float grid = (frac(UV.x * 6.0) < 0.04 || frac(UV.y * 4.0) < 0.05) ? GridIntensity : 0.0;
float screen = saturate(ln + grid + Floor) * inside;
return lerp(1.0, screen, DisplayMode) * lerp(IdleLevel, 1.0, saturate(SignalStrength)) * (1.0 + PulseIntensity);
'''
SIGNAL_INPUTS = ['UV', 'SignalStrength', 'PulseIntensity', 'DisplayMode', 'LineWidth', 'GridIntensity', 'Floor',
                 'IdleLevel', 'WavePhase']


def srgb(h):
    def lin(c):
        return c / 12.92 if c <= 0.04045 else ((c + 0.055) / 1.055) ** 2.4
    return unreal.LinearColor(*[lin(int(h[i:i + 2], 16) / 255.0) for i in (0, 2, 4)], 1.0)


def ensure(path, cls, factory):
    if E.does_asset_exist(path):
        return unreal.load_asset(path), False
    d, n = path.rsplit('/', 1)
    return TOOLS.create_asset(n, d, cls, factory), True


def import_mesh():
    t = unreal.AssetImportTask()
    t.set_editor_property('filename', os.path.join(ROOT, 'FBX', MESH + '.fbx'))
    t.set_editor_property('destination_path', ART)
    t.set_editor_property('destination_name', MESH)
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
    sd.set_editor_property('auto_generate_collision', False)     # 手に持つ見た目専用。当たりは Actor 側で持つ
    sd.set_editor_property('generate_lightmap_u_vs', False)      # 動く小物なので静的ライトを焼かない
    sd.set_editor_property('normal_import_method', unreal.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS)
    t.set_editor_property('options', ui)
    TOOLS.import_asset_tasks([t])
    sm = unreal.load_asset(ART + '/' + MESH)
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


def build_signal_master():
    """不透明・Default Lit。Emissive = EmissiveColor × EmissiveIntensity × Custom(波形/一様)。"""
    m, new = ensure(ART + '/' + MASTER, unreal.Material, unreal.MaterialFactoryNew())
    if not new:
        return m, False
    base = p_vec(m, 'BaseColor', srgb('0D2A33'), -400, -300)
    rough = p_scalar(m, 'Roughness', 0.3, -400, -150)
    ecol = p_vec(m, 'EmissiveColor', srgb('33E6F2'), -400, 0)
    eint = p_scalar(m, 'EmissiveIntensity', 3.0, -400, 200)
    custom = MEL.create_material_expression(m, unreal.MaterialExpressionCustom, -400, 400)
    custom.set_editor_property('code', SIGNAL_HLSL)
    custom.set_editor_property('description', 'RadarSignal')
    custom.set_editor_property('output_type', unreal.CustomMaterialOutputType.CMOT_FLOAT1)
    ins = []
    for n in SIGNAL_INPUTS:
        ci = unreal.CustomInput()
        ci.set_editor_property('input_name', n)
        ins.append(ci)
    custom.set_editor_property('inputs', ins)
    defaults = {'SignalStrength': 0.6, 'PulseIntensity': 0.0, 'DisplayMode': 0.0, 'LineWidth': 0.06,
                'GridIntensity': 0.12, 'Floor': 0.04, 'IdleLevel': 0.35, 'WavePhase': 0.0}
    uv = MEL.create_material_expression(m, unreal.MaterialExpressionTextureCoordinate, -900, 300)
    MEL.connect_material_expressions(uv, '', custom, 'UV')
    for i, n in enumerate(SIGNAL_INPUTS[1:]):
        p = p_scalar(m, n, defaults[n], -900, 400 + 100 * i)
        MEL.connect_material_expressions(p, '', custom, n)
    k = MEL.create_material_expression(m, unreal.MaterialExpressionMultiply, -150, 150)
    MEL.connect_material_expressions(ecol, '', k, 'A')
    MEL.connect_material_expressions(eint, '', k, 'B')
    em = MEL.create_material_expression(m, unreal.MaterialExpressionMultiply, 50, 250)
    MEL.connect_material_expressions(k, '', em, 'A')
    MEL.connect_material_expressions(custom, '', em, 'B')
    MEL.connect_material_property(base, '', unreal.MaterialProperty.MP_BASE_COLOR)
    MEL.connect_material_property(rough, '', unreal.MaterialProperty.MP_ROUGHNESS)
    MEL.connect_material_property(em, '', unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    MEL.recompile_material(m)
    assert E.save_loaded_asset(m, False), 'save ' + MASTER
    return m, True


# 色は Blender 側（build_boar_radar.py の HEX）と同じ sRGB。外装は成形樹脂＋塗装で金属感なし。
SOLID = {
    'Body_White': {'vec': {'BaseColor': 'ECE8DF'}, 'scalar': {'Metallic': 0.0, 'Roughness': 0.45, 'SelfIllumination': 0.08, 'EmissiveStrength': 0.0}},
    'Panel_Blue': {'vec': {'BaseColor': '3E5F94'}, 'scalar': {'Metallic': 0.0, 'Roughness': 0.6, 'SelfIllumination': 0.06, 'EmissiveStrength': 0.0}},
    'Accent_Yellow': {'vec': {'BaseColor': 'F2B51D'}, 'scalar': {'Metallic': 0.1, 'Roughness': 0.4, 'SelfIllumination': 0.1, 'EmissiveStrength': 0.0}},
}
SIGNAL = {
    'Glow': {'vec': {'BaseColor': '2FB8C4', 'EmissiveColor': '33E6F2'},
             'scalar': {'Roughness': 0.3, 'EmissiveIntensity': 1.6, 'SignalStrength': 0.6, 'PulseIntensity': 0.0,
                        'DisplayMode': 0.0, 'IdleLevel': 0.35}},
    'Screen': {'vec': {'BaseColor': '0D2A33', 'EmissiveColor': '33E6F2'},
               'scalar': {'Roughness': 0.15, 'EmissiveIntensity': 4.0, 'SignalStrength': 0.6, 'PulseIntensity': 0.0,
                          'DisplayMode': 1.0, 'IdleLevel': 0.35, 'LineWidth': 0.06, 'GridIntensity': 0.12,
                          'Floor': 0.04, 'WavePhase': 0.0}},
}
MI_NAME = {'Body_White': 'MI_BoarRadar_White', 'Panel_Blue': 'MI_BoarRadar_Blue', 'Accent_Yellow': 'MI_BoarRadar_Yellow',
           'Glow': 'MI_BoarRadar_Glow', 'Screen': 'MI_BoarRadar_Screen'}


def build_instances(solid_master, signal_master):
    out = {}
    for slot, p in list(SOLID.items()) + list(SIGNAL.items()):
        mi, _ = ensure(ART + '/' + MI_NAME[slot], unreal.MaterialInstanceConstant,
                       unreal.MaterialInstanceConstantFactoryNew())
        mi.set_editor_property('parent', solid_master if slot in SOLID else signal_master)
        for k, v in p['vec'].items():
            MEL.set_material_instance_vector_parameter_value(mi, k, srgb(v))
        for k, v in p['scalar'].items():
            MEL.set_material_instance_scalar_parameter_value(mi, k, v)
        MEL.update_material_instance(mi)
        assert E.save_loaded_asset(mi, False), 'save ' + MI_NAME[slot]
        out[slot] = mi
    return out


def assign_slots(sm, mis):
    slots = []
    for i, s in enumerate(sm.get_editor_property('static_materials')):
        name = str(s.get_editor_property('material_slot_name'))
        assert name in mis, 'unexpected slot ' + name
        sm.set_material(i, mis[name])
        slots.append(name)
    nan = sm.get_editor_property('nanite_settings')
    if nan.get_editor_property('enabled'):
        nan.set_editor_property('enabled', False)
        sm.set_editor_property('nanite_settings', nan)
    body = sm.get_editor_property('body_setup')
    agg = body.get_editor_property('agg_geom') if body else None
    b = sm.get_bounding_box()
    info = {'slots': slots, 'materials': [sm.get_material(i).get_name() for i in range(len(slots))],
            'tris': sm.get_num_triangles(0), 'verts': sm.get_num_vertices(0), 'lods': sm.get_num_lods(),
            # commandlet には描画データが無く get_num_uv_channels は 0 を返すので MeshDescription から読む
            'uv0_sample': list(sm.get_static_mesh_description(0).get_vertex_instance_uv(unreal.VertexInstanceID(0), 0).to_tuple()),
            'nanite': sm.get_editor_property('nanite_settings').get_editor_property('enabled'),
            'bounds_cm': [[round(b.min.x, 1), round(b.min.y, 1), round(b.min.z, 1)],
                          [round(b.max.x, 1), round(b.max.y, 1), round(b.max.z, 1)]],
            'simple_collision': {k: len(agg.get_editor_property(k)) if agg else 0
                                 for k in ('box_elems', 'sphere_elems', 'convex_elems')}}
    info['saved'] = E.save_loaded_asset(sm, False)
    return info


def main():
    try:
        sm = import_mesh()
        solid = unreal.load_asset(SOLID_MASTER)
        assert solid, 'missing ' + SOLID_MASTER
        signal, created = build_signal_master()
        rep['signal_master_created'] = created
        mis = build_instances(solid, signal)
        rep['instances'] = {k: v.get_path_name() for k, v in mis.items()}
        rep['mesh'] = assign_slots(sm, mis)
        rep['ok'] = True
    except Exception:
        rep['ok'] = False
        rep['error'] = traceback.format_exc()
        unreal.log_error(rep['error'])
    os.makedirs(os.path.join(ROOT, 'Logs'), exist_ok=True)
    with open(os.path.join(ROOT, 'Logs', 'ue_setup_boar_radar.json'), 'w') as f:
        json.dump(rep, f, indent=1)
    unreal.log_warning('[BoarRadar] COMPLETE ' + json.dumps(rep))


main()
