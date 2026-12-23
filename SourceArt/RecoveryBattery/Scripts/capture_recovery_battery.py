"""ミニバッテリーセル（発光3案）を L_Stage01 の見張り台（特別コインの配置場所）に仮置きし、Editor Viewport の固定カメラで撮ります（PIEなし、Map は保存しない）。
UnrealEditor.exe REBoarGetch.uproject -ExecutePythonScript=<this> -unattended -nosplash -RenderOffscreen -Windowed -ResX=1600 -ResY=900 -NoSound
Writes SourceArt/RecoveryBattery/Screenshots/ue/<cam>.png and quits（終了時にSegfaultすることがあるが、PNGは書き出し済み）。

左から 通常版・緑強め・シアン強め、右端に比較用の BP_SpecialCoin。Editor 上では Tick しないので回転・浮遊は止まった状態。
"""
import os, time, traceback, unreal

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(ROOT, 'Screenshots', 'ue').replace('\\', '/')
LEVEL = '/Game/REBoarGetch/Levels/Stage01/L_Stage01'
ART = '/Game/REBoarGetch/Art/Meshes/RecoveryBattery/'
COIN = (3160.0, -1650.0, 450.0)   # Stage01_CoinSpawn_001（見張り台の床＋60cm）
BATTERIES = [('Glow', -1830.0), ('Glow_Green', -1770.0), ('Glow_Cyan', -1710.0)]   # (MI, Y)。高さはコインと同じ
CAMS = {  # name: (location, pitch, yaw)
    'b1_front_close': ((2990, -1740, 470), -4, 0),
    'b2_oblique_close': ((3020, -1880, 520), -18, 40),
    'b3_tower_context': ((2650, -1740, 720), -22, 0),
    'b4_player_height': ((2850, -1520, 420), 4, -40),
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
    sm = unreal.load_asset(ART + 'SM_RecoveryBatteryCell')
    for mi, y in BATTERIES:
        a = eas.spawn_actor_from_class(unreal.StaticMeshActor, unreal.Vector(COIN[0], y, COIN[2]),
                                       unreal.Rotator(roll=0.0, pitch=0.0, yaw=-25.0))
        c = a.static_mesh_component
        c.set_static_mesh(sm)
        c.set_material(3, unreal.load_asset(ART + 'MI_RecoveryBatteryCell_' + mi))
    cls = unreal.load_class(None, '/Game/REBoarGetch/BP/SpecialCoin/BP_SpecialCoin.BP_SpecialCoin_C')
    eas.spawn_actor_from_class(cls, unreal.Vector(*COIN), unreal.Rotator(roll=0.0, pitch=0.0, yaw=180.0))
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
