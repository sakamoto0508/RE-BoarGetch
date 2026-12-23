"""ボアレーダーとアミの持ち位置（hand_r_net_socket への取り付け）を、UE上の実アセットで固定カメラから撮ります（PIEなし、Map は保存しない）。
  MSYS_NO_PATHCONV=1 bash Tools/Verification/run_ue_gui.sh "$PWD/SourceArt/Radar/Scripts/capture_radar_anims.py"
Writes SourceArt/Radar/Screenshots/ue_anim/<shot>_<cam>.png and quits（終了時にSegfaultすることがあるが、PNGは書き出し済み）。

L_Stage01 の見張り台に BP_PlayerCharacter を置き、実際の装備と同じ規則（hand_r_net_socket へ位置・回転を合わせ、
スケールはワールドのまま）で BP_BoarRadarGadget / BP_NetGadget を付けます。
姿勢は Editor の World で動く ABP_Player の Idle です（単一アニメーション再生へ切り替えても Editor の World では反映されなかった）。
Raise・Hold・Lower の姿勢は build_radar_anims.py の画像・動画で確かめ、移動との重ね合わせは PIE で確かめてください。
"""
import os, time, traceback, unreal

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(ROOT, 'Screenshots', 'ue_anim').replace('\\', '/')
LEVEL = '/Game/REBoarGetch/Levels/Stage01/L_Stage01'
PLAYER = '/Game/REBoarGetch/BP/Player/BP_PlayerCharacter.BP_PlayerCharacter_C'
RADAR = '/Game/REBoarGetch/BP/Gadget/BP_BoarRadarGadget.BP_BoarRadarGadget_C'
NET = '/Game/REBoarGetch/BP/Gadget/BP_NetGadget.BP_NetGadget_C'
SOCKET = 'hand_r_net_socket'
P = (3160.0, -1650.0, 480.0)   # 見張り台の床 + Capsule の半分。プレイヤーは -X を向く（yaw 180）
CAMS = {  # name: (offset from P, pitch, yaw)
    'front34': ((-150, -100, 40), -10, 33.7),
    'side': ((0, -200, 20), -4, 90),
    'tps': ((260, 30, 130), -18, 180),
}
SHOTS = [  # name, gadget, cams
    ('radar_equip_idle', RADAR, ('front34', 'side', 'tps')),
    ('net_idle', NET, ('front34', 'side')),
]

ues = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)
eas = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
LIB = getattr(unreal, 'RetroRenderEditorLibrary', None)
state = {'gen': None, 'wait': 0, 'h': None, 'busy': False, 'deadline': time.monotonic() + 1500, 'log': []}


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
    player = eas.spawn_actor_from_class(unreal.load_class(None, PLAYER), unreal.Vector(*P), unreal.Rotator(roll=0.0, pitch=0.0, yaw=180.0))
    mesh = player.get_component_by_class(unreal.SkeletalMeshComponent)
    mesh.set_update_animation_in_editor(True)
    gadget = None
    world = ues.get_editor_world()
    for name, gadget_cls, cams in SHOTS:
        if gadget is not None:
            gadget.destroy_actor()
        gadget = eas.spawn_actor_from_class(unreal.load_class(None, gadget_cls), unreal.Vector(*P))
        # 実際の装備（UGadgetComponent::EquipGadget）と同じ SnapToTargetNotIncludingScale
        gadget.attach_to_component(mesh, SOCKET, unreal.AttachmentRule.SNAP_TO_TARGET, unreal.AttachmentRule.SNAP_TO_TARGET,
                                   unreal.AttachmentRule.KEEP_WORLD, False)
        yield 20
        yield from shaders()
        state['log'].append('%s gadget=%s' % (name, gadget_cls.split('.')[-1]))
        for cam in cams:
            off, pitch, yaw = CAMS[cam]
            ues.set_level_viewport_camera_info(unreal.Vector(P[0] + off[0], P[1] + off[1], P[2] + off[2]),
                                               unreal.Rotator(roll=0.0, pitch=pitch, yaw=yaw))
            yield 20
            unreal.SystemLibrary.execute_console_command(world, 'HighResShot 1280x960 filename=%s/%s_%s.png' % (OUT, name, cam))
            yield 30


def finish(err=None):
    if state['h'] is not None:
        unreal.unregister_slate_post_tick_callback(state['h'])
        state['h'] = None
    with open(os.path.join(OUT, 'capture_log.txt'), 'w') as f:
        f.write('level=%s\nerror=%s\n%s\n' % (LEVEL, err, '\n'.join(state['log'])))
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
