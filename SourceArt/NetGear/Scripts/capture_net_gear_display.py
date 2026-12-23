"""ガジェットエリアの展示 BP_Display_Net（SK_NetGear に差し替え済み）を Editor Viewport の固定カメラで撮る（PIE なし、Map は保存しない）。
  MSYS_NO_PATHCONV=1 bash Tools/Verification/run_ue_gui.sh "$PWD/SourceArt/NetGear/Scripts/capture_net_gear_display.py"
Writes SourceArt/NetGear/Screenshots/ue/display_<n>_<dir>.png
"""
import os, math, time, traceback, unreal

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(ROOT, 'Screenshots', 'ue').replace('\\', '/')
LEVEL = '/Game/REBoarGetch/Levels/GadgetLab/L_GadgetLab_Redesign_ArtPass'
DISPLAY = '/Game/REBoarGetch/BP/Lobby/BP_Display_Net.BP_Display_Net_C'
DIRS = {'a': 0, 'b': 90, 'c': 180, 'd': 270}

ues = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)
eas = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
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
    cls = unreal.load_class(None, DISPLAY)
    shots = []
    for i, a in enumerate([a for a in eas.get_all_level_actors() if a.get_class() == cls]):
        o, e = a.get_actor_bounds(False)
        dist = max(e.x, e.y, e.z) * 3.2 + 60
        for k, yaw in DIRS.items():
            r = math.radians(yaw)
            loc = unreal.Vector(o.x - math.cos(r) * dist, o.y - math.sin(r) * dist, o.z + dist * 0.25)
            shots.append(('display_%d_%s' % (i, k), loc, unreal.Rotator(roll=0.0, pitch=-12.0, yaw=float(yaw))))
    world = ues.get_editor_world()
    for name, loc, rot in shots:
        ues.set_level_viewport_camera_info(loc, rot)
        yield 30
        yield from shaders()
        unreal.SystemLibrary.execute_console_command(world, 'HighResShot 1280x720 filename=%s/%s.png' % (OUT, name))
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
