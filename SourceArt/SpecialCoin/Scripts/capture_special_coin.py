"""特別コインをL_Stage01の配置候補（見張り台）に仮置きし、Editor Viewportの固定カメラで撮ります（PIEなし、Assetは保存しない）。
UnrealEditor.exe REBoarGetch.uproject -ExecutePythonScript=<this> -unattended -nosplash -RenderOffscreen -Windowed -ResX=1600 -ResY=900 -NoSound
Writes SourceArt/SpecialCoin/Screenshots/ue/<cam>.png and quits（終了時にSegfaultすることがあるが、PNGは書き出し済み）。

左：待機の見た目、右：取得演出の白金色の発光が最大の時（Custom Primitive Data 0 = 1）。Editor上ではTickしないので回転・浮遊は止まった状態。
"""
import os, time, traceback, unreal

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(ROOT, 'Screenshots', 'ue').replace('\\', '/')
LEVEL = '/Game/REBoarGetch/Levels/Stage01/L_Stage01'
COIN = (3160.0, -1650.0, 450.0)   # Stage01_CoinSpawn_001（見張り台の床＋60cm）
GLOW_OFFSET_Y = 70.0              # 比較用に発光状態のコインを並べる距離（cm）
CAMS = {  # name: (location, pitch, yaw)
    'u1_front_close': ((3030, -1615, 458), -2, 0),
    'u2_oblique_close': ((3060, -1730, 500), -18, 40),
    'u3_tower_context': ((2650, -1650, 720), -22, 0),
    'u4_player_height': ((2850, -1450, 420), 4, -32),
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
    cls = unreal.load_class(None, '/Game/REBoarGetch/BP/SpecialCoin/BP_SpecialCoin.BP_SpecialCoin_C')
    rot = unreal.Rotator(roll=0.0, pitch=0.0, yaw=180.0)
    eas.spawn_actor_from_class(cls, unreal.Vector(*COIN), rot)
    lit = eas.spawn_actor_from_class(cls, unreal.Vector(COIN[0], COIN[1] + GLOW_OFFSET_Y, COIN[2]), rot)
    for c in lit.get_components_by_class(unreal.StaticMeshComponent):
        c.set_custom_primitive_data_float(0, 1.0)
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
