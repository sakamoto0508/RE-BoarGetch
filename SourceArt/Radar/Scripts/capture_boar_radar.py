"""ボアレーダー本体（SM_BoarRadar）を L_Stage01 の見張り台に仮置きし、Editor Viewport の固定カメラで撮ります（PIEなし、Map は保存しない）。
  MSYS_NO_PATHCONV=1 bash Tools/Verification/run_ue_gui.sh "$PWD/SourceArt/Radar/Scripts/capture_boar_radar.py"
Writes SourceArt/Radar/Screenshots/ue/<cam>.png and quits（終了時にSegfaultすることがあるが、PNGは書き出し済み）。

左: センサー側をカメラへ、中央: モニター側をカメラへ、右: 大きさ比較用に BP_PlayerCharacter（Tick しないので A ポーズのまま）。
発光は静止表示（M_BoarRadarSignal は Time 未使用）。
"""
import os, time, traceback, unreal

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(ROOT, 'Screenshots', 'ue').replace('\\', '/')
LEVEL = '/Game/REBoarGetch/Levels/Stage01/L_Stage01'
MESH = '/Game/REBoarGetch/Art/Meshes/BoarRadar/SM_BoarRadar'
PLAYER = '/Game/REBoarGetch/BP/Player/BP_PlayerCharacter.BP_PlayerCharacter_C'
FLOOR = (3160.0, -1650.0, 390.0)   # 見張り台の床（Stage01_CoinSpawn_001 − 60cm）
RADARS = [(-1800.0, 180.0), (-1720.0, 0.0)]   # (Y, yaw)。グリップ保持点を床 +110cm（手の高さ）に置く
CAMS = {  # name: (location, pitch, yaw)
    'r1_front_close': ((3030, -1760, 510), -4, 0),
    'r2_oblique_close': ((3060, -1880, 560), -18, 40),
    'r3_with_player': ((2860, -1690, 520), -4, 0),
    'r4_tps_distance': ((2830, -1720, 600), -12, 0),
}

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
    sm = unreal.load_asset(MESH)
    for y, yaw in RADARS:
        a = eas.spawn_actor_from_class(unreal.StaticMeshActor, unreal.Vector(FLOOR[0], y, FLOOR[2] + 110.0),
                                       unreal.Rotator(roll=0.0, pitch=0.0, yaw=yaw))
        a.static_mesh_component.set_static_mesh(sm)
    cls = unreal.load_class(None, PLAYER)
    eas.spawn_actor_from_class(cls, unreal.Vector(FLOOR[0], -1600.0, FLOOR[2] + 90.0), unreal.Rotator(roll=0.0, pitch=0.0, yaw=180.0))
    yield 30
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
