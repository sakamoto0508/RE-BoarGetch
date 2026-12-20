"""L_Stage01 をゲーム（-game）で開き、ボアレーダーを構えたまま、ボアとの位置関係を変えて頭上HUD・端末をUI込みで撮る。

capture_radar_presentation.sh が `-game -benchmark -fps=30` で開いて実行する。Map・アセット・セーブは保存しない。
- boar.Radar.DebugEquip / boar.Radar.DebugHold 1 で、通常と同じ使用開始の経路でレーダーを構える。
- ボアは CustomTimeDilation 0 で止め、プレイヤーを各状態の位置へ置く（無反応・弱・中・強）。カメラは通常のTPSのまま。
- 各状態で連続フレームを撮り、各フレームの表示用強度・発光・ビープ回数・HUDの描画位置・端末Materialの値をログに出す。
- 最後にジャンプ中と、ボタンを離した後（HUD非表示・端末が待機の発光）を撮る。
- 手元の端末は背後のカメラから画面が見えないため、カメラの右前に SM_BoarRadar の確認用の複製を置き、手元の端末と同じ
  Dynamic Material Instance（演出が毎フレーム書き換えるもの）を貼って画面を見せる。複製は撮影用で、ゲームには無い。
出力: SourceArt/Radar/Preview/ingame/<state>_<nn>.png（Preview/ はGit管理外）、ログは [RadarCapture]。
"""
import math
import os
import time
import traceback

import unreal

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(ROOT, 'Preview', 'ingame').replace(os.sep, '/')
L = unreal.BoarUIAuthoringLibrary
INTRO_TICKS = 450
SETTLE_TICKS = 75
DEADLINE_SECONDS = 1300
# (状態, ボアからの距離cm, プレイヤーの正面とボアの方向の角度°, 撮るフレーム数)
# 探知距離80m（BP_BoarRadarGadget）での弱・中・強。狙った1頭以外は非表示にして強度を決め、無反応は全頭を非表示にして撮る。
STATES = [('none', None, 0.0, 30), ('weak', 4500.0, 95.0, 40), ('mid', 3600.0, 0.0, 30), ('strong', 300.0, 0.0, 24)]


def current_world():
    for w in unreal.ObjectIterator(unreal.World):
        if w.get_outer() is not None and unreal.GameplayStatics.get_all_actors_of_class(w, unreal.PlayerController):
            return w
    return None


def command(text):
    unreal.SystemLibrary.execute_console_command(current_world(), text)


def log(text):
    unreal.log_warning('[RadarCapture] ' + text)


def ground(world, x, y, z, ignore):
    hit = unreal.SystemLibrary.line_trace_single(world, unreal.Vector(x, y, z + 5000.0), unreal.Vector(x, y, z - 5000.0),
                                                 unreal.TraceTypeQuery.TRACE_TYPE_QUERY1, False, ignore,
                                                 unreal.DrawDebugTrace.NONE, True)
    if hit is None:
        return None
    t = hit.to_tuple()
    return t[4] if t[0] else None


def place(world, pawn, controller, location, yaw):
    pawn.set_actor_location(location + unreal.Vector(0, 0, 100.0), False, True)
    pawn.set_actor_rotation(unreal.Rotator(roll=0.0, pitch=0.0, yaw=yaw), True)
    controller.set_control_rotation(unreal.Rotator(roll=0.0, pitch=-12.0, yaw=yaw))


def terminal_values(pawn):
    gadgets = pawn.get_component_by_class(unreal.GadgetComponent)
    radar = gadgets.get_current_gadget() if gadgets else None
    if radar is None:
        return 'no radar'
    mesh = radar.get_component_by_class(unreal.StaticMeshComponent)
    out = []
    for slot in ('Screen', 'Glow'):
        mat = mesh.get_material(mesh.get_material_index(slot))
        get = mat.get_scalar_parameter_value
        out.append('%s(sig=%.2f pulse=%.2f int=%.2f)' % (slot, get('SignalStrength'), get('PulseIntensity'), get('EmissiveIntensity')))
    return ' '.join(out)


def make_replica(world, pawn):
    """手元の端末と同じMIDを貼った確認用の複製（撮影専用）。"""
    radar = pawn.get_component_by_class(unreal.GadgetComponent).get_current_gadget()
    source = radar.get_component_by_class(unreal.StaticMeshComponent)
    # Pythonからは-gameでActorを生成できないため、開発用のsummonで置く。
    command('EnableCheats')
    command('summon StaticMeshActor')
    actors = unreal.GameplayStatics.get_all_actors_of_class(world, unreal.StaticMeshActor)
    actor = [a for a in actors if a.static_mesh_component.static_mesh is None][-1]
    mesh = actor.static_mesh_component
    mesh.set_mobility(unreal.ComponentMobility.MOVABLE)
    mesh.set_static_mesh(source.static_mesh)
    mesh.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
    for i in range(source.get_num_materials()):
        mesh.set_material(i, source.get_material(i))
    return actor


def place_replica(world, replica):
    if replica is None:
        return
    cam = unreal.GameplayStatics.get_player_camera_manager(world, 0)
    loc, rot = cam.get_camera_location(), cam.get_camera_rotation()
    fwd = rot.get_forward_vector()
    right = rot.get_right_vector()
    # モニター（-X側の40°の斜面）をカメラへ向ける：Yawはカメラと同じ、機首を30°上げる。
    replica.set_actor_location_and_rotation(loc + fwd * 115.0 + right * 42.0 - unreal.Vector(0, 0, 22.0),
                                            unreal.Rotator(roll=0.0, pitch=30.0, yaw=rot.yaw), False, True)


REPLICA = {'actor': None}


def snap(name, world, pawn, presentation):
    place_replica(world, REPLICA['actor'])
    path = '%s/%s.png' % (OUT, name)
    while not L.request_verification_screenshot(path, True):
        yield 1
    radar = pawn.get_component_by_class(unreal.GadgetComponent).get_current_gadget()
    sig = radar.get_signal_strength() if isinstance(radar, unreal.BoarRadarGadget) else -1.0
    pos = presentation.get_waveform_panel_position()
    log('shot %s radar=%.3f target=%s display=%.3f flash=%.2f beeps=%d hud=%s at (%.0f, %.0f) %s' % (
        name, sig, radar.has_detected_target() if sig >= 0 else '-', presentation.get_display_strength(),
        presentation.get_flash(), presentation.get_beep_count(), presentation.was_waveform_drawn(), pos.x, pos.y,
        terminal_values(pawn)))
    yield 1


def run():
    os.makedirs(OUT, exist_ok=True)
    for f in os.listdir(OUT):
        os.remove(os.path.join(OUT, f))
    while current_world() is None or current_world().get_name() != 'L_Stage01':
        yield 1
    yield INTRO_TICKS
    w = current_world()
    controller = unreal.GameplayStatics.get_player_controller(w, 0)
    pawn = unreal.GameplayStatics.get_player_pawn(w, 0)
    presentation = controller.get_editor_property('radar_presentation')
    boars = unreal.GameplayStatics.get_all_actors_of_class(w, unreal.BoarBase)
    assert boars, 'no boars'
    for b in boars:
        b.set_editor_property('custom_time_dilation', 0.0)
    log('boars %d viewport scale %.3f' % (len(boars), unreal.WidgetLayoutLibrary.get_viewport_scale(w)))

    command('boar.Radar.DebugEquip')
    yield 5
    log('equipped %s active=%s %s' % (pawn.get_component_by_class(unreal.GadgetComponent).get_current_gadget().get_name(),
                                       presentation.is_presentation_active(), terminal_values(pawn)))
    REPLICA['actor'] = make_replica(w, pawn)
    yield from snap('equipped_idle', w, pawn, presentation)
    command('boar.Radar.DebugHold 1')
    yield 3

    target = boars[0]
    for label, dist, angle, frames in STATES:
        for b in boars:
            b.set_actor_hidden_in_game(dist is None or b != target)
        if dist is None:
            place(w, pawn, controller, pawn.get_actor_location(), controller.get_control_rotation().yaw)
        else:
            t = target.get_actor_location()
            # ボアから見て -X 側に立ち、ボアの方向から angle 度だけ向きを外す。
            loc = ground(w, t.x - dist, t.y, t.z, [pawn, target])
            assert loc, 'no ground near boar'
            place(w, pawn, controller, loc, angle)
        yield SETTLE_TICKS
        for i in range(frames):
            yield from snap('%s_%02d' % (label, i), w, pawn, presentation)

    # 中程度の反応でジャンプ・二段ジャンプしても頭上へ付いてくるか。
    t = target.get_actor_location()
    place(w, pawn, controller, ground(w, t.x - 1500.0, t.y, t.z, [pawn, target]), 0.0)
    yield SETTLE_TICKS
    pawn.jump()
    for i in range(24):
        if i == 8:
            pawn.stop_jumping()
        if i == 10:
            pawn.jump()
        yield from snap('jump_%02d' % i, w, pawn, presentation)
    pawn.stop_jumping()
    yield 30

    command('boar.Radar.DebugHold 0')
    yield 3
    log('released active=%s hud=%s %s' % (presentation.is_presentation_active(), presentation.was_waveform_drawn(), terminal_values(pawn)))
    yield from snap('released', w, pawn, presentation)
    log('COMPLETE')


state = {'gen': run(), 'wait': 0, 'busy': False, 'deadline': time.monotonic() + DEADLINE_SECONDS}


def finish(err=None):
    unreal.unregister_slate_post_tick_callback(state['h'])
    if err:
        unreal.log_error('[RadarCapture] ' + err)
    command('quit')


def tick(_dt):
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


state['h'] = unreal.register_slate_post_tick_callback(tick)
