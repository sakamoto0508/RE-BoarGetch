"""Athletic jump course on L_Lobby_Redesign (headless; run with the editor closed). Re-runnable. L_Lobby is never opened.
Replaces the four-block practice course (ue_apply_practice.py) with build_athletic.py's single-jump course, in the open
area to the right of the player start (between the entrance walkway, the plaza, the Archive portal and the wall).
0. BP_PC_Lobby.MaxJumpCountLimit = 1: no double jump in the lobby (stages keep it; BP_BoarPlayerController stays 0).
1. Import FBX/SM_HubAthletic_* -> /Game/REBoarGetch/Levels/Lobby/Meshes/HubAthletic with collision on, so the UCX hulls come in as simple
   collision; the number of convex hulls on each mesh is checked against the export.
2. Removed from the level: the old HubPractice_* actors, HubAthletic_* actors that are not part of the course any more,
   and the north-west pad's projector (emitter, light beam, hologram boar) and terminal, which stood where the course
   runs (the pad's octagonal deck stays as the course floor). HubAthletic meshes no longer used are deleted.
3. The course actors go to Lobby_Visual/HubAthletic: BlockAll and affect navigation (rebuild paths in the editor), the
   start mat has no collision. Each piece is 160 cm above the one before, so only piece 1 can be reached from the floor
   and no piece can be skipped:
     mat (-1060, 260) -> 1 step (-1060, 400) top 160 -> 2 post (-1060, 665) top 320 -> 3 deck (-1060, 950) top 480
     -> 4 beam along X at y 1185, x -1400 .. -1100, top 640 -> 5 post (-1470, 920) top 800 -> 6 goal (-1450, 550) top 960.
   Everything is read back after the save.
Writes Logs/ue_apply_athletic.json."""
import os, json, traceback, unreal

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
LEVEL = '/Game/REBoarGetch/Levels/Lobby/L_Lobby_Redesign'
MESH_DIR, MAT_DIR = '/Game/REBoarGetch/Levels/Lobby/Meshes/HubAthletic', '/Game/REBoarGetch/Levels/Lobby/Materials/HubGate'
COURSE = [  # label, mesh, (x, y), yaw, expected UCX hulls (0 = no collision); number plates face the way in
    ('HubAthletic_0_StartMat', 'SM_HubAthletic_StartMat', (-1060, 260), 90, 0),
    ('HubAthletic_1_Step', 'SM_HubAthletic_Step1', (-1060, 400), 0, 1),
    ('HubAthletic_2_Post', 'SM_HubAthletic_Post320', (-1060, 665), 90, 1),
    ('HubAthletic_3_Deck', 'SM_HubAthletic_Deck3', (-1060, 950), 0, 1),
    ('HubAthletic_4_Beam', 'SM_HubAthletic_Beam', (-1250, 1185), 90, 4),          # along X, x -1400 .. -1100
    ('HubAthletic_5_Post', 'SM_HubAthletic_Post800', (-1470, 920), -90, 1),
    ('HubAthletic_6_Goal', 'SM_HubAthletic_Goal', (-1450, 550), 180, 1),
]
REMOVE = ['HubFloor_Emitter1', 'HubFloor_Beam1', 'HubFloor_HoloBoar1',  # the north-west pad's projector and its
          'HubProp_CRT_Bed1']                                           # terminal stood where the course runs
LOBBY_PC, JUMP_LIMIT = '/Game/REBoarGetch/BP/Lobby/BP_PC_Lobby', 1
OLD_PREFIX = 'HubPractice_'
eal = unreal.EditorAssetLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()
EA = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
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
    sd.set_editor_property('auto_generate_collision', collision)  # Interchange: on = import the UCX hulls
    t.set_editor_property('options', ui)
    tools.import_asset_tasks([t])
    path = MESH_DIR + '/' + name
    sm = unreal.load_asset(path)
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
        bs.set_editor_property('collision_trace_flag', unreal.CollisionTraceFlag.CTF_USE_DEFAULT)
        agg = bs.get_editor_property('agg_geom')
        info['simple'] = {'convex': len(agg.get_editor_property('convex_elems')), 'box': len(agg.get_editor_property('box_elems'))}
    b = sm.get_bounding_box()
    info['bounds'] = [[round(b.min.x), round(b.min.y), round(b.min.z)], [round(b.max.x), round(b.max.y), round(b.max.z)]]
    assert eal.save_asset(path, only_if_is_dirty=False), 'save failed: ' + path
    return info


try:
    # 0. no double jump in the lobby
    pc_cls = unreal.load_object(None, LOBBY_PC + '.BP_PC_Lobby_C')
    pc_cdo = unreal.get_default_object(pc_cls)
    rep['lobby_jump_limit'] = [pc_cdo.get_editor_property('MaxJumpCountLimit'), JUMP_LIMIT]
    pc_cdo.set_editor_property('MaxJumpCountLimit', JUMP_LIMIT)
    unreal.BlueprintEditorLibrary.compile_blueprint(unreal.load_asset(LOBBY_PC))
    assert eal.save_asset(LOBBY_PC, only_if_is_dirty=False)

    mats = {k: unreal.load_asset(MAT_DIR + '/MI_HubGate_' + k) for k in ['White', 'Navy', 'Yellow', 'NeonBlue', 'PanelWhite', 'BluePanel']}
    assert all(mats.values()), [k for k, v in mats.items() if not v]
    rep['imports'] = {}
    for _, mesh, _, _, hulls in COURSE:
        info = import_mesh(mesh, mats, hulls > 0)
        rep['imports'][mesh] = info
        if hulls:
            got = info.get('simple', {})
            assert got.get('convex', 0) + got.get('box', 0) == hulls, 'collision hulls on %s: %s, expected %d' % (mesh, got, hulls)

    unreal.EditorLoadingAndSavingUtils.load_map(LEVEL)
    w = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    assert w.get_path_name().startswith(LEVEL + '.'), w.get_path_name()
    rep['removed'] = []
    for a in list(EA.get_all_level_actors()):
        lab = a.get_actor_label()
        if lab.startswith(OLD_PREFIX) or lab in REMOVE or (lab.startswith('HubAthletic_') and lab not in {c[0] for c in COURSE}):
            rep['removed'].append(a.get_actor_label())
            EA.destroy_actor(a)
    have = {a.get_actor_label(): a for a in EA.get_all_level_actors()}
    for label, mesh, (x, y), yaw, hulls in COURSE:
        a = have.get(label) or EA.spawn_actor_from_class(unreal.StaticMeshActor, unreal.Vector(x, y, 0), unreal.Rotator(roll=0, pitch=0, yaw=yaw))
        a.set_actor_label(label)
        a.set_folder_path('Lobby_Visual/HubAthletic')
        a.set_actor_location(unreal.Vector(x, y, 0), False, False)
        a.set_actor_rotation(unreal.Rotator(roll=0, pitch=0, yaw=yaw), False)
        c = a.static_mesh_component
        c.set_static_mesh(unreal.load_asset(MESH_DIR + '/' + mesh))
        c.set_collision_profile_name('BlockAll' if hulls else 'NoCollision')
        c.set_editor_property('can_ever_affect_navigation', hulls > 0)
    assert unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).save_current_level()

    unreal.EditorLoadingAndSavingUtils.load_map(LEVEL)  # read back after the save
    back = {}
    for a in EA.get_all_level_actors():
        lab = a.get_actor_label()
        if lab.startswith(('HubAthletic_', OLD_PREFIX)) or lab in REMOVE:
            c = a.static_mesh_component
            o, e, _r = unreal.SystemLibrary.get_component_bounds(c)
            back[lab] = {'profile': str(c.get_collision_profile_name()), 'enabled': str(c.get_collision_enabled()).split('.')[-1].split(':')[0],
                         'box': [round(o.x - e.x), round(o.y - e.y), round(o.z - e.z), round(o.x + e.x), round(o.y + e.y), round(o.z + e.z)]}
    rep['readback'] = back
    # HubAthletic meshes the course no longer uses
    used = {c[1] for c in COURSE}
    rep['deleted_assets'] = []
    for p in eal.list_assets(MESH_DIR, recursive=False, include_folder=False):
        n = p.split('/')[-1].split('.')[0]
        if n not in used:
            assert eal.delete_asset(p.split('.')[0]), 'delete failed: ' + p
            rep['deleted_assets'].append(n)
    rep['lobby_jump_limit_after'] = unreal.get_default_object(unreal.load_object(None, LOBBY_PC + '.BP_PC_Lobby_C')).get_editor_property('MaxJumpCountLimit')
    rep['ok'] = not any(k.startswith(OLD_PREFIX) or k in REMOVE for k in back) and rep['lobby_jump_limit_after'] == JUMP_LIMIT
except Exception:
    rep['error'] = traceback.format_exc()
open(os.path.join(ROOT, 'Logs', 'ue_apply_athletic.json'), 'w').write(json.dumps(rep, indent=1, default=str))
unreal.log_warning('[HubAthletic] apply COMPLETE')
