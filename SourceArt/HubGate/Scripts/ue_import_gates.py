"""Import the lobby gate series as NEW assets (headless commandlet). Existing gates, BPs and levels are untouched.
Meshes  -> /Game/REBoarGetch/Levels/Lobby/Meshes/HubGates/<SM_HubGate_*>   (from FBX/Gates, UCX collision + SOCKET_ empties)
Slots   -> existing MI_HubGate_White / Navy / Yellow / BluePanel (the lobby walls and props use them) are only
           loaded, never edited; new assets are created once: MI_HubGate_Cyan (child of M_HubGate_Neon, restrained
           intensity) and M_HubGate_Glass (translucent). A rerun re-imports the meshes but keeps the materials.
Writes Logs/ue_import_gates.json."""
import os, json, glob, traceback, unreal

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
FBX_DIR = os.path.join(ROOT, 'FBX', 'Gates')
MESH_DIR, MAT_DIR = '/Game/REBoarGetch/Levels/Lobby/Meshes/HubGates', '/Game/REBoarGetch/Levels/Lobby/Materials/HubGate'
FLAT = '/Game/ThirdParty/LevelPrototyping/Materials/M_FlatCol'
eal, mel = unreal.EditorAssetLibrary, unreal.MaterialEditingLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()
rep = {'materials': {}, 'meshes': {}}
BUILD = json.load(open(os.path.join(ROOT, 'Logs', 'build_lobby_gates.json')))


def create_once(path, cls, factory):
    if eal.does_asset_exist(path):
        return unreal.load_asset(path), False
    d, n = path.rsplit('/', 1)
    return tools.create_asset(n, d, cls, factory), True


def cyan_mi():
    mi, new = create_once(MAT_DIR + '/MI_HubGate_Cyan', unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    if new:
        mi.set_editor_property('parent', unreal.load_asset(MAT_DIR + '/M_HubGate_Neon'))
        mel.set_material_instance_vector_parameter_value(mi, 'NeonColor', unreal.LinearColor(0.05, 0.75, 1.0, 1.0))
        mel.set_material_instance_scalar_parameter_value(mi, 'Intensity', 2.5)
        mel.update_material_instance(mi)
        eal.save_loaded_asset(mi)
    return mi, new


def glass_mat():
    m, new = create_once(MAT_DIR + '/M_HubGate_Glass', unreal.Material, unreal.MaterialFactoryNew())
    if new:
        m.set_editor_property('blend_mode', unreal.BlendMode.BLEND_TRANSLUCENT)
        m.set_editor_property('two_sided', True)
        col = mel.create_material_expression(m, unreal.MaterialExpressionVectorParameter, -500, 0)
        col.set_editor_property('parameter_name', 'GlassTint')
        col.set_editor_property('default_value', unreal.LinearColor(0.55, 0.82, 1.0, 1.0))
        op = mel.create_material_expression(m, unreal.MaterialExpressionScalarParameter, -500, 200)
        op.set_editor_property('parameter_name', 'Opacity')
        op.set_editor_property('default_value', 0.22)
        rough = mel.create_material_expression(m, unreal.MaterialExpressionConstant, -500, 320)
        rough.set_editor_property('r', 0.15)
        mel.connect_material_property(col, '', unreal.MaterialProperty.MP_BASE_COLOR)
        mel.connect_material_property(op, '', unreal.MaterialProperty.MP_OPACITY)
        mel.connect_material_property(rough, '', unreal.MaterialProperty.MP_ROUGHNESS)
        mel.recompile_material(m)
        eal.save_loaded_asset(m)
    return m, new


try:
    mats = {}
    for slot, path in (('White', MAT_DIR + '/MI_HubGate_White'), ('Navy', MAT_DIR + '/MI_HubGate_Navy'),
                       ('Yellow', MAT_DIR + '/MI_HubGate_Yellow'),
                       ('Blue', MAT_DIR + '/MI_HubGate_BluePanel')):
        mats[slot] = unreal.load_asset(path)
        rep['materials'][slot] = [path, 'reused']
    for slot, fn in (('Cyan', cyan_mi), ('Glass', glass_mat)):
        m, new = fn()
        mats[slot] = m
        rep['materials'][slot] = [m.get_path_name(), 'created' if new else 'existing']
    assert all(mats.values()), mats
    for fbx in sorted(glob.glob(os.path.join(FBX_DIR, 'SM_HubGate_*.fbx'))):
        name = os.path.splitext(os.path.basename(fbx))[0]
        task = unreal.AssetImportTask()
        task.set_editor_property('filename', fbx)
        task.set_editor_property('destination_path', MESH_DIR)
        task.set_editor_property('destination_name', name)
        task.set_editor_property('replace_existing', True)
        task.set_editor_property('automated', True)
        task.set_editor_property('save', False)
        ui = unreal.FbxImportUI()
        ui.set_editor_property('import_mesh', True)
        ui.set_editor_property('import_materials', False)
        ui.set_editor_property('import_textures', False)
        ui.set_editor_property('import_as_skeletal', False)
        sd = ui.get_editor_property('static_mesh_import_data')
        sd.set_editor_property('combine_meshes', True)
        # Interchange maps this flag to "import collision": on for the gate bodies so their UCX hulls come in,
        # off for the moving parts (no collision wanted on rings / arms / emblems)
        has_ucx = BUILD.get('meshes', {}).get(name, {}).get('ucx', 0) > 0
        sd.set_editor_property('auto_generate_collision', has_ucx)
        sd.set_editor_property('generate_lightmap_u_vs', True)
        sd.set_editor_property('normal_import_method', unreal.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS)
        task.set_editor_property('options', ui)
        tools.import_asset_tasks([task])
        sm = unreal.load_asset(MESH_DIR + '/' + name)
        assert sm, 'import failed: ' + name
        info = {'slots': []}
        for i, s in enumerate(sm.get_editor_property('static_materials')):
            key = str(s.get_editor_property('material_slot_name'))
            if key in mats:
                sm.set_material(i, mats[key])
            info['slots'].append([key, key in mats])
        b = sm.get_bounding_box()
        info['bounds'] = [[round(b.min.x, 1), round(b.min.y, 1), round(b.min.z, 1)], [round(b.max.x, 1), round(b.max.y, 1), round(b.max.z, 1)]]
        info['tris'] = sm.get_num_triangles(0)
        expected = BUILD.get('meshes', {}).get(name, {}).get('sockets', [])
        info['sockets'] = {n: bool(sm.find_socket(n)) for n in expected}
        body = sm.get_editor_property('body_setup')
        agg = body.get_editor_property('agg_geom') if body else None
        info['simple_collision'] = {'convex': len(agg.get_editor_property('convex_elems')) if agg else 0,
                                    'box': len(agg.get_editor_property('box_elems')) if agg else 0}
        info['saved'] = eal.save_loaded_asset(sm, False)
        rep['meshes'][name] = info
    rep['ok'] = True
except Exception:
    rep['error'] = traceback.format_exc()
os.makedirs(os.path.join(ROOT, 'Logs'), exist_ok=True)
open(os.path.join(ROOT, 'Logs', 'ue_import_gates.json'), 'w').write(json.dumps(rep, indent=1))
unreal.log_warning('[HubGates] import COMPLETE')
