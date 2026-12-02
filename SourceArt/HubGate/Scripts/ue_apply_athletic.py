"""Athletic jump course on L_Lobby_Redesign (headless; run with the editor closed). Re-runnable. L_Lobby is never opened.
Replaces the four-block practice course (ue_apply_practice.py) with build_athletic.py's course, laid out in the open
area to the right of the player start (x -1640 .. -550, y 250 .. 1250: between the entrance walkway, the plaza, the
Archive portal and the wall). The north-west projector pad's octagonal deck stays as the course floor; its emitter,
light beam, hologram boar and terminal, which stood where the course runs, are removed. Low pieces stand in front (by
the start and the plaza) and the tall ones at the back by the wall, so the start keeps its view into the lobby:
  start mat (-1150, 330) -> ramp up +Y to a deck (top 120) -> posts 160 / 200 / 240 towards the Archive portal ->
  beam back along X at y 1150 (top 240) -> deck 4 (-1080, 1150) -> 176 cm gap -> deck 5 (-1440, 1150) ->
  double jump to block 6 (-1440, 880, top 540) -> one jump to the goal tower (-1440, 620, top 740) in the back corner.
1. Import FBX/SM_HubAthletic_* -> /Game/Lobby/Meshes/HubAthletic with collision on, so the UCX hulls come in as simple
   collision; the number of convex hulls on each mesh is checked against the export.
2. The old HubPractice_* actors (placed by ue_apply_practice.py) are removed from the level; their meshes stay.
3. The course actors go to Lobby_Visual/HubAthletic: BlockAll and affect navigation (rebuild paths in the editor), the
   start mat has no collision. Everything is read back after the save.
Writes Logs/ue_apply_athletic.json."""
import os, json, traceback, unreal

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
LEVEL = '/Game/Level/L_Lobby_Redesign'
MESH_DIR, MAT_DIR = '/Game/Lobby/Meshes/HubAthletic', '/Game/Lobby/Materials/HubGate'
COURSE = [  # label, mesh, (x, y), yaw, expected UCX hulls (0 = no collision)
    ('HubAthletic_0_StartMat', 'SM_HubAthletic_StartMat', (-1150, 330), 90, 0),
    ('HubAthletic_1_RampDeck', 'SM_HubAthletic_RampDeck', (-1150, 430), 90, 2),   # pivot at the ramp foot, ramp up +Y
    ('HubAthletic_2a_Post160', 'SM_HubAthletic_Post160', (-960, 860), 0, 1),      # number plates face -X (the way in)
    ('HubAthletic_2b_Post200', 'SM_HubAthletic_Post200', (-790, 960), 0, 1),
    ('HubAthletic_2c_Post240', 'SM_HubAthletic_Post240', (-640, 1150), 0, 1),
    ('HubAthletic_3_Beam', 'SM_HubAthletic_Beam', (-841, 1150), 90, 4),           # along X, x -986 .. -696
    ('HubAthletic_4_Deck', 'SM_HubAthletic_Deck4', (-1080, 1150), 180, 1),        # yaw 180: plates face +X / +Y
    ('HubAthletic_5_Deck', 'SM_HubAthletic_Deck5', (-1440, 1150), 180, 1),
    ('HubAthletic_6_Block', 'SM_HubAthletic_Block6', (-1440, 880), 180, 1),
    ('HubAthletic_7_Goal', 'SM_HubAthletic_Goal', (-1440, 620), 180, 1),
]
REMOVE = ['HubFloor_Emitter1', 'HubFloor_Beam1', 'HubFloor_HoloBoar1',  # the north-west pad's projector and its
          'HubProp_CRT_Bed1']                                           # terminal stood where the course runs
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
        if a.get_actor_label().startswith(OLD_PREFIX) or a.get_actor_label() in REMOVE:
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
    rep['ok'] = not any(k.startswith(OLD_PREFIX) or k in REMOVE for k in back)
except Exception:
    rep['error'] = traceback.format_exc()
open(os.path.join(ROOT, 'Logs', 'ue_apply_athletic.json'), 'w').write(json.dumps(rep, indent=1, default=str))
unreal.log_warning('[HubAthletic] apply COMPLETE')
