"""ミニバッテリーセル（回復アイテム）の出現・待機・取得・回復演出を、ゲーム中のTPSカメラで1フレームずつ撮る（確認用の連番PNG、PIEは使わない）。

    sh SourceArt/RecoveryBattery/Scripts/capture_recovery_battery_pickup.sh

capture_recovery_battery_pickup.sh が `-game -benchmark -fps=30`（固定タイムステップ 1/30秒）で L_Stage01 を開き、このファイルを実行する。
開始演出が終わるのを待ってから、次を2回通す（1回目はシェーダー・Niagaraの温め、2回目だけ撮る）。
  1. PlayerのHPを2減らす（回復できる状態にするため。HUDは被弾の赤で光る）
  2. Playerの前方へ BP_RecoveryBatteryCell を出す（捕獲時と同じく、地面から一定の高さへ置く）
  3. 待機の浮遊・回転・発光を見せた後、Playerを前へ歩かせて触れさせる（取得・吸い込み・足元の回復VFX・HUDの緑の発光）
注意: World（演出Component・Niagara）は1 Tickに1/30秒ずつ進むが、HUDのCRT演出はSlateの実時間で進むため、実際より速く写る。

出力: SourceArt/RecoveryBattery/Preview/frames/pickup/f0000.png（Preview/ はGit管理外）。Mapやアセットは保存しない。
"""
import os
import time
import traceback

import unreal

PROJECT_DIR = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())
OUT_DIR = os.path.join(PROJECT_DIR, 'SourceArt/RecoveryBattery/Preview/frames/pickup')
STAGE = '/Game/REBoarGetch/Levels/Stage01/L_Stage01'
BATTERY = '/Game/REBoarGetch/BP/Item/BP_RecoveryBatteryCell.BP_RecoveryBatteryCell_C'
STAGE_WARMUP_TICKS = 450
"""開始演出（全景・特徴的な場所・転送）が終わるまで待つTick数（15秒）。"""
DAMAGE_SETTLE_TICKS = 25
"""HPを減らしてから出現させるまでのTick数（被弾のHUD演出が落ち着くまで、撮らない）。"""
IDLE_TICKS = 75
"""出現から歩き出すまでのTick数（出現0.45秒＋待機の浮遊・回転・脈動を約2秒）。"""
WALK_MAX_TICKS = 90
"""歩かせる上限のTick数。取得したら打ち切る。"""
TAIL_TICKS = 30
"""取得後に撮り続けるTick数（吸い込み0.16秒・回復VFX0.35秒＋HUD）。"""
SPAWN_DISTANCE = 330.0
"""Playerの前方、出現させる距離（cm）。"""
SPAWN_SIDE = 50.0
"""Player自身で隠れないよう、右へずらす距離（cm）。触れられる範囲（取得半径80cm）に収める。"""
DEADLINE_SECONDS = 1800

_pinned = [unreal.load_asset(p) for p in (
    '/Game/REBoarGetch/BP/Item/BP_RecoveryBatteryCell',
    '/Game/REBoarGetch/Art/VFX/HealPickup/NS_HealPickupRestore',
)]
"""撮影の間ずっと読み込んだままにするAsset（温めたシェーダーを2回目まで保つため）。"""


def current_world():
    for w in unreal.ObjectIterator(unreal.World):
        if w.get_outer() is not None and unreal.GameplayStatics.get_all_actors_of_class(w, unreal.PlayerController):
            return w
    return None


def wait_world(name):
    while current_world() is None or current_world().get_name() != name.rsplit('/', 1)[-1]:
        yield 1


def batteries(world):
    return [a for a in unreal.GameplayStatics.get_all_actors_of_class(world, unreal.HealPickup) if a is not None]


def spawn_battery(world, pawn):
    fwd = pawn.get_actor_forward_vector()
    right = pawn.get_actor_right_vector()
    origin = pawn.get_actor_location() + fwd * SPAWN_DISTANCE + right * SPAWN_SIDE
    # 捕獲時と同じ出し方（真下の地面から DropHeightAboveGround の高さ）。
    actor = unreal.HealPickup.spawn_heal_pickup_drop(world, unreal.load_class(None, BATTERY), origin, pawn)
    assert actor is not None, 'spawn failed'
    origin = actor.get_actor_location()
    unreal.log_warning('[BatteryCapture] spawned at %s' % origin)
    return actor


def shot(world, frame):
    # HUD（HPの緑の発光）も写すため、UIを含む通常のスクリーンショットで撮る。ファイルは Saved/Screenshots に連番で出るので、
    # capture_recovery_battery_pickup.sh が撮影後に frames/pickup へ順に移す。
    unreal.SystemLibrary.execute_console_command(world, 'shot showui')


def report_restore_vfx(pawn):
    """取得直後、Playerに付いた回復VFX（NiagaraComponent）の有無と状態をログへ出す（撮影で見えないときの切り分け用）。"""
    found = []
    for c in pawn.root_component.get_children_components(True):
        if isinstance(c, unreal.NiagaraComponent):
            asset = c.get_asset()
            found.append('%s active=%s visible=%s at=%s' % (asset.get_name() if asset else None, c.is_active(), c.is_visible(), c.get_world_location()))
    unreal.log_warning('[BatteryCapture] restore vfx: %s' % (found or 'none'))


def sequence(record):
    """HPを減らす → 出現 → 待機 → 歩いて取得 → 余韻。record=Falseなら撮らない（温め）。"""
    w = current_world()
    pawn = unreal.GameplayStatics.get_player_pawn(w, 0)
    health = pawn.get_component_by_class(unreal.HealthComponent)
    health.reset_health()
    yield 5
    health.take_damage(2.0)
    unreal.log_warning('[BatteryCapture] hp %.0f/%.0f' % (health.get_current_health(), health.get_max_health()))

    frame = [0]

    def step(n):
        for _ in range(n):
            if record:
                shot(w, frame[0])
                frame[0] += 1
            yield 0

    yield DAMAGE_SETTLE_TICKS
    before = health.get_current_health()
    battery = spawn_battery(w, pawn)
    probe = [a.split('=', 1)[1] for a in unreal.SystemLibrary.get_command_line().split() if a.startswith('-HealVfxProbe=')]
    if probe:
        # 切り分け用：回復VFXを別のNiagara Systemに差し替えて撮る（撮影環境で描かれるかの比較）。
        battery.get_component_by_class(unreal.HealPickupPresentationComponent).set_editor_property('restore_effect', unreal.load_asset(probe[0]))
    # 出現の瞬間（地面寄りの小さな姿）から撮る。
    yield from step(IDLE_TICKS)

    dest = battery.get_actor_location()
    walked = 0
    while walked < WALK_MAX_TICKS and batteries(w):
        here = pawn.get_actor_location()
        to = unreal.Vector(dest.x - here.x, dest.y - here.y, 0.0)
        pawn.add_movement_input(to.normal(), 1.0, False)
        walked += 1
        yield from step(1)
    report_restore_vfx(pawn)
    # 取得後も少し歩き続けて、操作を止めないことを見せる。
    for _ in range(TAIL_TICKS):
        pawn.add_movement_input(pawn.get_actor_forward_vector(), 1.0, False)
        yield from step(1)
    unreal.log_warning('[BatteryCapture] record=%s walked=%d hp %.0f -> %.0f, remaining batteries=%d, frames=%d'
                       % (record, walked, before, health.get_current_health(), len(batteries(w)), frame[0]))


SHADER_WARMUP_TICKS = 300
"""温めの後、記録の前に待つTick数（30fps固定ステップで約10秒）。"""


def run():
    os.makedirs(OUT_DIR, exist_ok=True)
    for f in os.listdir(OUT_DIR):
        if f.endswith('.png'):
            os.remove(os.path.join(OUT_DIR, f))
    yield from wait_world(STAGE)
    if '-HealVfxDebug' in unreal.SystemLibrary.get_command_line():
        # 切り分け用：回復VFXの粒子数・大きさ・位置をNiagaraのDebug HUDで画面に出す。
        for cmd in ('fx.Niagara.Debug.Hud Enabled=1 OverviewEnabled=1 FiltersEnabled=1 SystemFilter=NS_HealPickupRestore'
                    ' SystemDebugVerbosity=2 SystemEmitterVerbosity=2 ShowParticleVariables=1 MaxParticlesToDisplay=4'
                    ' ParticleVariables=SpriteSize,Position',):
            unreal.SystemLibrary.execute_console_command(current_world(), cmd)
    yield STAGE_WARMUP_TICKS
    yield from sequence(False)
    # 温めで初めて使ったVFX・マテリアルのShaderがそろうのを待つ（-gameでは使った時点で非同期にコンパイルされる）。
    yield SHADER_WARMUP_TICKS
    yield from sequence(True)
    yield 10
    unreal.log_warning('[BatteryCapture] COMPLETE capture')


state = {'gen': None, 'wait': 0, 'h': None, 'busy': False, 'deadline': time.monotonic() + DEADLINE_SECONDS}


def finish(err=None):
    if state['h'] is not None:
        unreal.unregister_slate_post_tick_callback(state['h'])
        state['h'] = None
    if err:
        unreal.log_error('[BatteryCapture] ' + err)
    unreal.SystemLibrary.execute_console_command(current_world(), 'quit')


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


state['gen'] = run()
state['h'] = unreal.register_slate_post_tick_callback(tick)
