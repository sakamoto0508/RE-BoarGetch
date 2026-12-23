"""Lobby prop pass on L_Lobby_Redesign (headless; run with the editor closed). Re-runnable. L_Lobby is never opened.
1. Reimport the rebuilt props (FBX from build_props.py): SM_HubProp_WallConsole / CRTTerminal / PowerUnit / Locker and
   the new SM_HubProp_Bollard -> /Game/REBoarGetch/Levels/Lobby/Meshes (existing placements pick the new meshes up).
2. Boundary bollards (Port_BoundaryBollard_* / Port_BoundaryCap_*): hidden, collision kept, so the walkable area is
   unchanged; a HubProp_Bollard conduit post (no collision) stands in each one's place.
3. The old primitive parapet caps (LobbyArt_WallCap*) are removed from this level: the wall kit's skirting has its own
   cap rail and the old caps poked out above it.
4. Each projector pad's CRT terminal moves to the pad edge (left / right / front / back of the pad, whichever is
   furthest from the wall props and posts, never the side facing the room centre) and faces the room centre.
5. The primitive boxes beside the stage gate (LobbyArt_GateWing / GateWindow / GateWindowLight / GateRoof, both sides)
   are replaced by two SM_HubProp_GateStation control stations on the same footprint, facing the room (no collision,
   like the boxes they replace).
Writes Logs/ue_apply_props.json."""
import os, json, math, traceback, unreal

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
LEVEL = '/Game/REBoarGetch/Levels/Lobby/L_Lobby_Redesign'
MESH_DIR, MAT_DIR = '/Game/REBoarGetch/Levels/Lobby/Meshes', '/Game/REBoarGetch/Levels/Lobby/Materials/HubGate'
MESHES = ['SM_HubProp_WallConsole', 'SM_HubProp_CRTTerminal', 'SM_HubProp_PowerUnit', 'SM_HubProp_Locker', 'SM_HubProp_Bollard',
          'SM_HubProp_GateStation']
OLD_GATE_BOXES = ('LobbyArt_GateWing', 'LobbyArt_GateWindow', 'LobbyArt_GateWindowLight', 'LobbyArt_GateRoof')
GATE_STATIONS = {'HubProp_GateStation_L': (1400, -625), 'HubProp_GateStation_R': (1400, 625)}  # old wing box centres
PAD_INRADIUS = 300 * math.cos(math.radians(22.5))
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


try:
    mats = {k: unreal.load_asset(MAT_DIR + '/MI_HubGate_' + k) for k in
            ['White', 'Navy', 'Yellow', 'NeonBlue', 'PanelWhite', 'Screen', 'BluePanel']}
    rep['imports'] = {n: import_mesh(n, mats) for n in MESHES}

    unreal.EditorLoadingAndSavingUtils.load_map(LEVEL)
    w = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    assert w.get_path_name().startswith(LEVEL + '.'), w.get_path_name()
    ea = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    have = {a.get_actor_label(): a for a in ea.get_all_level_actors()}

    rep['removed'] = []
    for lab in [l for l in have if l.startswith('LobbyArt_WallCap')]:
        ea.destroy_actor(have.pop(lab))
        rep['removed'].append(lab)

    for lab in [l for l in have if l.startswith(OLD_GATE_BOXES)]:
        ea.destroy_actor(have.pop(lab))
        rep['removed'].append(lab)
    rep['stations'] = []
    for label, (x, y) in GATE_STATIONS.items():
        a = have.get(label) or ea.spawn_actor_from_class(unreal.StaticMeshActor, unreal.Vector(x, y, 0), unreal.Rotator(roll=0, pitch=0, yaw=180))
        a.set_actor_label(label)
        a.set_folder_path('Lobby_Visual/HubProps')
        a.set_actor_location(unreal.Vector(x, y, 0), False, False)
        a.set_actor_rotation(unreal.Rotator(roll=0, pitch=0, yaw=180), False)
        sc = a.static_mesh_component
        sc.set_static_mesh(unreal.load_asset(MESH_DIR + '/SM_HubProp_GateStation'))
        sc.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
        sc.set_editor_property('can_ever_affect_navigation', False)
        have[label] = a
        rep['stations'].append([label, x, y])

    rep['posts'] = []
    posts = []
    for lab in sorted(l for l in have if l.startswith('Port_BoundaryBollard_') or l.startswith('Port_BoundaryCap_')):
        for c in have[lab].get_components_by_class(unreal.PrimitiveComponent):
            c.set_editor_property('visible', False)
            c.set_editor_property('hidden_in_game', True)
        if not lab.startswith('Port_BoundaryBollard_'):
            continue
        l = have[lab].get_actor_location()
        label = 'HubProp_Bollard_' + lab[len('Port_BoundaryBollard_'):]
        a = have.get(label) or ea.spawn_actor_from_class(unreal.StaticMeshActor, unreal.Vector(l.x, l.y, 0), unreal.Rotator(roll=0, pitch=0, yaw=0))
        a.set_actor_label(label)
        a.set_folder_path('Lobby_Visual/HubProps')
        a.set_actor_location(unreal.Vector(l.x, l.y, 0), False, False)
        sc = a.static_mesh_component
        sc.set_static_mesh(unreal.load_asset(MESH_DIR + '/SM_HubProp_Bollard'))
        sc.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
        sc.set_editor_property('can_ever_affect_navigation', False)
        have[label] = a
        posts.append((l.x, l.y))
        rep['posts'].append([label, round(l.x), round(l.y)])

    # obstacles the CRT should keep away from: wall props and the posts
    obstacles = list(posts)
    for lab, a in have.items():
        if lab.startswith(('HubProp_Console', 'HubProp_Locker', 'HubProp_Power')):
            o, e = a.get_actor_bounds(False)
            obstacles.append((o.x, o.y))
    rep['crt'] = []
    for i in range(4):
        pad, crt = have.get('HubFloor_Pad%d' % i), have.get('HubProp_CRT_Bed%d' % i)
        if not (pad and crt):
            continue
        p, s = pad.get_actor_location(), pad.get_actor_scale3d()
        ax, ay = s.x * PAD_INRADIUS - 75, s.y * PAD_INRADIUS - 75
        to_centre = (-p.x, -p.y)
        best = None
        for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1)):
            if dx * to_centre[0] + dy * to_centre[1] > 0.5 * math.hypot(*to_centre):
                continue  # not on the side that faces the room centre
            cx, cy = p.x + dx * ax, p.y + dy * ay
            clear = min(math.hypot(cx - ox, cy - oy) for ox, oy in obstacles)
            if best is None or clear > best[0]:
                best = (clear, cx, cy)
        _, cx, cy = best
        crt.set_actor_location(unreal.Vector(cx, cy, 26), False, False)
        crt.set_actor_rotation(unreal.Rotator(roll=0, pitch=0, yaw=math.degrees(math.atan2(-cy, -cx))), False)
        rep['crt'].append([i, round(cx), round(cy), round(best[0])])
    assert unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).save_current_level()
    rep['ok'] = True
except Exception:
    rep['error'] = traceback.format_exc()
open(os.path.join(ROOT, 'Logs', 'ue_apply_props.json'), 'w').write(json.dumps(rep, indent=1, default=str))
unreal.log_warning('[HubProps] props apply COMPLETE')
