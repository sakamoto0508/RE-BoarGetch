"""Import the wall kit and place it in L_Lobby_Redesign (headless; run with the editor closed). Re-runnable.
Meshes -> /Game/Lobby/Meshes/SM_HubWall_{North,South,East,West}; two extra MIs in /Game/Lobby/Materials/HubGate.
Actors HubWall_<Side> at the origin, folder Lobby_Visual/HubWalls, no collision. L_Lobby is not touched.
Writes Logs/ue_apply_walls.json."""
import os, json, traceback, unreal

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
LEVEL = '/Game/Level/L_Lobby_Redesign'
MESH_DIR, MAT_DIR = '/Game/Lobby/Meshes', '/Game/Lobby/Materials/HubGate'
SIDES = ['North', 'South', 'East', 'West']
eal, mel = unreal.EditorAssetLibrary, unreal.MaterialEditingLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()
rep = {}


def mi(name, parent, vectors=None, scalars=None):
    path = MAT_DIR + '/' + name
    m = unreal.load_asset(path) if eal.does_asset_exist(path) else tools.create_asset(
        name, MAT_DIR, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    m.set_editor_property('parent', unreal.load_asset(parent))
    for k, v in (vectors or {}).items():
        mel.set_material_instance_vector_parameter_value(m, k, unreal.LinearColor(*v, 1.0))
    for k, v in (scalars or {}).items():
        mel.set_material_instance_scalar_parameter_value(m, k, v)
    mel.update_material_instance(m)
    eal.save_loaded_asset(m)
    return m


try:
    FLAT = '/Game/InportAssets/LevelPrototyping/Materials/M_FlatCol'
    mats = {'White': unreal.load_asset(MAT_DIR + '/MI_HubGate_White'),
            'Navy': unreal.load_asset(MAT_DIR + '/MI_HubGate_Navy'),
            'Yellow': unreal.load_asset(MAT_DIR + '/MI_HubGate_Yellow'),
            'NeonBlue': unreal.load_asset(MAT_DIR + '/MI_HubGate_NeonBlue'),
            'PanelWhite': mi('MI_HubGate_PanelWhite', FLAT, {'Base Color': (0.70, 0.76, 0.84)}, {'Roughness': 0.65}),
            'Screen': mi('MI_HubGate_Screen', MAT_DIR + '/M_HubGate_Neon', {'NeonColor': (0.01, 0.07, 0.30)}, {'Intensity': 1.2})}
    for side in SIDES:
        name = 'SM_HubWall_' + side
        t = unreal.AssetImportTask()
        t.set_editor_property('filename', os.path.join(ROOT, 'FBX', name + '.fbx'))
        t.set_editor_property('destination_path', MESH_DIR)
        t.set_editor_property('replace_existing', True)
        t.set_editor_property('automated', True)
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
        slots = []
        for i, s in enumerate(sm.get_editor_property('static_materials')):
            key = str(s.get_editor_property('material_slot_name'))
            if key in mats:
                sm.set_material(i, mats[key])
            slots.append([key, key in mats])
        sm.get_editor_property('body_setup').set_editor_property('collision_trace_flag', unreal.CollisionTraceFlag.CTF_USE_SIMPLE_AS_COMPLEX)
        eal.save_loaded_asset(sm)
        rep[name] = {'slots': slots, 'tris': sm.get_num_triangles(0)}

    unreal.EditorLoadingAndSavingUtils.load_map(LEVEL)
    w = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    assert w.get_path_name().startswith(LEVEL + '.'), w.get_path_name()
    ea = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    have = {a.get_actor_label(): a for a in ea.get_all_level_actors()}
    for side in SIDES:
        label = 'HubWall_' + side
        a = have.get(label) or ea.spawn_actor_from_class(unreal.StaticMeshActor, unreal.Vector(0, 0, 0), unreal.Rotator(roll=0, pitch=0, yaw=0))
        a.set_actor_label(label)
        a.set_actor_location(unreal.Vector(0, 0, 0), False, False)
        a.set_folder_path('Lobby_Visual/HubWalls')
        c = a.static_mesh_component
        c.set_static_mesh(unreal.load_asset(MESH_DIR + '/SM_HubWall_' + side))
        c.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
        c.set_editor_property('can_ever_affect_navigation', False)
    assert unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).save_current_level()
    rep['ok'] = True
except Exception:
    rep['error'] = traceback.format_exc()
open(os.path.join(ROOT, 'Logs', 'ue_apply_walls.json'), 'w').write(json.dumps(rep, indent=1))
unreal.log_warning('[HubGate] walls apply COMPLETE')
