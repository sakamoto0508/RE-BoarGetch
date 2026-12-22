"""研究所の展示台のホログラムを、エディタのビューポートから固定カメラで撮影します（PIEなし、アセットは保存しません）。
UnrealEditor.exe REBoarGetch.uproject -ExecutePythonScript=<this> -unattended -nosplash -RenderOffscreen -Windowed -ResX=1600 -ResY=900 -NoSound
  [-HoloCapTag=<name>] [-HoloCapOnly=01,04] [-HoloCapScalar=Opacity:0.8,Brightness:2]（MI_GadgetHologramの値をこの撮影の間だけ変える。保存しない）
Widgetの文字はエディタの撮影では描かれません（設備名表示はどれも濃い板だけになる）。名前の文字はPIEで確認します。
展示Actorのエディタ確認用の値（PreviewGadget・PreviewFormProgress・PreviewFade）で各状態を作ります（ゲームでは試用対象から決まります）。
出力: Saved/Verification/GadgetHologram/<tag>/<shot>.png。撮影後に終了します（終了時のクラッシュは既知、PNGは有効）。
"""
import os
import time
import traceback
import unreal

ROOT = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())
args = unreal.SystemLibrary.get_command_line().split()
arg = lambda k, d: next((t.split('=', 1)[1] for t in args if t.startswith('-' + k + '=')), d)
TAG = arg('HoloCapTag', 'shots')
ONLY = [x for x in arg('HoloCapOnly', '').split(',') if x]
LEVEL = '/Game/REBoarGetch/Levels/GadgetLab/L_GadgetLab_Redesign_ArtPass'
OUT = os.path.join(ROOT, 'Saved', 'Verification', 'GadgetHologram', TAG).replace('\\', '/')
NET = '/Game/REBoarGetch/BP/Gadget/BP_NetGadget.BP_NetGadget_C'
RADAR = '/Game/REBoarGetch/BP/Gadget/BP_BoarRadarGadget.BP_BoarRadarGadget_C'
CAMS = {  # name: (location, pitch, yaw)
    'player': ((-760, 0, 270), -2, 0),        # 入口側から近づいたときの三人称カメラの高さ
    'close': ((-330, -250, 300), -6, 37),     # 展示台のそば
    'side': ((0, -520, 300), -4, 90),         # 横から（回転中心・めり込みの確認）
    'wide': ((-1350, 0, 420), -9, 0),         # 入口から研究所全体
    'sign': ((-330, 0, 330), 6, 0),           # 名前表示の正面
}
# name, カメラ, ガジェット（None=未選択）, 形成(0..1), 消去(1..0)
SHOTS = [
    ('01_net_player', 'player', NET, 1.0, 1.0),
    ('02_net_close', 'close', NET, 1.0, 1.0),
    ('03_radar_player', 'player', RADAR, 1.0, 1.0),
    ('04_radar_close', 'close', RADAR, 1.0, 1.0),
    ('05_radar_side', 'side', RADAR, 1.0, 1.0),
    ('06_net_side', 'side', NET, 1.0, 1.0),
    ('07_switch_a_dissolve', 'close', NET, 1.0, 0.5),
    ('08_switch_b_form_30', 'close', RADAR, 0.3, 1.0),
    ('09_switch_c_form_70', 'close', RADAR, 0.7, 1.0),
    ('10_none_player', 'player', None, 1.0, 1.0),
    ('11_wide_radar', 'wide', RADAR, 1.0, 1.0),
    ('12_sign_radar', 'sign', RADAR, 1.0, 1.0),
]
ues = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)
eas = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
LIB = getattr(unreal, 'RetroRenderEditorLibrary', None)
state = {'gen': None, 'wait': 0, 'h': None, 'busy': False, 'deadline': time.monotonic() + 1200, 'log': []}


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


def stand_in():
    """研究ステーションの展示（Child Actor）と同じ位置に、撮影用の展示Actorを置きます（保存しません）。"""
    placed = [a for a in eas.get_all_level_actors() if isinstance(a, unreal.BoarGadgetHologramDisplay)]
    if not placed:
        raise RuntimeError('no hologram display in the level')
    src = placed[0]
    src.set_is_temporarily_hidden_in_editor(True)
    for a in eas.get_all_level_actors():
        if isinstance(a, unreal.FacilitySign) and a.get_attach_parent_actor() == src:
            a.set_is_temporarily_hidden_in_editor(True)
    return eas.spawn_actor_from_class(src.get_class(), src.get_actor_location(), src.get_actor_rotation())


def run():
    os.makedirs(OUT, exist_ok=True)
    unreal.EditorLoadingAndSavingUtils.load_map(LEVEL)
    yield 60
    yield from shaders()
    world = ues.get_editor_world()
    # 実行時に差し替えたMaterialは、PSOの準備が終わるまで描かれないことがある（撮影では待たずに描く）。
    unreal.SystemLibrary.execute_console_command(world, 'r.PSOPrecache.ProxyCreationWhenPSOReady 0')
    # 見た目の調整用：MIの値をこの撮影の間だけ変える（保存しない）。
    for kv in [x for x in arg('HoloCapScalar', '').split(',') if x]:
        k, v = kv.split(':')
        mi = unreal.load_asset('/Game/REBoarGetch/Art/VFX/GadgetHologram/MI_GadgetHologram')
        unreal.MaterialEditingLibrary.set_material_instance_scalar_parameter_value(mi, k, float(v))
        unreal.MaterialEditingLibrary.update_material_instance(mi)
    d = stand_in()
    for name, cam, gadget, form, fade in SHOTS:
        if ONLY and not any(name.startswith(o) for o in ONLY):
            continue
        d.set_editor_property('preview_gadget', unreal.load_class(None, gadget) if gadget else None)
        d.set_editor_property('preview_form_progress', form)
        d.set_editor_property('preview_fade', fade)
        loc, pitch, yaw = CAMS[cam]
        ues.set_level_viewport_camera_info(unreal.Vector(*loc), unreal.Rotator(roll=0.0, pitch=pitch, yaw=yaw))
        yield 90
        yield from shaders()
        unreal.SystemLibrary.execute_console_command(world, 'HighResShot 1600x900 filename=%s/%s.png' % (OUT, name))
        state['log'].append('%s shown=%s' % (name, [c.get_name() for c in d.get_components_by_class(unreal.MeshComponent) if c.is_visible()]))
        yield 40


def finish(err=None):
    if state['h'] is not None:
        unreal.unregister_slate_post_tick_callback(state['h'])
        state['h'] = None
    with open(os.path.join(OUT, 'capture_log.txt'), 'w') as f:
        f.write('shots=%s\nerror=%s\n' % (state['log'], err))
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
