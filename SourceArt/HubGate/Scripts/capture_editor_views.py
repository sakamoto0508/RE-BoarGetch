"""Editor-viewport screenshots from fixed cameras (no PIE). Saves no assets.
UnrealEditor.exe REBoarGetch.uproject -ExecutePythonScript=<this> -unattended -nosplash -RenderOffscreen -Windowed
  -ResX=1600 -ResY=900 -NoSound -HubCapLevel=/Game/Level/L_Lobby_Redesign -HubCapTag=before [-HubCapSet=portal]
Writes SourceArt/HubGate/Screenshots/artpass/<tag>/<cam>.png and quits."""
import os, time, traceback, unreal

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
args = unreal.SystemLibrary.get_command_line().split()
arg = lambda k, d: next((t.split('=', 1)[1] for t in args if t.startswith('-' + k + '=')), d)
LEVEL, TAG = arg('HubCapLevel', '/Game/Level/L_Lobby_Redesign'), arg('HubCapTag', 'before')
OUT = os.path.join(ROOT, 'Screenshots', 'artpass', TAG).replace('\\', '/')
CAMS = {  # name: (location, pitch, yaw)
    'c1_start': ((-1450, 0, 330), -8, 0),
    'c2_left': ((250, 450, 380), -10, -90),
    'c3_right': ((250, -450, 380), -10, 90),
    'c4_gate_oblique': ((-250, -1150, 420), -4, 40),
    'c5_back': ((800, 0, 400), -10, 180),
    'c6_overview': ((-1650, -1350, 1250), -30, 38),
}
PORTAL_CAMS = {  # -HubCapSet=portal: close views of the three gate portals
    'p1_stage_front': ((350, 0, 330), 5, 0),
    'p2_stage_oblique': ((550, -620, 300), 6, 40),
    'p3_gadget': ((0, -380, 300), 6, -90),
    'p4_archive_oblique': ((380, 480, 300), 6, 115),
}
if arg('HubCapSet', 'room') == 'portal':
    CAMS = PORTAL_CAMS
ues = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)
LIB = getattr(unreal, 'RetroRenderEditorLibrary', None)
state = {'gen': None, 'wait': 0, 'h': None, 'busy': False, 'deadline': time.monotonic() + 1200}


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


def run():
    os.makedirs(OUT, exist_ok=True)
    unreal.EditorLoadingAndSavingUtils.load_map(LEVEL)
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
        f.write('level=%s\nerror=%s\n' % (LEVEL, err))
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
