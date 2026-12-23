"""Ceiling pass on L_Lobby_Redesign (headless; run with the editor closed). Re-runnable. L_Lobby is never opened.
1. MI_HubCeil_Light (child of M_HubGate_Neon, cool white) for the luminous ceiling panels and the pendant diffusers.
2. Import FBX/SM_HubCeiling and SM_HubArch_Shell -> /Game/REBoarGetch/Levels/Lobby/Meshes/HubCeiling (no collision) and reimport the
   rebuilt pendant SM_HubProp_CeilingLight -> /Game/REBoarGetch/Levels/Lobby/Meshes.
3. The combined original architecture actors that carry the ceiling (Architecture_CeilingDiffuser / _Ivory / _Navy /
   _Cyan / _SoftWhite / _Yellow) only lose their visuals here; their collision is kept and the assets are untouched.
   Architecture_Ice (clerestory windows) stays as it is. SM_HubArch_Shell rebuilds the wall pieces those meshes shared.
4. Place HubCeiling and HubArch_Shell at the origin (folder Lobby_Visual/HubCeiling) and hang the four
   HubProp_CeilingLight pendants from the ceiling (z 1600), right above their rect lights (z 1490).
Lights are not changed. Writes Logs/ue_apply_ceiling.json."""
import os, json, traceback, unreal

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
LEVEL = '/Game/REBoarGetch/Levels/Lobby/L_Lobby_Redesign'
CEIL_DIR, PROP_DIR, MAT_DIR = '/Game/REBoarGetch/Levels/Lobby/Meshes/HubCeiling', '/Game/REBoarGetch/Levels/Lobby/Meshes', '/Game/REBoarGetch/Levels/Lobby/Materials/HubGate'
HIDE_VISUAL = ['Architecture_CeilingDiffuser', 'Architecture_Ivory', 'Architecture_Navy', 'Architecture_Cyan',
               'Architecture_SoftWhite', 'Architecture_Yellow']
PENDANT_Z = 1600.0
eal = unreal.EditorAssetLibrary
mel = unreal.MaterialEditingLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()
rep = {}


def make_light_mi():
    path = MAT_DIR + '/MI_HubCeil_Light'
    m = unreal.load_asset(path) if eal.does_asset_exist(path) else tools.create_asset(
        'MI_HubCeil_Light', MAT_DIR, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    m.set_editor_property('parent', unreal.load_asset(MAT_DIR + '/M_HubGate_Neon'))
    mel.set_material_instance_vector_parameter_value(m, 'NeonColor', unreal.LinearColor(0.96, 0.98, 1.0, 1.0))
    mel.set_material_instance_scalar_parameter_value(m, 'Intensity', 9.0)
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


def place(ea, have, label, mesh):
    a = have.get(label) or ea.spawn_actor_from_class(unreal.StaticMeshActor, unreal.Vector(0, 0, 0), unreal.Rotator(roll=0, pitch=0, yaw=0))
    a.set_actor_label(label)
    a.set_folder_path('Lobby_Visual/HubCeiling')
    a.set_actor_location(unreal.Vector(0, 0, 0), False, False)
    a.set_actor_rotation(unreal.Rotator(roll=0, pitch=0, yaw=0), False)
    c = a.static_mesh_component
    c.set_static_mesh(mesh)
    c.set_collision_profile_name('NoCollision')
    c.set_editor_property('can_ever_affect_navigation', False)
    return str(c.get_collision_enabled())


try:
    mats = {k: unreal.load_asset(MAT_DIR + '/MI_HubGate_' + k) for k in ['White', 'Navy', 'Yellow', 'NeonBlue', 'PanelWhite']}
    mats['CeilLight'] = make_light_mi()
    mats['HubWhite'] = unreal.load_asset(MAT_DIR + '/MI_Hub_White')
    mats['HubBlue'] = unreal.load_asset(MAT_DIR + '/MI_Hub_Blue')
    rep['imports'] = {n: import_mesh(n, CEIL_DIR, mats) for n in ['SM_HubCeiling', 'SM_HubArch_Shell']}
    rep['imports']['SM_HubProp_CeilingLight'] = import_mesh('SM_HubProp_CeilingLight', PROP_DIR, mats)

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
    rep['placed'] = {lab: place(ea, have, lab, unreal.load_asset(CEIL_DIR + '/' + m))
                     for lab, m in (('HubCeiling', 'SM_HubCeiling'), ('HubArch_Shell', 'SM_HubArch_Shell'))}
    rep['pendants'] = []
    for lab in [l for l in have if l.startswith('HubProp_CeilingLight_')]:
        l = have[lab].get_actor_location()
        have[lab].set_actor_location(unreal.Vector(l.x, l.y, PENDANT_Z), False, False)
        rep['pendants'].append([lab, round(l.x), round(l.y), PENDANT_Z])
    assert unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).save_current_level()
    rep['ok'] = True
except Exception:
    rep['error'] = traceback.format_exc()
open(os.path.join(ROOT, 'Logs', 'ue_apply_ceiling.json'), 'w').write(json.dumps(rep, indent=1, default=str))
unreal.log_warning('[HubCeiling] ceiling apply COMPLETE')
