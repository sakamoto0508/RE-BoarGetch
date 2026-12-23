"""ガジェットギア版アミ（SK_NetGear）と既存アミ（mushitoriami）を L_Stage01 の見張り台に並べ、Editor Viewport の固定カメラで撮ります（PIEなし、Map は保存しない）。
  MSYS_NO_PATHCONV=1 bash Tools/Verification/run_ue_gui.sh "$PWD/SourceArt/NetGear/Scripts/capture_net_gear.py"
Writes SourceArt/NetGear/Screenshots/ue/<cam>.png and quits（終了時にSegfaultすることがあるが、PNGは書き出し済み）。

- BP_PlayerCharacter を 2 体置き、ゲームと同じ hand_r_net_socket（SnapToTargetNotIncludingScale）に
  Component Scale 0.63 のアミを付ける。左が新、右が旧。Tick しないので A ポーズのまま。
- 床置きの単体展示も新旧 2 本（同じ 0.63 倍）。
"""
import os, time, traceback, unreal

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(ROOT, 'Screenshots', 'ue').replace('\\', '/')
LEVEL = '/Game/REBoarGetch/Levels/Stage01/L_Stage01'
NEW = '/Game/REBoarGetch/Art/Meshes/NetGear/SK_NetGear'
OLD = '/Game/REBoarGetch/Art/Meshes/Net/mushitoriami'
PLAYER = '/Game/REBoarGetch/BP/Player/BP_PlayerCharacter.BP_PlayerCharacter_C'
SOCKET = 'hand_r_net_socket'
SCALE = 0.63
FLOOR = (3160.0, -1650.0, 390.0)   # 見張り台の床（Stage01_CoinSpawn_001 − 60cm）
PLAYERS = [(NEW, -1780.0), (OLD, -1560.0)]   # (mesh, Y)
CAMS = {  # name: (location, pitch, yaw)
    'n1_players_front': ((2760, -1670, 520), -6, 0),
    'n2_players_oblique': ((2880, -1960, 600), -14, 40),
    'n3_new_close': ((3010, -1830, 560), -8, 12),
    'n4_tps_back': ((3480, -1700, 610), -12, 180),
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


def spawn_net(path, loc, rot):
    a = eas.spawn_actor_from_class(unreal.SkeletalMeshActor, unreal.Vector(*loc), rot)
    c = a.skeletal_mesh_component
    sk = unreal.load_asset(path)
    c.set_skeletal_mesh_asset(sk) if hasattr(c, 'set_skeletal_mesh_asset') else c.set_skeletal_mesh(sk)
    c.set_relative_scale3d(unreal.Vector(SCALE, SCALE, SCALE))
    return a


def run():
    os.makedirs(OUT, exist_ok=True)
    unreal.EditorLoadingAndSavingUtils.load_map(LEVEL)
    yield 60
    cls = unreal.load_class(None, PLAYER)
    for path, y in PLAYERS:
        p = eas.spawn_actor_from_class(cls, unreal.Vector(FLOOR[0], y, FLOOR[2] + 90.0), unreal.Rotator(roll=0.0, pitch=0.0, yaw=180.0))
        mesh = p.get_components_by_class(unreal.SkeletalMeshComponent)[0]
        net = spawn_net(path, (FLOOR[0], y, FLOOR[2] + 90.0), unreal.Rotator(0, 0, 0))
        net.attach_to_component(mesh, SOCKET, unreal.AttachmentRule.SNAP_TO_TARGET, unreal.AttachmentRule.SNAP_TO_TARGET,
                                unreal.AttachmentRule.KEEP_WORLD, False)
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
