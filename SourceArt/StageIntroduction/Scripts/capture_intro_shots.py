"""ステージ開始演出のカメラ構図を、Editor Viewportの固定カメラで撮影します（PIEなし・Assetは保存しません）。

  UnrealEditor.exe REBoarGetch.uproject -ExecutePythonScript=<this> -unattended -nosplash -RenderOffscreen -Windowed
    -ResX=1600 -ResY=900 -NoSound -IntroCapLevel=/Game/REBoarGetch/Levels/Stage01/L_Stage01

MapのAStageIntroductionCameraRigから全景（開始・終了）と特徴的な場所（各カットの中央）を、PlayerStartから転送カメラ
（Directorの既定値：後方460cm・右25度・高さ70cm、注視点は足元+95cm）を求めて撮ります。
Viewportの画角は既定の90度のままです（演出のFOV 54～74度より広く写ります）。EditorのアイコンやPlayerStartの旗も写ります。
出力: SourceArt/StageIntroduction/Screenshots/<Map名>/<カット>.png（git管理外）
"""
import math
import os
import time
import traceback
import unreal

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
ARGS = unreal.SystemLibrary.get_command_line().split()
LEVEL = next((t.split('=', 1)[1] for t in ARGS if t.startswith('-IntroCapLevel=')), '/Game/REBoarGetch/Levels/Stage01/L_Stage01')
OUT = os.path.join(ROOT, 'Screenshots', LEVEL.rsplit('/', 1)[-1]).replace('\\', '/')

# Directorの転送カメラの既定値（AStageIntroductionPresentationDirectorと同じ）。
TRANSFER = dict(focus_height=95.0, distance=460.0, height=70.0, yaw_offset=25.0)
CAPSULE_HALF_HEIGHT = 92.0

ues = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)
LIB = getattr(unreal, 'RetroRenderEditorLibrary', None)
state = {'gen': None, 'wait': 0, 'h': None, 'busy': False, 'deadline': time.monotonic() + 1200}


def look(loc, target):
    d = [target[i] - loc[i] for i in range(3)]
    yaw = math.degrees(math.atan2(d[1], d[0]))
    pitch = math.degrees(math.atan2(d[2], math.hypot(d[0], d[1])))
    return pitch, yaw


def lerp(a, b, t):
    return [a[i] + (b[i] - a[i]) * t for i in range(3)]


def v3(v):
    return [v.x, v.y, v.z]


def shot_pose(shot, alpha):
    loc = lerp(v3(shot.get_editor_property('start_location')), v3(shot.get_editor_property('end_location')), alpha)
    tgt = lerp(v3(shot.get_editor_property('start_look_at')), v3(shot.get_editor_property('end_look_at')), alpha)
    return loc, look(loc, tgt)


def cameras():
    actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors()
    cams = {}
    rig = next((a for a in actors if isinstance(a, unreal.StageIntroductionCameraRig)), None)
    if rig is not None:
        ov = rig.get_editor_property('overview_shot')
        cams['1_overview_start'] = shot_pose(ov, 0.0)
        cams['2_overview_end'] = shot_pose(ov, 1.0)
        for i, s in enumerate(rig.get_editor_property('landmark_shots')):
            cams['%d_landmark%d_mid' % (3 + i, i + 1)] = shot_pose(s, 0.5)
    start = next((a for a in actors if isinstance(a, unreal.PlayerStart)), None)
    if start is not None:
        p = v3(start.get_actor_location())
        yaw = start.get_actor_rotation().yaw
        focus = [p[0], p[1], p[2] - CAPSULE_HALF_HEIGHT + TRANSFER['focus_height']]
        back = math.radians(yaw + 180.0 + TRANSFER['yaw_offset'])
        loc = [focus[0] + math.cos(back) * TRANSFER['distance'], focus[1] + math.sin(back) * TRANSFER['distance'],
               focus[2] + TRANSFER['height']]
        cams['9_transfer_start'] = (loc, look(loc, focus))
    return cams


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
    for name, (loc, (pitch, yaw)) in sorted(cameras().items()):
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
