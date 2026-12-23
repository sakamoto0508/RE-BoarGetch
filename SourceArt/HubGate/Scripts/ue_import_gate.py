"""Import the hub gate FBX and its materials (headless commandlet; creates/updates new assets only).
Meshes -> /Game/REBoarGetch/Levels/Lobby/Meshes/SM_HubGate_Stage and SM_HubFloorEmblem, materials -> /Game/REBoarGetch/Levels/Lobby/Materials/HubGate.
White / Navy / Yellow are M_FlatCol instances (same master as the Stage01 redesign props);
NeonBlue is a small unlit emissive material whose colour and strength are instance parameters.
Writes Logs/ue_import_gate.json."""
import os, json, traceback, unreal

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
MESHES = ['SM_HubGate_Stage', 'SM_HubFloorEmblem']
MESH_DIR, MAT_DIR = '/Game/REBoarGetch/Levels/Lobby/Meshes', '/Game/REBoarGetch/Levels/Lobby/Materials/HubGate'
FLAT = '/Game/ThirdParty/LevelPrototyping/Materials/M_FlatCol'
eal, mel = unreal.EditorAssetLibrary, unreal.MaterialEditingLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()
report = {}


def asset(path, cls, factory):
    if eal.does_asset_exist(path):
        return unreal.load_asset(path)
    d, n = path.rsplit('/', 1)
    return tools.create_asset(n, d, cls, factory)


def flat_mi(name, color, rough):
    mi = asset(MAT_DIR + '/' + name, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    mi.set_editor_property('parent', unreal.load_asset(FLAT))
    mel.set_material_instance_vector_parameter_value(mi, 'Base Color', unreal.LinearColor(*color, 1.0))
    mel.set_material_instance_scalar_parameter_value(mi, 'Roughness', rough)
    mel.update_material_instance(mi)
    eal.save_loaded_asset(mi)
    return mi


def neon_master():
    path = MAT_DIR + '/M_HubGate_Neon'
    m = asset(path, unreal.Material, unreal.MaterialFactoryNew())
    mel.delete_all_material_expressions(m)
    m.set_editor_property('shading_model', unreal.MaterialShadingModel.MSM_UNLIT)
    col = mel.create_material_expression(m, unreal.MaterialExpressionVectorParameter, -500, 0)
    col.set_editor_property('parameter_name', 'NeonColor')
    col.set_editor_property('default_value', unreal.LinearColor(0.08, 0.45, 1.0, 1.0))
    k = mel.create_material_expression(m, unreal.MaterialExpressionScalarParameter, -500, 200)
    k.set_editor_property('parameter_name', 'Intensity')
    k.set_editor_property('default_value', 4.0)
    mul = mel.create_material_expression(m, unreal.MaterialExpressionMultiply, -250, 100)
    mel.connect_material_expressions(col, '', mul, 'A')
    mel.connect_material_expressions(k, '', mul, 'B')
    mel.connect_material_property(mul, '', unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    mel.recompile_material(m)
    eal.save_loaded_asset(m)
    mi = asset(MAT_DIR + '/MI_HubGate_NeonBlue', unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    mi.set_editor_property('parent', m)
    mel.update_material_instance(mi)
    eal.save_loaded_asset(mi)
    return mi


try:
    flat = unreal.load_asset(FLAT)
    report['flat_params'] = {'vector': [str(n) for n in mel.get_vector_parameter_names(flat)],
                             'scalar': [str(n) for n in mel.get_scalar_parameter_names(flat)]}
    mats = {'White': flat_mi('MI_HubGate_White', (0.86, 0.89, 0.93), 0.6),
            'Navy': flat_mi('MI_HubGate_Navy', (0.02, 0.05, 0.20), 0.55),
            'Yellow': flat_mi('MI_HubGate_Yellow', (0.95, 0.62, 0.03), 0.5),
            'NeonBlue': neon_master()}
    for name in MESHES:
        task = unreal.AssetImportTask()
        task.set_editor_property('filename', os.path.join(ROOT, 'FBX', name + '.fbx'))
        task.set_editor_property('destination_path', MESH_DIR)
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
        sd.set_editor_property('auto_generate_collision', False)
        sd.set_editor_property('generate_lightmap_u_vs', True)
        task.set_editor_property('options', ui)
        tools.import_asset_tasks([task])
        sm = unreal.load_asset(MESH_DIR + '/' + name)
        slots = sm.get_editor_property('static_materials')
        report[name] = {'slots': []}
        for i, s in enumerate(slots):
            key = str(s.get_editor_property('material_slot_name'))
            if key in mats:
                sm.set_material(i, mats[key])
            report[name]['slots'].append([key, key in mats])
        body = sm.get_editor_property('body_setup')
        body.set_editor_property('collision_trace_flag', unreal.CollisionTraceFlag.CTF_USE_SIMPLE_AS_COMPLEX)
        b = sm.get_bounding_box()
        report[name]['bounds'] = [[round(b.min.x), round(b.min.y), round(b.min.z)], [round(b.max.x), round(b.max.y), round(b.max.z)]]
        report[name]['tris'] = sm.get_num_triangles(0)
        eal.save_loaded_asset(sm)
    report['ok'] = True
except Exception:
    report['error'] = traceback.format_exc()
os.makedirs(os.path.join(ROOT, 'Logs'), exist_ok=True)
open(os.path.join(ROOT, 'Logs', 'ue_import_gate.json'), 'w').write(json.dumps(report, indent=1))
unreal.log_warning('[HubGate] import COMPLETE')
