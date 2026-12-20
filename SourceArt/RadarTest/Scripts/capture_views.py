"""Editor-viewport screenshots and read-back checks of L_GadgetTest_Radar (no PIE, saves no assets).
Run with Tools/Verification/run_ue_gui.sh <this> [-RTCapTag=blockout]
Writes ../Screenshots/<tag>/<cam>.png and ../Logs/capture_<tag>.json, then quits.
Checks: navmesh projection (with the projected point, so a cover is 'blocked' only when the nearest nav is off it),
start-to-boar path, sight lines from the third-person camera near the start to the boar, collision of the RT actors."""
import json, os, sys, time, traceback, unreal

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
sys.path.insert(0, HERE)
import rt_layout as L

LEVEL = '/Game/REBoarGetch/Levels/Test/L_GadgetTest_Radar'
args = unreal.SystemLibrary.get_command_line().split()
arg = lambda k, d: next((t.split('=', 1)[1] for t in args if t.startswith('-' + k + '=')), d)
TAG = arg('RTCapTag', 'blockout')
OUT = os.path.join(ROOT, 'Screenshots', TAG).replace('\\', '/')
CAMS = {  # name: (location, pitch, yaw, hide ceiling)
    'c1_overhead': ((0, 0, 2600), -89.9, 0, True),
    'c2_overview': ((-1150, -900, 760), -32, 35, False),
    'c3_start_tps': ((-1140, 0, 400), -10, 0, False),
    'c4_start_deck_side': ((-450, 650, 420), -18, -150, False),
    'c5_route_left': ((-150, -820, 260), -6, 0, False),
    'c6_route_right': ((-150, 820, 260), -6, 0, False),
    'c7_boar_hideout': ((250, 950, 330), -14, -35, False),
    'c10_tank_front': ((80, -450, 300), -8, 0, False),
    'c11_tank_oblique': ((150, -900, 380), -14, 35, False),
    'c8_cage_portal': ((-350, -250, 340), -12, -160, False),
    'c9_back_view': ((1150, 0, 420), -12, 180, False),
}
V = unreal.Vector
ues = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)
eas = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
LIB = getattr(unreal, 'RetroRenderEditorLibrary', None)
rep = {'tag': TAG}
state = {'gen': None, 'wait': 0, 'h': None, 'busy': False, 'deadline': time.monotonic() + 1500}


def shaders():
    if LIB is None:
        yield 60
        return
    stable = 0
    while stable < 3:
        if LIB.get_remaining_shader_jobs() > 0:
            LIB.finish_shader_compilation()
            stable = 0
        else:
            stable += 1
        yield 5


def project(world, x, y, z=0.0):
    p = unreal.NavigationSystemV1.project_point_to_navigation(world, V(x, y, z + 40), None, None, V(40, 40, 100))
    if p is None:
        return None
    return [round(p.x), round(p.y), round(p.z)]


def visible(world, a, b):
    """True when nothing but the boar blocks the visibility trace from a to b; else the blocking actor's label."""
    boar = [x for x in eas.get_all_level_actors() if x.get_actor_label() == 'RT_NormalBoar']
    hit = unreal.SystemLibrary.line_trace_single(world, V(*a), V(*b), unreal.TraceTypeQuery.TRACE_TYPE_QUERY1, False, boar,
                                                 unreal.DrawDebugTrace.NONE, True)
    if hit is None:
        return True
    for v in hit.to_tuple():
        if isinstance(v, unreal.PrimitiveComponent):
            return v.get_owner().get_actor_label()
    return 'blocked'


def checks(world):
    nav = {}
    for x, y, z in L.NAV_PROBES:
        nav['%d,%d,%d' % (x, y, z)] = project(world, x, y, z)
    for name, (x0, x1, y0, y1, h) in L.COVERS.items():
        cx, cy = (x0 + x1) / 2, (y0 + y1) / 2
        p = project(world, cx, cy)
        nav['cover_' + name] = {'centre': [cx, cy], 'projected': p, 'blocked': p is None or abs(p[0] - cx) > 30 or abs(p[1] - cy) > 30}
    rep['nav'] = nav
    path = unreal.NavigationSystemV1.find_path_to_location_synchronously(world, V(L.START[0], L.START[1], L.START_Z + 50), V(L.BOAR[0], L.BOAR[1], 50))
    if path:
        pts = path.get_editor_property('path_points')
        rep['path_start_to_boar'] = {'points': [[round(p.x), round(p.y)] for p in pts],
                                     'length_cm': round(sum((pts[i + 1] - pts[i]).length() for i in range(len(pts) - 1)))}
    path = unreal.NavigationSystemV1.find_path_to_location_synchronously(world, V(L.BOAR[0], L.BOAR[1], 50), V(L.CAGE[0] + 250, L.CAGE[1] + 250, 50))
    rep['path_boar_to_cage_ok'] = bool(path and len(path.get_editor_property('path_points')) > 1)
    sx, sy = L.START[0], L.START[1]
    z = L.START_Z  # the camera boom is pulled in by the portal / back wall, so the eyes stay in front of them
    eyes = {'tps_cam_behind': (sx - 180, sy, z + 230), 'tps_cam_high': (sx - 180, sy, z + 320), 'tps_left': (sx - 150, sy - 200, z + 230),
            'tps_right': (sx - 150, sy + 200, z + 230), 'player_eye': (sx, sy, z + 160)}
    targets = {'boar_body': (L.BOAR[0], L.BOAR[1], 60), 'boar_top': (L.BOAR[0], L.BOAR[1], 110)}
    rep['sight_from_start'] = {e + '->' + t: visible(world, ep, tp) for e, ep in eyes.items() for t, tp in targets.items()}
    col = {}
    for a in eas.get_all_level_actors():
        if 'RT' in [str(t) for t in a.tags] and isinstance(a, unreal.StaticMeshActor):
            c = a.static_mesh_component
            col[a.get_actor_label()] = {'profile': str(c.get_collision_profile_name()), 'visible': c.is_visible(),
                                        'affects_nav': c.get_editor_property('can_ever_affect_navigation')}
    rep['collision'] = col


def run():
    os.makedirs(OUT, exist_ok=True)
    unreal.EditorLoadingAndSavingUtils.load_map(LEVEL)
    yield 60
    world = ues.get_editor_world()
    assert world.get_path_name().startswith(LEVEL + '.'), world.get_path_name()
    unreal.SystemLibrary.execute_console_command(world, 'RebuildNavigation')
    yield 60
    t0 = time.monotonic()
    while unreal.NavigationSystemV1.is_navigation_being_built_or_locked(world) and time.monotonic() - t0 < 240:
        yield 10
    yield from shaders()
    checks(world)
    ceil = [a for a in eas.get_all_level_actors() if a.get_actor_label() in ('RT_Ceiling', 'RT_Art_Ceiling')]
    for name, (loc, pitch, yaw, hide) in CAMS.items():
        for a in ceil:
            a.set_is_temporarily_hidden_in_editor(hide)
        ues.set_level_viewport_camera_info(V(*loc), unreal.Rotator(roll=0.0, pitch=pitch, yaw=yaw))
        yield 30
        yield from shaders()
        unreal.SystemLibrary.execute_console_command(world, 'HighResShot 1600x900 filename=%s/%s.png' % (OUT, name))
        yield 40


def finish(err=None):
    if state['h'] is not None:
        unreal.unregister_slate_post_tick_callback(state['h'])
        state['h'] = None
    rep['error'] = err
    os.makedirs(os.path.join(ROOT, 'Logs'), exist_ok=True)
    open(os.path.join(ROOT, 'Logs', 'capture_%s.json' % TAG), 'w', encoding='utf-8').write(json.dumps(rep, indent=1, default=str))
    unreal.EditorPythonScripting.set_keep_python_script_alive(False)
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
