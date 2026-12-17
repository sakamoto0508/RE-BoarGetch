"""Upper wall band pass on L_Lobby_Redesign (headless; run with the editor closed). Re-runnable. L_Lobby is never opened.
1. MI_HubWall_Frost (child of M_HubGate_Neon, soft pale blue) for the frosted clerestory panes.
2. Import FBX/SM_HubWall_Upper -> /Game/REBoarGetch/Levels/Lobby/Meshes (no collision) and reimport the rebuilt SM_HubArch_Shell (its blue
   clerestory stripes are gone) -> /Game/REBoarGetch/Levels/Lobby/Meshes/HubCeiling.
3. Architecture_Ice (the flat pale blue clerestory boxes) only loses its visual; the asset is untouched.
4. Place HubWall_Upper at the origin (folder Lobby_Visual/HubWalls).
Lights and collision are not changed. Writes Logs/ue_apply_upper.json."""
import os, json, traceback, unreal

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
LEVEL = '/Game/REBoarGetch/Levels/Lobby/L_Lobby_Redesign'
MESH_DIR, CEIL_DIR, MAT_DIR = '/Game/REBoarGetch/Levels/Lobby/Meshes', '/Game/REBoarGetch/Levels/Lobby/Meshes/HubCeiling', '/Game/REBoarGetch/Levels/Lobby/Materials/HubGate'
HIDE_VISUAL = ['Architecture_Ice']
FROST = {'NeonColor': (0.70, 0.85, 1.0), 'Intensity': 10.0}
eal = unreal.EditorAssetLibrary
mel = unreal.MaterialEditingLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()
rep = {}


def make_frost_mi():
    path = MAT_DIR + '/MI_HubWall_Frost'
    m = unreal.load_asset(path) if eal.does_asset_exist(path) else tools.create_asset(
        'MI_HubWall_Frost', MAT_DIR, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    m.set_editor_property('parent', unreal.load_asset(MAT_DIR + '/M_HubGate_Neon'))
    mel.set_material_instance_vector_parameter_value(m, 'NeonColor', unreal.LinearColor(*FROST['NeonColor'], 1.0))
    mel.set_material_instance_scalar_parameter_value(m, 'Intensity', FROST['Intensity'])
    mel.update_material_instance(m)
    eal.save_loaded_asset(m)
    return m


def import_mesh(name, dest, mats):
    t = unreal.AssetImportTask()
    t.set_editor_property('filename', os.path.join(ROOT, 'FBX', name + '.fbx'))
    t.set_editor_property('destination_path', dest)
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
    sm = unreal.load_asset(dest + '/' + name)
    missing = []
    for i, s in enumerate(sm.get_editor_property('static_materials')):
        key = str(s.get_editor_property('material_slot_name'))
        if key in mats:
            sm.set_material(i, mats[key])
        else:
            missing.append(key)
    eal.save_loaded_asset(sm)
    return {'tris': sm.get_num_triangles(0), 'missing_slots': missing}


try:
    mats = {k: unreal.load_asset(MAT_DIR + '/MI_HubGate_' + k) for k in ['White', 'Navy', 'Yellow', 'NeonBlue', 'PanelWhite', 'BluePanel']}
    mats['Frost'] = make_frost_mi()
    mats['HubWhite'] = unreal.load_asset(MAT_DIR + '/MI_Hub_White')
    rep['imports'] = {'SM_HubWall_Upper': import_mesh('SM_HubWall_Upper', MESH_DIR, mats),
                      'SM_HubArch_Shell': import_mesh('SM_HubArch_Shell', CEIL_DIR, mats)}

    unreal.EditorLoadingAndSavingUtils.load_map(LEVEL)
    w = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    assert w.get_path_name().startswith(LEVEL + '.'), w.get_path_name()
    ea = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    have = {a.get_actor_label(): a for a in ea.get_all_level_actors()}

    rep['hidden'] = []
    for lab in HIDE_VISUAL:
        for c in have[lab].get_components_by_class(unreal.StaticMeshComponent):
            c.set_editor_property('visible', False)
            c.set_editor_property('hidden_in_game', True)
            rep['hidden'].append([lab, str(c.get_collision_enabled())])
    a = have.get('HubWall_Upper') or ea.spawn_actor_from_class(unreal.StaticMeshActor, unreal.Vector(0, 0, 0), unreal.Rotator(roll=0, pitch=0, yaw=0))
    a.set_actor_label('HubWall_Upper')
    a.set_folder_path('Lobby_Visual/HubWalls')
    a.set_actor_location(unreal.Vector(0, 0, 0), False, False)
    c = a.static_mesh_component
    c.set_static_mesh(unreal.load_asset(MESH_DIR + '/SM_HubWall_Upper'))
    c.set_collision_profile_name('NoCollision')
    c.set_editor_property('can_ever_affect_navigation', False)
    rep['upper_collision'] = str(c.get_collision_enabled())
    assert unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).save_current_level()
    rep['ok'] = True
except Exception:
    rep['error'] = traceback.format_exc()
open(os.path.join(ROOT, 'Logs', 'ue_apply_upper.json'), 'w').write(json.dumps(rep, indent=1, default=str))
unreal.log_warning('[HubUpper] upper apply COMPLETE')
