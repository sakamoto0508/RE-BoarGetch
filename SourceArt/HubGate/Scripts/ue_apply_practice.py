"""Jump practice course on L_Lobby_Redesign (headless; run with the editor closed). Re-runnable. L_Lobby is never opened.
1. Import FBX/SM_HubPractice_* -> /Game/REBoarGetch/Levels/Lobby/Meshes/HubPractice. The four blocks carry a UCX box (imported with
   collision on, verified through body_setup.agg_geom); the start mat has no collision.
2. Place the course between the Archive portal and the stage gate (the old 04_Practice blocks are hidden, have no
   collision and overlap the Archive portal, so they stay as they are):
     start mat (600, 820) -> step 1 (760, 840) top 80 -> step 2 (980, 840) top 200 -> step 3 (1180, 1160) top 200
     -> goal (880, 1180) top 480 (needs the double jump from step 3).
   Blocks: BlockAll, affect navigation (rebuild paths in the editor afterwards).
3. Decor collision: every static mesh component under Lobby_Visual/HubWalls, HubProps and HubFloor gets the
   NoCollision profile (set_collision_enabled alone did not stick on these level components).
Writes Logs/ue_apply_practice.json."""
import os, json, traceback, unreal

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
LEVEL = '/Game/REBoarGetch/Levels/Lobby/L_Lobby_Redesign'
MESH_DIR, MAT_DIR = '/Game/REBoarGetch/Levels/Lobby/Meshes/HubPractice', '/Game/REBoarGetch/Levels/Lobby/Materials/HubGate'
COURSE = [  # label, mesh, (x, y), collision
    ('HubPractice_StartMat', 'SM_HubPractice_StartMat', (600, 820), False),
    ('HubPractice_Step1', 'SM_HubPractice_Step1', (760, 840), True),
    ('HubPractice_Step2', 'SM_HubPractice_Step2', (980, 840), True),
    ('HubPractice_Step3', 'SM_HubPractice_Step3', (1180, 1160), True),
    ('HubPractice_Goal', 'SM_HubPractice_Goal', (880, 1180), True),
]
DECOR_FOLDERS = ('Lobby_Visual/HubWalls', 'Lobby_Visual/HubProps', 'Lobby_Visual/HubFloor')
eal = unreal.EditorAssetLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()
rep = {}


def import_mesh(name, mats, collision):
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
    sd.set_editor_property('auto_generate_collision', collision)  # Interchange: on = import the UCX box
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
    bs = sm.get_editor_property('body_setup')
    info = {'tris': sm.get_num_triangles(0), 'missing_slots': missing}
    if bs:
        if collision:
            bs.set_editor_property('collision_trace_flag', unreal.CollisionTraceFlag.CTF_USE_DEFAULT)
        agg = bs.get_editor_property('agg_geom')
        info['simple'] = {'convex': len(agg.get_editor_property('convex_elems')), 'box': len(agg.get_editor_property('box_elems'))}
    b = sm.get_bounding_box()
    info['bounds'] = [[round(b.min.x), round(b.min.y), round(b.min.z)], [round(b.max.x), round(b.max.y), round(b.max.z)]]
    eal.save_loaded_asset(sm)
    return info


try:
    mats = {k: unreal.load_asset(MAT_DIR + '/MI_HubGate_' + k) for k in ['White', 'Navy', 'Yellow', 'NeonBlue', 'PanelWhite', 'BluePanel']}
    rep['imports'] = {m: import_mesh(m, mats, col) for _, m, _, col in COURSE}
    for _, m, _, col in COURSE:
        if col:
            s = rep['imports'][m].get('simple', {})
            assert s.get('convex', 0) + s.get('box', 0) > 0, 'no simple collision on ' + m

    unreal.EditorLoadingAndSavingUtils.load_map(LEVEL)
    w = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    assert w.get_path_name().startswith(LEVEL + '.'), w.get_path_name()
    ea = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    have = {a.get_actor_label(): a for a in ea.get_all_level_actors()}

    rep['course'] = []
    for label, mesh, (x, y), col in COURSE:
        a = have.get(label) or ea.spawn_actor_from_class(unreal.StaticMeshActor, unreal.Vector(x, y, 0), unreal.Rotator(roll=0, pitch=0, yaw=0))
        a.set_actor_label(label)
        a.set_folder_path('Lobby_Visual/HubPractice')
        a.set_actor_location(unreal.Vector(x, y, 0), False, False)
        a.set_actor_rotation(unreal.Rotator(roll=0, pitch=0, yaw=0), False)
        c = a.static_mesh_component
        c.set_static_mesh(unreal.load_asset(MESH_DIR + '/' + mesh))
        c.set_collision_profile_name('BlockAll' if col else 'NoCollision')
        c.set_editor_property('can_ever_affect_navigation', col)
        rep['course'].append([label, x, y, str(c.get_collision_enabled())])

    rep['decor_nocollision'] = 0
    rep['decor_check'] = {}
    for a in ea.get_all_level_actors():
        if not str(a.get_folder_path()).startswith(DECOR_FOLDERS):
            continue
        for c in a.get_components_by_class(unreal.StaticMeshComponent):
            c.set_collision_profile_name('NoCollision')
            c.set_editor_property('can_ever_affect_navigation', False)
            rep['decor_nocollision'] += 1
            k = str(c.get_collision_enabled())
            rep['decor_check'][k] = rep['decor_check'].get(k, 0) + 1
    assert unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).save_current_level()
    rep['ok'] = True
except Exception:
    rep['error'] = traceback.format_exc()
open(os.path.join(ROOT, 'Logs', 'ue_apply_practice.json'), 'w').write(json.dumps(rep, indent=1, default=str))
unreal.log_warning('[HubPractice] practice apply COMPLETE')
