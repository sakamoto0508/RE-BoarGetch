"""Editor-viewport preview of the new gate series inside L_Lobby_Redesign (no PIE, nothing is saved).
UnrealEditor.exe REBoarGetch.uproject -ExecutePythonScript=<this> -unattended -nosplash -RenderOffscreen -Windowed
  -ResX=1600 -ResY=900 -NoSound
Transient only: spawns the new meshes as StaticMeshActors at their planned spots (stage gate on the entrance
actor, side gates on the y = +-720 placeholder lines), hides the old stage frame / portal surface and the side
placeholder blocks with editor-only temporary hiding, takes HighResShots, then quits without saving.
Writes SourceArt/HubGate/Screenshots/gates/ue/<cam>.png."""
import os, json, time, math, traceback, unreal

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
LEVEL = '/Game/REBoarGetch/Levels/Lobby/L_Lobby_Redesign'
OUT = os.path.join(ROOT, 'Screenshots', 'gates', 'ue').replace('\\', '/')
MESH = '/Game/REBoarGetch/Levels/Lobby/Meshes/HubGates/'
BUILD = json.load(open(os.path.join(ROOT, 'Logs', 'build_lobby_gates.json')))
ROOTS = {'StageSelect': ((1210, 0, 0), 0), 'GadgetLab': ((0, -720, 0), -90), 'Archive': ((0, 720, 0), 90)}


def look(eye, tgt):
    d = unreal.Vector(tgt[0] - eye[0], tgt[1] - eye[1], tgt[2] - eye[2])
    yaw = math.degrees(math.atan2(d.y, d.x))
    pitch = math.degrees(math.atan2(d.z, math.hypot(d.x, d.y)))
    return eye, pitch, yaw


CAMS = {
    'ue_c1_playerstart': ((-1450, 0, 330), -8, 0),
    'ue_c2_overview': ((-1650, -1350, 1250), -30, 38),
    'ue_c3_stage_oblique': look((-150, -1050, 420), (1210, 0, 450)),
    'ue_c4_gadget': look((350, 650, 330), (0, -720, 380)),
    'ue_c5_archive': look((350, -650, 330), (0, 720, 380)),
    'ue_c6_stage_back': look((1640, 620, 520), (1210, 0, 420)),
}
ues = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)
eas = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
LIB = getattr(unreal, 'RetroRenderEditorLibrary', None)
state = {'gen': None, 'wait': 0, 'h': None, 'busy': False, 'deadline': time.monotonic() + 1500, 'log': []}


def shaders():
    if LIB is None:
        yield 90
        return
    stable = 0
    while stable < 3:
        if LIB.get_remaining_shader_jobs() > 0:
            LIB.finish_shader_compilation()
            stable = 0
        else:
            stable += 1
        yield 5


def spawn(mesh, rel_loc, rel_rot, root):
    rel = unreal.Transform(unreal.Vector(*rel_loc), unreal.Rotator(pitch=rel_rot[0], yaw=rel_rot[1], roll=rel_rot[2]),
                           unreal.Vector(1, 1, 1))
    w = rel.multiply(root)
    a = eas.spawn_actor_from_class(unreal.StaticMeshActor, w.translation, w.rotation.rotator())
    a.static_mesh_component.set_static_mesh(unreal.load_asset(MESH + mesh))
    a.set_actor_label('TMP_Preview_' + mesh)
    state['log'].append([mesh, [round(v) for v in (w.translation.x, w.translation.y, w.translation.z)]])
    return a


def stage_scene():
    for a in eas.get_all_level_actors():
        lab = a.get_actor_label()
        if lab == 'Stage01_UIEntrance':
            for c in a.get_components_by_class(unreal.StaticMeshComponent):
                if c.get_name().startswith(('FrameMesh', 'PortalSurface')):
                    c.set_visibility(False)
        elif lab.startswith('LobbyArt_Hub3_') and 600 <= abs(a.get_actor_location().y) <= 800:
            a.set_is_temporarily_hidden_in_editor(True)
    for gate, (loc, yaw) in ROOTS.items():
        root = unreal.Transform(unreal.Vector(*loc), unreal.Rotator(roll=0, pitch=0, yaw=yaw), unreal.Vector(1, 1, 1))
        spawn('SM_HubGate_' + gate, (0, 0, 0), (0, 0, 0), root)
        g = BUILD['gates'][gate]
        for name, pr in g.get('parts_relative_to_gate', {}).items():
            spawn(name, pr['loc'], pr['rot_pyr'], root)
        for tag, arm in g.get('robot_arms', {}).items():
            for key, mesh in (('base', 'ArmBase'), ('upper', 'ArmUpper'), ('fore', 'ArmFore'), ('gripper', 'ArmGripper')):
                spawn('SM_HubGate_GadgetLab_' + mesh, arm['pivots'][key]['loc'], arm['pivots'][key]['rot_pyr'], root)


def run():
    os.makedirs(OUT, exist_ok=True)
    unreal.EditorLoadingAndSavingUtils.load_map(LEVEL)
    yield 60
    stage_scene()
    yield 60
    yield from shaders()
    world = ues.get_editor_world()
    for name, (loc, pitch, yaw) in CAMS.items():
        ues.set_level_viewport_camera_info(unreal.Vector(*loc), unreal.Rotator(roll=0.0, pitch=pitch, yaw=yaw))
        yield 30
        yield from shaders()
        unreal.SystemLibrary.execute_console_command(world, 'HighResShot 1600x900 filename=%s/%s.png' % (OUT, name))
        yield 40


def finish(err=None):
    if state['h'] is not None:
        unreal.unregister_slate_post_tick_callback(state['h'])
        state['h'] = None
    with open(os.path.join(OUT, 'capture_log.txt'), 'w') as f:
        f.write('level=%s\nerror=%s\nspawned=%s\n' % (LEVEL, err, json.dumps(state['log'])))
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
