"""Import the Boar Radar test hall art meshes (build_radartest.py) into /Game/REBoarGetch/Levels/Test/RadarTest/Meshes
(headless; run with the editor closed). No collision is generated: the level's blockout boxes keep the collision.
Material slots map onto the Hub / Gadget Lab instances so the hall matches the rest of the facility.
Writes ../Logs/ue_import_art.json."""
import json, os, traceback, unreal

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
MESH_DIR = '/Game/REBoarGetch/Levels/Test/RadarTest/Meshes'
MAT_DIR = '/Game/REBoarGetch/Levels/Lobby/Materials/HubGate'
NAMES = ['SM_RadarTest_Room', 'SM_RadarTest_Ceiling', 'SM_RadarTest_Covers', 'SM_RadarTest_FloorTrim']
eal = unreal.EditorAssetLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()
rep = {}


def import_mesh(name, mats):
    t = unreal.AssetImportTask()
    t.set_editor_property('filename', os.path.join(ROOT, 'FBX', name + '.fbx'))
    t.set_editor_property('destination_path', MESH_DIR)
    t.set_editor_property('replace_existing', True)
    t.set_editor_property('automated', True)
    t.set_editor_property('save', False)
    ui = unreal.FbxImportUI()
    ui.set_editor_property('import_mesh', True)
    ui.set_editor_property('import_materials', False)
    ui.set_editor_property('import_textures', False)
    sd = ui.get_editor_property('static_mesh_import_data')
    sd.set_editor_property('combine_meshes', True)
    sd.set_editor_property('auto_generate_collision', False)
    t.set_editor_property('options', ui)
    tools.import_asset_tasks([t])
    sm = unreal.load_asset(MESH_DIR + '/' + name)
    missing = []
    for i, s in enumerate(sm.get_editor_property('static_materials')):
        key = str(s.get_editor_property('material_slot_name'))
        if key in mats:
            sm.set_material(i, mats[key])
        else:
            missing.append(key)
    body = sm.get_editor_property('body_setup')
    if body:
        body.set_editor_property('collision_trace_flag', unreal.CollisionTraceFlag.CTF_USE_SIMPLE_AS_COMPLEX)
    eal.save_loaded_asset(sm)
    b = sm.get_bounding_box()
    return {'tris': sm.get_num_triangles(0), 'missing_slots': missing,
            'bounds': [round(v) for v in (b.min.x, b.max.x, b.min.y, b.max.y, b.min.z, b.max.z)]}


try:
    mats = {k: unreal.load_asset(MAT_DIR + '/MI_HubGate_' + k) for k in ['White', 'Navy', 'Yellow', 'NeonBlue', 'PanelWhite', 'BluePanel', 'Cyan']}
    mats.update({'CeilLight': unreal.load_asset(MAT_DIR + '/MI_GadCeil_Light'), 'Glass': unreal.load_asset(MAT_DIR + '/M_HubGate_Glass'),
                 'ScreenUI': unreal.load_asset(MAT_DIR + '/MI_HubGate_Screen'),
                 'Floor': unreal.load_asset('/Game/REBoarGetch/Levels/Lobby/Materials/HubFloor/MI_HubFloor_Tile')})
    rep['mats_missing'] = [k for k, v in mats.items() if v is None]
    for n in NAMES:
        rep[n] = import_mesh(n, mats)
except Exception:
    rep['error'] = traceback.format_exc()
os.makedirs(os.path.join(ROOT, 'Logs'), exist_ok=True)
open(os.path.join(ROOT, 'Logs', 'ue_import_art.json'), 'w').write(json.dumps(rep, indent=1))
