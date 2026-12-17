"""UE側のミニバッテリーセルAssetを作成・設定します（headless commandlet、再実行可）。

  MSYS_NO_PATHCONV=1 bash Tools/Verification/run_ue_py.sh "$PWD/SourceArt/RecoveryBattery/Scripts/ue_setup_recovery_battery.py"

- SM_RecoveryBatteryCell を FBX から Import（Collision なし。取得判定は BP の Trigger で持つ想定）
- M_RecoveryBatteryCell（なければ作成）と MI を作成し、Slot（Body / Navy / Accent / Glow）へ設定
- 発光色の案 MI_RecoveryBatteryCell_Glow_Green / _Glow_Cyan も作る（Slot には通常版 _Glow を設定）
Log: SourceArt/RecoveryBattery/Logs/ue_setup_recovery_battery.json

M_RecoveryBatteryCell を作り直すときは .uasset を先にディスクから消すこと（delete_all_material_expressions は commandlet で落ちる）。
"""
import os, json, traceback, unreal

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
ART = '/Game/REBoarGetch/Art/Meshes/RecoveryBattery'
MESH = 'SM_RecoveryBatteryCell'
MASTER = 'M_RecoveryBatteryCell'
E, MEL = unreal.EditorAssetLibrary, unreal.MaterialEditingLibrary
TOOLS = unreal.AssetToolsHelpers.get_asset_tools()
rep = {}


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
    sd.set_editor_property('auto_generate_collision', False)     # 見た目だけの Mesh。取得判定は Actor 側
    sd.set_editor_property('generate_lightmap_u_vs', False)      # 回転・浮遊する小物なので静的ライトを焼かない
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


def node(m, cls, x, y, a=None, b=None):
    e = MEL.create_material_expression(m, cls, x, y)
    for pin, src in (('A', a), ('B', b)):
        if src is not None:
            MEL.connect_material_expressions(src, '', e, pin)
    return e


def build_master():
    """不透明・Default Lit の単色 Material。Emissive = BaseColor ×（SelfIllumination + EmissiveStrength）。
    Body 等は暗所で沈まない程度の自己照明だけ、Glow だけが EmissiveStrength で光る。"""
    m, new = ensure(ART + '/' + MASTER, unreal.Material, unreal.MaterialFactoryNew())
    if not new:
        return m, False
    base = p_vec(m, 'BaseColor', srgb('F2EEDF'), -900, 0)
    self_illum = p_scalar(m, 'SelfIllumination', 0.08, -900, 250)
    emissive_k = p_scalar(m, 'EmissiveStrength', 0.0, -900, 350)
    k = node(m, unreal.MaterialExpressionAdd, -650, 300, self_illum, emissive_k)
    em = node(m, unreal.MaterialExpressionMultiply, -450, 200, base, k)
    metal = p_scalar(m, 'Metallic', 0.0, -450, 450)
    rough = p_scalar(m, 'Roughness', 0.5, -450, 550)
    MEL.connect_material_property(base, '', unreal.MaterialProperty.MP_BASE_COLOR)
    MEL.connect_material_property(em, '', unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    MEL.connect_material_property(metal, '', unreal.MaterialProperty.MP_METALLIC)
    MEL.connect_material_property(rough, '', unreal.MaterialProperty.MP_ROUGHNESS)
    MEL.recompile_material(m)
    assert E.save_loaded_asset(m, False), 'save ' + MASTER
    return m, True


# 色は Blender 側（build_recovery_battery.py の HEX / VARIANTS）と同じ sRGB。
# 金属感は弱め（成形樹脂＋塗装）。発光は窓が白飛びしない程度に留める（強いと3案の色差が消える）。
def glow(hexcol):
    return {'vec': {'BaseColor': hexcol}, 'scalar': {'Metallic': 0.0, 'Roughness': 0.35, 'SelfIllumination': 0.0, 'EmissiveStrength': 2.0}}


INSTANCES = {
    'Body': {'vec': {'BaseColor': 'F2EEDF'}, 'scalar': {'Metallic': 0.0, 'Roughness': 0.5, 'SelfIllumination': 0.08, 'EmissiveStrength': 0.0}},
    'Accent': {'vec': {'BaseColor': 'FFB938'}, 'scalar': {'Metallic': 0.15, 'Roughness': 0.4, 'SelfIllumination': 0.1, 'EmissiveStrength': 0.0}},
    'Navy': {'vec': {'BaseColor': '0B2A56'}, 'scalar': {'Metallic': 0.0, 'Roughness': 0.6, 'SelfIllumination': 0.05, 'EmissiveStrength': 0.0}},
    'Glow': glow('33F0A8'),
    'Glow_Green': glow('70FF5C'),
    'Glow_Cyan': glow('3DDCFF'),
}


def build_instances(master):
    out = {}
    for name, p in INSTANCES.items():
        mi, _ = ensure(ART + '/MI_RecoveryBatteryCell_' + name, unreal.MaterialInstanceConstant,
                       unreal.MaterialInstanceConstantFactoryNew())
        mi.set_editor_property('parent', master)
        for k, v in p['vec'].items():
            MEL.set_material_instance_vector_parameter_value(mi, k, srgb(v))
        for k, v in p['scalar'].items():
            MEL.set_material_instance_scalar_parameter_value(mi, k, v)
        MEL.update_material_instance(mi)
        assert E.save_loaded_asset(mi, False), 'save ' + name
        out[name] = mi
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
    info = {'slots': slots, 'materials': [sm.get_material(i).get_name() for i in range(len(slots))],
            'tris': sm.get_num_triangles(0), 'verts': sm.get_num_vertices(0),
            'bounds_cm': [[round(b.min.x, 1), round(b.min.y, 1), round(b.min.z, 1)],
                          [round(b.max.x, 1), round(b.max.y, 1), round(b.max.z, 1)]],
            'simple_collision': {k: len(agg.get_editor_property(k)) if agg else 0
                                 for k in ('box_elems', 'sphere_elems', 'convex_elems')}}
    info['saved'] = E.save_loaded_asset(sm, False)
    return info


def main():
    try:
        sm = import_mesh()
        master, created = build_master()
        rep['master_created'] = created
        mis = build_instances(master)
        rep['instances'] = sorted(mis)
        rep['mesh'] = assign_slots(sm, mis)
        rep['ok'] = True
    except Exception:
        rep['ok'] = False
        rep['error'] = traceback.format_exc()
        unreal.log_error(rep['error'])
    os.makedirs(os.path.join(ROOT, 'Logs'), exist_ok=True)
    with open(os.path.join(ROOT, 'Logs', 'ue_setup_recovery_battery.json'), 'w') as f:
        json.dump(rep, f, indent=1)
    unreal.log_warning('[RecoveryBattery] COMPLETE ' + json.dumps(rep))


main()
