"""L_Stage01 をゲーム（-game）で開き、ガジェットの実演を連番PNGに撮る。

  Net        アミを振ってイノシシを捕まえる（UIなし）。
  BoarRadar  イノシシに背を向けた弱い反応から、向き直って強く反応するまで（UIは頭上の波形だけ残す）。

capture_gadget_preview.sh が `-game -benchmark -fps=60` で開いて実行する。Map・アセット・セーブは保存しない。
使用開始は通常の入力と同じ経路（boar.Radar.DebugHold：手に持っているガジェットの使用ボタン）を通すので、
振り・捕獲・演出は実際のゲームのまま。カメラも通常のTPSのまま、横から見える向きへ回すだけ。
出力: SourceArt/GadgetPreview/Preview/<GadgetId>/<nn>.png、ログは [GadgetPreview]。
"""
import math
import os
import re
import time
import traceback

import unreal

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
L = unreal.BoarUIAuthoringLibrary
CLASSES = {'Net': '/Game/REBoarGetch/BP/Gadget/BP_NetGadget.BP_NetGadget_C',
           'BoarRadar': '/Game/REBoarGetch/BP/Gadget/BP_BoarRadarGadget.BP_BoarRadarGadget_C'}
INTRO_TICKS = 420
SETTLE_TICKS = 60
STEP = 5            # 60fpsの5フレームごと＝12fps
SHOTS = 64          # 約5.3秒
SWING_SHOT = 14     # この枚数だけ構えを見せてから振る
PIXEL_ROWS = 360.0  # レトロ描画の縦の画素数。1コマ180行へ縮めても形が潰れないよう、ゲーム中より細かくする
BOAR_HALF_HEIGHT = 58.0
BOAR_YAW = 125.0     # カメラとプレイヤーの間へ顔を向ける
DEADLINE_SECONDS = 1100
# GadgetId -> (プレイヤーの向きに対するカメラのYaw、カメラのPitch、イノシシまでの距離cm)
TAKES = {'Net': (-60.0, -12.0, 130.0), 'BoarRadar': (-60.0, -12.0, 360.0)}
# レーダー：歩きながら向きを変え始める・終える枚数、歩き終える枚数、移動入力の強さ、始めの向き（0°がイノシシの正面）。
RADAR_TURN = (14, 30)
RADAR_WALK_END = 33
RADAR_WALK_INPUT = 0.45
RADAR_START_OFFSET = (-30.0, 110.0)   # 小さく回り込んだ終わりに PLAYER_SPOT の近くへ着くための、始めの位置のずれ
RADAR_BOAR_OFFSET_Y = -70.0           # 歩き終えた位置の真正面へイノシシを置くためのずれ
RADAR_START_YAW = -150.0
WAVEFORM_SCALE = 2.2
PLAYER_SPOT = (935.0, -520.0)   # 開けた草地。背景に木と柵が入り、カメラが何にも当たらない場所


def current_world():
    for w in unreal.ObjectIterator(unreal.World):
        if w.get_outer() is not None and unreal.GameplayStatics.get_all_actors_of_class(w, unreal.PlayerController):
            return w
    return None


def command(text):
    unreal.SystemLibrary.execute_console_command(current_world(), text)


def log(text):
    unreal.log_warning('[GadgetPreview] ' + text)


def ground(world, x, y, z, ignore):
    hit = unreal.SystemLibrary.line_trace_single(world, unreal.Vector(x, y, z + 300.0), unreal.Vector(x, y, z - 3000.0),
                                                 unreal.TraceTypeQuery.TRACE_TYPE_QUERY1, False, ignore,
                                                 unreal.DrawDebugTrace.NONE, True)
    t = hit.to_tuple() if hit else None
    return t[4] if t and t[0] else None


def facing(name, i):
    """i枚目でのプレイヤーの向き。レーダーはイノシシに背を向けた所から、なめらかに向き直る。"""
    if name != 'BoarRadar':
        return 0.0
    a = min(max((i - RADAR_TURN[0]) / float(RADAR_TURN[1] - RADAR_TURN[0]), 0.0), 1.0)
    return RADAR_START_YAW * (1.0 - a * a * (3.0 - 2.0 * a))


def enlarge_waveform():
    """小さな映像でも読めるよう、撮影するゲームの中だけで頭上の波形を大きくする（アセットは保存しない）。"""
    data = unreal.load_asset('/Game/REBoarGetch/DataAssets/Gadget/DA_BoarRadarPresentation')
    size = data.get_editor_property('waveform_size')
    data.set_editor_property('waveform_size', unreal.Vector2D(size.x * WAVEFORM_SCALE, size.y * WAVEFORM_SCALE))
    for key in ('line_thickness', 'glow_thickness', 'corner_radius'):
        data.set_editor_property(key, data.get_editor_property(key) * WAVEFORM_SCALE)


def hide_other_widgets(world):
    """頭上の波形以外のUI（体力・捕獲数・装備など）を、撮影の間だけ透明にする。"""
    for u in unreal.ObjectIterator(unreal.UserWidget):
        if u.get_world() == world and u.is_in_viewport() and not isinstance(u, unreal.BoarRadarWaveformWidget):
            u.set_render_opacity(0.0)


def shoot_take(world, controller, pawn, boar, others, name, yaw, pitch, dist):
    out = os.path.join(ROOT, 'Preview', name)
    os.makedirs(out, exist_ok=True)
    for f in os.listdir(out):
        os.remove(os.path.join(out, f))
    for b in others:
        b.set_actor_hidden_in_game(b != boar)
    spot = ground(world, PLAYER_SPOT[0], PLAYER_SPOT[1], 100.0, [pawn] + others)
    boar_y = PLAYER_SPOT[1] + (RADAR_BOAR_OFFSET_Y if name == 'BoarRadar' else 0.0)
    boar_spot = ground(world, PLAYER_SPOT[0] + dist, boar_y, 100.0, [pawn] + others)
    assert spot and boar_spot, 'no ground at the spot'
    # AIを止め、捕まるまで毎フレーム同じ場所へ置く（待機のアニメーションはそのまま動く）。
    ai = boar.get_controller()
    brain = ai.get_component_by_class(unreal.BrainComponent) if ai else None
    if brain:
        brain.stop_logic('preview capture')
    boar.set_editor_property('custom_time_dilation', 1.0)
    start = spot
    if name == 'BoarRadar':
        start = ground(world, PLAYER_SPOT[0] + RADAR_START_OFFSET[0], PLAYER_SPOT[1] + RADAR_START_OFFSET[1], 100.0, [pawn] + others)
    pawn.set_actor_location(start + unreal.Vector(0, 0, 100.0), False, True)
    seen = {'captured': None}

    def hold(i):
        if seen['captured'] is None and boar.is_captured():
            seen['captured'] = i
        if seen['captured'] is None:
            boar.set_actor_location_and_rotation(boar_spot + unreal.Vector(0, 0, BOAR_HALF_HEIGHT),
                                                 unreal.Rotator(roll=0.0, pitch=0.0, yaw=BOAR_YAW), False, True)

    radar = name == 'BoarRadar'

    def aim(i=0):
        # 歩いている間は、入力の向きへゲーム本来の移動で向き直らせる（向きだけを回すと足が動かない）。
        # 止まった後はそのままにするとカメラの向きへ戻るため、下でイノシシの方を向かせておく。
        if radar and RADAR_TURN[0] <= i < RADAR_WALK_END:
            a = math.radians(facing(name, i))
            pawn.add_movement_input(unreal.Vector(math.cos(a), math.sin(a), 0.0), RADAR_WALK_INPUT, True)
            controller.set_control_rotation(unreal.Rotator(roll=0.0, pitch=pitch, yaw=yaw))
            return
        pawn.set_actor_rotation(unreal.Rotator(roll=0.0, pitch=0.0, yaw=facing(name, i)), True)
        controller.set_control_rotation(unreal.Rotator(roll=0.0, pitch=pitch, yaw=yaw))

    if radar:
        enlarge_waveform()
    for n in range(SETTLE_TICKS):
        # レーダーは構えた状態から撮り始める。
        if radar and n == SETTLE_TICKS // 3:
            command('boar.Radar.DebugHold 1')
        aim()
        hold(-1)
        yield 0
    for i in range(SHOTS):
        if radar:
            log('radar %02d yaw=%.0f speed=%.0f at %s' % (i, pawn.get_actor_rotation().yaw, pawn.get_velocity().length(), pawn.get_actor_location().to_tuple()))
            hide_other_widgets(world)
        elif i == SWING_SHOT:
            aim()
            command('boar.Radar.DebugHold 1')
        if not radar and i == SWING_SHOT + 1:
            command('boar.Radar.DebugHold 0')
        while not L.request_verification_screenshot('%s/%02d.png' % (out.replace(os.sep, '/'), i), radar):
            log('%s %02d waited for the previous shot' % (name, i))
            yield 0
        for sub in range(STEP):
            hold(i)
            if radar:
                aim(i + sub / float(STEP))
            yield 0
    if radar:
        command('boar.Radar.DebugHold 0')
    cam = unreal.GameplayStatics.get_player_camera_manager(world, 0)
    log('%s done yaw=%.0f captured at shot %s cam=%s pawn=%s' % (name, pawn.get_actor_rotation().yaw, seen['captured'],
                                                       cam.get_camera_location(), pawn.get_actor_location()))


def run():
    while current_world() is None or current_world().get_name() != 'L_Stage01':
        yield 1
    # 停止型のTutorialが出るとゲームが止まるため、複製したSaved側の設定だけで自動表示を切る。
    command('Boar.Tutorial.Enable 0')
    yield INTRO_TICKS
    w = current_world()
    controller = unreal.GameplayStatics.get_player_controller(w, 0)
    pawn = unreal.GameplayStatics.get_player_pawn(w, 0)
    # 走査線・湾曲は装備画面側で重なるので、映像にはCRTを入れない（画素の粗さと減色は残す）。
    for r in unreal.ObjectIterator(unreal.RetroRenderComponent):
        if r.get_world() == w:
            r.set_crt_overlay(False)
            r.set_parameter('PixelResolutionY', PIXEL_ROWS)
            log('retro preset %s' % r.get_preset())
    boars = list(unreal.GameplayStatics.get_all_actors_of_class(w, unreal.BoarBase))
    log('boars %s' % [(b.get_name(), str(b.get_actor_location())) for b in boars])
    for b in boars:
        b.set_editor_property('custom_time_dilation', 0.0)
    gadgets = pawn.get_component_by_class(unreal.GadgetComponent)
    wanted = re.search(r'-GadgetPreviewTake="?([^\s"]+)', unreal.SystemLibrary.get_command_line()).group(1)
    names = list(TAKES) if wanted == 'all' else [wanted]
    for boar, name in zip(boars, names):
        log('equip %s %s' % (name, gadgets.equip_gadget(unreal.load_class(None, CLASSES[name]))))
        yield from shoot_take(w, controller, pawn, boar, boars, name, *TAKES[name])
    log('COMPLETE')


state = {'gen': run(), 'wait': 0, 'busy': False, 'deadline': time.monotonic() + DEADLINE_SECONDS}


def finish(err=None):
    unreal.unregister_slate_post_tick_callback(state['h'])
    if err:
        unreal.log_error('[GadgetPreview] ' + err)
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
