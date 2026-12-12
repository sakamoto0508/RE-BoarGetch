"""L_Stage01 に出現した特別コインを、固定カメラ（近く・プレイ中の距離）で1フレームずつ撮り、最後に取得演出も撮る。

capture_coin_sparkle.sh が `-game -benchmark -fps=30` で開いて実行する。Mapやアセットは保存しない。
出力: SourceArt/SpecialCoin/Preview/ingame_frames/f0000.png（Preview/ はGit管理外）
"""
import os
import time
import traceback

import unreal

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(ROOT, 'Preview', 'ingame_frames')
WARMUP_TICKS = 750
"""開始演出が終わり、星・反射のShaderがそろうまで待つTick数（25秒）。"""
SHOTS = [((-230.0, 40.0, 45.0), 240), ((-600.0, 130.0, 150.0), 150)]
"""(コインから見たカメラの位置cm, 撮るTick数)。近く8秒、プレイ中の距離5秒。"""
COLLECT_TICKS = 45
DEADLINE_SECONDS = 1400


def current_world():
    for w in unreal.ObjectIterator(unreal.World):
        if w.get_outer() is not None and unreal.GameplayStatics.get_all_actors_of_class(w, unreal.PlayerController):
            return w
    return None


def command(text):
    unreal.SystemLibrary.execute_console_command(current_world(), text)


def look(coin, offset):
    """ゲームのカメラはView Targetの差し替えを受け付けないので、隠したPlayerごと動かして通常カメラを目的の位置へ合わせる。"""
    w = current_world()
    controller, pawn = unreal.GameplayStatics.get_player_controller(w, 0), unreal.GameplayStatics.get_player_pawn(w, 0)
    target = coin.get_actor_location()
    eye = target + unreal.Vector(*offset)
    controller.set_control_rotation(unreal.MathLibrary.find_look_at_rotation(eye, target))
    for _ in range(120):
        camera = unreal.GameplayStatics.get_player_camera_manager(w, 0).get_camera_location()
        # カメラは遅れて付いて来るので、少しずつ寄せて行き過ぎを防ぐ。
        pawn.set_actor_location(pawn.get_actor_location() + (eye - camera) * 0.08, False, True)
        yield 1
    unreal.log_warning('[CoinCapture] camera off by %.1f cm' % (eye - unreal.GameplayStatics.get_player_camera_manager(w, 0).get_camera_location()).length())


def run():
    os.makedirs(OUT, exist_ok=True)
    for f in os.listdir(OUT):
        os.remove(os.path.join(OUT, f))
    while current_world() is None or current_world().get_name() != 'L_Stage01':
        yield 1
    yield 450
    w = current_world()
    coins = unreal.GameplayStatics.get_all_actors_of_class(w, unreal.SpecialCoin)
    assert coins, 'no coin spawned'
    coin = coins[0]
    visual = coin.get_component_by_class(unreal.SpecialCoinPresentationComponent)
    unreal.log_warning('[CoinCapture] coin at %s scale %s collected=%s' % (coin.get_actor_location(), visual.get_world_scale(), coin.is_collected()))
    pawn = unreal.GameplayStatics.get_player_pawn(w, 0)
    # 当たり判定を切り、コインを取らず・床に押し戻されずにカメラを置けるようにする。
    pawn.set_actor_hidden_in_game(True)
    pawn.set_actor_enable_collision(False)
    pawn.character_movement.set_movement_mode(unreal.MovementMode.MOVE_FLYING)
    yield from look(coin, SHOTS[0][0])
    yield WARMUP_TICKS
    for c in coin.get_components_by_class(unreal.NiagaraComponent):
        unreal.log_warning('[CoinCapture] niagara %s active=%s' % (c.get_asset().get_name(), c.is_active()))
    frame = 0
    for offset, ticks in SHOTS + [(SHOTS[0][0], COLLECT_TICKS)]:
        yield from look(coin, offset)
        if ticks == COLLECT_TICKS:
            unreal.log_warning('[CoinCapture] collect=%s at frame %d' % (coin.try_collect(pawn), frame))
        for _ in range(ticks):
            command('HighResShot 1280x720 filename=%s/f%04d.png' % (OUT.replace(os.sep, '/'), frame))
            frame += 1
            yield 0
    yield 10
    unreal.log_warning('[CoinCapture] COMPLETE %d frames' % frame)


state = {'gen': run(), 'wait': 0, 'busy': False, 'deadline': time.monotonic() + DEADLINE_SECONDS}


def finish(err=None):
    unreal.unregister_slate_post_tick_callback(state['h'])
    if err:
        unreal.log_error('[CoinCapture] ' + err)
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
