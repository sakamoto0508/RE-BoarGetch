"""Build /Game/REBoarGetch/Levels/Test/L_GadgetTest_Radar (full editor, ticked; GUI so the navmesh can be built).
UnrealEditor.exe <uproject> -ExecutePythonScript=<this> -RenderOffscreen ... [-RTArt] [-RTQuit]

The level is created once from the Gadget Lab art-pass level (only read) so it inherits the lab's lighting and post
process; every other template actor is removed. Each run removes the actors this script placed (tag 'RT') and places
them again from rt_layout.py, so do not hand-edit RT actors (patch the layout instead):
- blockout (collision + navigation): floor, four walls, ceiling, three large covers. With -RTArt their meshes are
  hidden (collision kept) and the visual-only art meshes from Blender (SM_RadarTest_*) are placed on top.
- gameplay: PlayerStart, BP_Portal_TestReturnToLab, BP_Cage (test cage), BP_NormalBoar (one normal boar),
  NavMeshBoundsVolume. No coins, no heal items, no spawn points.
- lighting: ceiling rect lights over the hall (the lab's sun / sky light / fills / post process stay).
- wall-side lobby props (lockers, consoles, power units) with their own collision.
Rebuilds navigation until every probe in rt_layout.NAV_PROBES is on the navmesh and the inside of cover A is not,
checks a path from the start to the boar, saves, and writes ../Logs/ue_build_level.json."""
import json, os, sys, time, traceback, unreal

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
sys.path.insert(0, HERE)
import importlib, rt_layout
importlib.reload(rt_layout)
import rt_layout as L

SRC = '/Game/REBoarGetch/Levels/GadgetLab/L_GadgetLab_Redesign_ArtPass'
DST = '/Game/REBoarGetch/Levels/Test/L_GadgetTest_Radar'
GM = '/Game/REBoarGetch/BP/Lobby/BP_GM_GadgetTest_Radar.BP_GM_GadgetTest_Radar_C'
PORTAL = '/Game/REBoarGetch/BP/Lobby/BP_Portal_TestReturnToLab.BP_Portal_TestReturnToLab_C'
CAGE = '/Game/REBoarGetch/BP/Cage/BP_Cage.BP_Cage_C'
BOAR = '/Game/REBoarGetch/BP/Boar/BP_NormalBoar.BP_NormalBoar_C'
CUBE = '/Engine/BasicShapes/Cube'
HG = '/Game/REBoarGetch/Levels/Lobby/Materials/HubGate/'
FLOOR_MI = '/Game/REBoarGetch/Levels/Lobby/Materials/HubFloor/MI_HubFloor_Tile'
ART_DIR = '/Game/REBoarGetch/Levels/Test/RadarTest/Meshes/'
TAG = 'RT'
args = unreal.SystemLibrary.get_command_line()
ART = '-RTArt' in args
eal = unreal.EditorAssetLibrary
les = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
eas = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
ues = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)
KEEP = (unreal.DirectionalLight, unreal.SkyLight, unreal.SkyAtmosphere, unreal.PostProcessVolume, unreal.WorldSettings)
rep = {'art': ART, 'log': []}
state = {'gen': None, 'wait': 0, 'busy': False, 'deadline': time.monotonic() + 1500, 'h': None}


def log(m):
    rep['log'].append(m)
    unreal.log_warning('[RTBuild] ' + m)


def V(x, y, z):
    return unreal.Vector(x, y, z)


def R(yaw, pitch=0.0):
    return unreal.Rotator(roll=0.0, pitch=pitch, yaw=yaw)


def tagged(a, folder, label):
    a.tags = [TAG]
    a.set_folder_path('RadarTest/' + folder)
    a.set_actor_label(label)
    return a


def box(label, folder, x0, x1, y0, y1, z0, z1, mat):
    a = eas.spawn_actor_from_class(unreal.StaticMeshActor, V((x0 + x1) / 2, (y0 + y1) / 2, (z0 + z1) / 2), R(0))
    c = a.static_mesh_component
    c.set_static_mesh(unreal.load_asset(CUBE))
    a.set_actor_scale3d(V((x1 - x0) / 100.0, (y1 - y0) / 100.0, (z1 - z0) / 100.0))
    c.set_material(0, unreal.load_asset(mat))
    c.set_collision_profile_name('BlockAll')
    return tagged(a, folder, label)


def mesh_actor(path, loc, yaw, folder, label, collision):
    a = eas.spawn_actor_from_class(unreal.StaticMeshActor, V(*loc), R(yaw))
    c = a.static_mesh_component
    c.set_static_mesh(unreal.load_asset(path))
    c.set_collision_profile_name(collision)
    if collision == 'NoCollision':
        c.set_editor_property('can_ever_affect_navigation', False)
    return tagged(a, folder, label)


def against_wall(a):
    """Shift a prop so it stands 14 cm off the nearest wall (clear of the wall dressing) and on the floor."""
    o, e = a.get_actor_bounds(False)
    loc = a.get_actor_location()
    d = {'-x': o.x - e.x - L.X0, '+x': L.X1 - (o.x + e.x), '-y': o.y - e.y - L.Y0, '+y': L.Y1 - (o.y + e.y)}
    side = min(d, key=d.get)
    gap = d[side] - 14.0
    shift = {'-x': V(-gap, 0, 0), '+x': V(gap, 0, 0), '-y': V(0, -gap, 0), '+y': V(0, gap, 0)}[side]
    a.set_actor_location(V(loc.x + shift.x, loc.y + shift.y, loc.z - (o.z - e.z)), False, False)
    o, e = a.get_actor_bounds(False)
    return [round(o.x - e.x), round(o.x + e.x), round(o.y - e.y), round(o.y + e.y), round(o.z - e.z), round(o.z + e.z)]


def blockout():
    t, ft, c = L.WALL_T, L.FLOOR_T, L.CEIL
    box('RT_Floor', 'Blockout', L.X0 - t, L.X1 + t, L.Y0 - t, L.Y1 + t, -ft, 0, FLOOR_MI)
    box('RT_Ceiling', 'Blockout', L.X0 - t, L.X1 + t, L.Y0 - t, L.Y1 + t, c, c + 40, HG + 'MI_HubGate_PanelWhite')
    box('RT_Wall_Back', 'Blockout', L.X0 - t, L.X0, L.Y0 - t, L.Y1 + t, 0, c, HG + 'MI_HubGate_White')
    box('RT_Wall_Front', 'Blockout', L.X1, L.X1 + t, L.Y0 - t, L.Y1 + t, 0, c, HG + 'MI_HubGate_White')
    box('RT_Wall_Left', 'Blockout', L.X0, L.X1, L.Y0 - t, L.Y0, 0, c, HG + 'MI_HubGate_White')
    box('RT_Wall_Right', 'Blockout', L.X0, L.X1, L.Y1, L.Y1 + t, 0, c, HG + 'MI_HubGate_White')
    mats = {'A_Analyzer': 'MI_HubGate_Navy', 'B_Tank': 'MI_HubGate_BluePanel', 'C_Racks': 'MI_HubGate_BluePanel'}
    # portal deck and the stairs down from it; closed boxes, so fill underneath for the navmesh (no island inside)
    dx0, dx1, dhw, dz = L.DECK
    steps = [box('RT_Deck', 'Blockout', dx0, dx1, -dhw, dhw, 0, dz, HG + 'MI_HubGate_White')]
    sx, shw, n = L.STAIRS
    for k in range(n):
        steps.append(box('RT_Stair_%d' % k, 'Blockout', sx + 50 * k, sx + 50 * (k + 1), -shw, shw, 0, dz - 25 * (k + 1),
                         HG + 'MI_HubGate_PanelWhite'))
    for a in steps:
        a.static_mesh_component.set_editor_property('fill_collision_underneath_for_navmesh', True)
    for name, (x0, x1, y0, y1, h) in L.COVERS.items():
        a = box('RT_Cover_' + name, 'Blockout', x0, x1, y0, y1, 0, h, HG + mats[name])
        # closed boxes standing on the floor otherwise leave a navmesh island on the floor inside them
        a.static_mesh_component.set_editor_property('fill_collision_underneath_for_navmesh', True)


def gameplay():
    ps = tagged(eas.spawn_actor_from_class(unreal.PlayerStart, V(L.START[0], L.START[1], L.START_Z + 100), R(L.START[2])), 'Gameplay', 'RT_PlayerStart')
    portal = tagged(eas.spawn_actor_from_class(unreal.load_class(None, PORTAL), V(*L.PORTAL[:3]), R(L.PORTAL[3])), 'Gameplay', 'RT_ReturnToGadgetLab')
    cage = tagged(eas.spawn_actor_from_class(unreal.load_class(None, CAGE), V(*L.CAGE[:3]), R(L.CAGE[3])), 'Gameplay', 'RT_TestCage')
    boar = tagged(eas.spawn_actor_from_class(unreal.load_class(None, BOAR), V(L.BOAR[0], L.BOAR[1], 100), R(L.BOAR[2])), 'Gameplay', 'RT_NormalBoar')
    boar.set_editor_property('boar_unique_id', L.BOAR_ID)
    # stand the cage and the boar on the floor (their pivots differ)
    for a in (cage, boar):
        o, e = a.get_actor_bounds(True)
        p = a.get_actor_location()
        a.set_actor_location(V(p.x, p.y, p.z - (o.z - e.z) + 1.0), False, False)
    nav = tagged(eas.spawn_actor_from_class(unreal.NavMeshBoundsVolume, V(0, 0, 300), R(0)), 'Gameplay', 'RT_NavBounds')
    o, e = nav.get_actor_bounds(False)
    nav.set_actor_scale3d(V((L.X1 - L.X0 + 200) / (2 * e.x), (L.Y1 - L.Y0 + 200) / (2 * e.y), 900 / (2 * e.z)))
    for a in (ps, portal, cage, boar, nav):
        o, e = a.get_actor_bounds(False)
        rep.setdefault('gameplay', {})[a.get_actor_label()] = {
            'loc': [round(v) for v in (a.get_actor_location().x, a.get_actor_location().y, a.get_actor_location().z)],
            'bounds': [round(o.x - e.x), round(o.x + e.x), round(o.y - e.y), round(o.y + e.y), round(o.z - e.z), round(o.z + e.z)]}


def lights():
    for i, (x, y) in enumerate(L.LIGHTS):
        a = tagged(eas.spawn_actor_from_class(unreal.RectLight, V(x, y, L.CEIL - 30), R(0, -90)), 'Lights', 'RT_CeilingLight_%d' % i)
        c = a.light_component
        c.set_editor_property('intensity', 420.0)
        c.set_editor_property('source_width', 400.0)
        c.set_editor_property('source_height', 120.0)
        c.set_editor_property('attenuation_radius', 1500.0)
        c.set_editor_property('cast_shadows', False)


def props():
    for i, (mesh, x, y, yaw) in enumerate(L.PROPS):
        a = mesh_actor(L.PROP_DIR + mesh, (x, y, 0), yaw, 'Props', 'RT_Prop_%s_%d' % (mesh.replace('SM_HubProp_', ''), i), 'BlockAll')
        a.static_mesh_component.set_editor_property('fill_collision_underneath_for_navmesh', True)
        rep.setdefault('props', {})[a.get_actor_label()] = against_wall(a)


def art():
    """Hide the blockout meshes (collision stays) and place the Blender art meshes (visual only, at the origin)."""
    for a in eas.get_all_level_actors():
        if (TAG in [str(t) for t in a.tags] and isinstance(a, unreal.StaticMeshActor)
                and a.get_actor_label() in ['RT_Ceiling'] + ['RT_Wall_' + w for w in ('Back', 'Front', 'Left', 'Right')] + ['RT_Cover_' + c for c in L.COVERS]
                + ['RT_Deck'] + ['RT_Stair_%d' % k for k in range(L.STAIRS[2])]):
            c = a.static_mesh_component
            c.set_editor_property('visible', False)
            c.set_editor_property('hidden_in_game', True)
    for name in ('SM_RadarTest_Room', 'SM_RadarTest_Ceiling', 'SM_RadarTest_Covers', 'SM_RadarTest_FloorTrim'):
        if eal.does_asset_exist(ART_DIR + name):
            mesh_actor(ART_DIR + name, (0, 0, 0), 0, 'Art', 'RT_Art_' + name.replace('SM_RadarTest_', ''), 'NoCollision')
        else:
            log('WARN art mesh missing: ' + name)


def nav_ok(world):
    hits = []
    for x, y, z in L.NAV_PROBES:
        p = unreal.NavigationSystemV1.project_point_to_navigation(world, V(x, y, z + 40), None, None, V(30, 30, 80))
        hits.append(p is not None and abs(p.z - z) < 30)
    x0, x1, y0, y1, h = L.COVERS['A_Analyzer']
    inside = unreal.NavigationSystemV1.project_point_to_navigation(world, V((x0 + x1) / 2, (y0 + y1) / 2, 40), None, None, V(40, 40, 100))
    cx, cy = (x0 + x1) / 2, (y0 + y1) / 2
    return hits, inside is None or abs(inside.x - cx) > 30 or abs(inside.y - cy) > 30


def run():
    if eal.does_asset_exist(DST):
        unreal.EditorLoadingAndSavingUtils.load_map(DST)
    else:
        assert les.new_level_from_template(DST, SRC), 'new level from template'
        unreal.EditorLoadingAndSavingUtils.load_map(DST)
        rep['created'] = True
    yield 30
    world = ues.get_editor_world()
    assert world.get_path_name().startswith(DST + '.'), world.get_path_name()
    removed = 0
    for a in eas.get_all_level_actors():
        keep = isinstance(a, KEEP) or (isinstance(a, unreal.StaticMeshActor) and a.static_mesh_component.static_mesh
                                        and a.static_mesh_component.static_mesh.get_name() == 'Sphere')
        if TAG in [str(t) for t in a.tags]:
            keep = False
        if not keep:
            eas.destroy_actor(a)
            removed += 1
    log('removed %d actors' % removed)
    ws = world.get_world_settings()
    ws.set_editor_property('default_game_mode', unreal.load_class(None, GM))
    yield 5
    blockout()
    gameplay()
    lights()
    props()
    if ART:
        art()
    yield 60
    ok = False
    for attempt in range(12):
        yield 120
        unreal.SystemLibrary.execute_console_command(world, 'RebuildNavigation')
        yield 20
        t0 = time.monotonic()
        while unreal.NavigationSystemV1.is_navigation_being_built_or_locked(world) and time.monotonic() - t0 < 240:
            yield 10
        hits, cover_blocked = nav_ok(world)
        log('nav attempt %d probes=%s cover_blocked=%s' % (attempt, hits, cover_blocked))
        if all(hits) and cover_blocked:
            ok = True
            break
    rep['nav_ok'] = ok
    path = unreal.NavigationSystemV1.find_path_to_location_synchronously(world, V(L.START[0], L.START[1], L.START_Z + 50), V(L.BOAR[0], L.BOAR[1], 50))
    if path:
        pts = path.get_editor_property('path_points')
        length = sum((pts[i + 1] - pts[i]).length() for i in range(len(pts) - 1)) if len(pts) > 1 else 0
        rep['path_start_to_boar'] = {'points': len(pts), 'length_cm': round(length)}
    yield 10
    assert les.save_current_level()
    log('saved ' + DST)


def finish(err=None):
    unreal.unregister_slate_post_tick_callback(state['h'])
    if err:
        rep['error'] = err
    os.makedirs(os.path.join(ROOT, 'Logs'), exist_ok=True)
    open(os.path.join(ROOT, 'Logs', 'ue_build_level.json'), 'w', encoding='utf-8').write(json.dumps(rep, indent=1, ensure_ascii=False, default=str))
    log('ERROR ' + err if err else 'COMPLETE')
    unreal.EditorPythonScripting.set_keep_python_script_alive(False)
    if '-RTQuit' in args or '-VerificationQuit' in args:
        unreal.SystemLibrary.quit_editor()


def tick(dt):
    if state['busy']:
        return
    state['busy'] = True
    try:
        if time.monotonic() > state['deadline']:
            raise TimeoutError('timeout')
        if state['wait'] > 0:
            state['wait'] -= 1
            return
        try:
            state['wait'] = next(state['gen']) or 0
        except StopIteration:
            finish()
    except Exception:
        finish(traceback.format_exc())
    finally:
        state['busy'] = False


unreal.EditorPythonScripting.set_keep_python_script_alive(True)
state['gen'] = run()
state['h'] = unreal.register_slate_post_tick_callback(tick)
