"""Archive art pass, step 4: ramp, terrace and grand pedestal on L_Archive_Redesign_ArtPass (headless; run with the
editor closed). Re-runnable. L_Archive_Redesign is never opened.
1. Import FBX/SM_ArchPlatforms (build_archive_platforms.py) -> /Game/REBoarGetch/Levels/Lobby/Meshes/HubArchive (no collision).
2. The blockout primitives it replaces (Ramp_*, Terrace_*, Pedestal_Grand_*) only lose their visuals: their collision
   stays exactly as it was, so where the player can walk and stand does not change, and neither does the NavMesh.
3. Place ArchPlatforms at the origin (folder Archive_ArtPass/Room, NoCollision).
4. Read back the collision of every hidden primitive and of the new actor.
Writes Logs/ue_apply_archive_platforms.json."""
import os, json, collections, traceback, unreal

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
LEVEL = '/Game/REBoarGetch/Levels/Archive/L_Archive_Redesign_ArtPass'
MESH_DIR, MAT_DIR = '/Game/REBoarGetch/Levels/Lobby/Meshes/HubArchive', '/Game/REBoarGetch/Levels/Lobby/Materials/HubGate'
HIDE_PREFIX = ('Ramp_', 'Terrace_', 'Pedestal_Grand_')
LABEL, MESH = 'ArchPlatforms', 'SM_ArchPlatforms'
eal = unreal.EditorAssetLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()
rep = {}


def import_mesh(name, mats):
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
    missing = []
    for i, s in enumerate(sm.get_editor_property('static_materials')):
        key = str(s.get_editor_property('material_slot_name'))
        if key in mats:
            sm.set_material(i, mats[key])
        else:
            missing.append(key)
    eal.save_loaded_asset(sm)
    return {'tris': sm.get_num_triangles(0), 'missing_slots': missing}


def coll(c):
    return str(c.get_collision_enabled()).split('.')[-1].split(':')[0]


try:
    mats = {k: unreal.load_asset(MAT_DIR + '/MI_HubGate_' + k) for k in ['White', 'Navy', 'Yellow', 'NeonBlue', 'PanelWhite']}
    mats['Floor'] = unreal.load_asset('/Game/REBoarGetch/Levels/Lobby/Materials/HubFloor/MI_HubFloor_Tile')
    assert all(mats.values()), [k for k, v in mats.items() if not v]
    rep['import'] = import_mesh(MESH, mats)

    unreal.EditorLoadingAndSavingUtils.load_map(LEVEL)
    w = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    assert w.get_path_name().startswith(LEVEL + '.'), w.get_path_name()
    ea = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    have = {a.get_actor_label(): a for a in ea.get_all_level_actors()}
    hidden = collections.Counter()
    for lab, a in have.items():
        if lab.startswith(HIDE_PREFIX) and isinstance(a, unreal.StaticMeshActor):
            c = a.static_mesh_component
            c.set_editor_property('visible', False)
            c.set_editor_property('hidden_in_game', True)
            hidden[coll(c)] += 1
    rep['hidden_by_collision'] = dict(hidden)
    a = have.get(LABEL) or ea.spawn_actor_from_class(unreal.StaticMeshActor, unreal.Vector(0, 0, 0), unreal.Rotator(roll=0, pitch=0, yaw=0))
    a.set_actor_label(LABEL)
    a.set_folder_path('Archive_ArtPass/Room')
    a.set_actor_location(unreal.Vector(0, 0, 0), False, False)
    a.set_actor_rotation(unreal.Rotator(roll=0, pitch=0, yaw=0), False)
    c = a.static_mesh_component
    c.set_static_mesh(unreal.load_asset(MESH_DIR + '/' + MESH))
    c.set_collision_profile_name('NoCollision')
    c.set_editor_property('can_ever_affect_navigation', False)
    assert unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).save_current_level()

    # read back after the save
    unreal.EditorLoadingAndSavingUtils.load_map(LEVEL)
    back = collections.Counter()
    for a in ea.get_all_level_actors():
        lab = a.get_actor_label()
        if lab.startswith(HIDE_PREFIX) and isinstance(a, unreal.StaticMeshActor):
            c = a.static_mesh_component
            back['%s visible=%s %s' % (lab.split('_')[0] + '_' + lab.split('_')[1], c.get_editor_property('visible'), coll(c))] += 1
        if lab == LABEL:
            rep['new_actor'] = {'collision': coll(a.static_mesh_component), 'profile': str(a.static_mesh_component.get_collision_profile_name())}
    rep['readback'] = dict(back)
    rep['ok'] = True
except Exception:
    rep['error'] = traceback.format_exc()
open(os.path.join(ROOT, 'Logs', 'ue_apply_archive_platforms.json'), 'w').write(json.dumps(rep, indent=1, default=str))
unreal.log_warning('[HubArchive] platforms COMPLETE')
