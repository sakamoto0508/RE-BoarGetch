"""ステージクリア演出（最後の捕獲 → 勝利カメラ・勝利ポーズ → 転送消失 → カメラ後退・暗転 → Result）を、UI込みで1Tickごとに撮る（確認用、PIEは使わない）。

    sh SourceArt/StageClear/Scripts/capture_stage_clear.sh <label> [-StageClearSpot=<name>]

capture_stage_clear.sh が `-game -benchmark -fps=30`（固定タイムステップ 1/30秒）で L_Stage01 を開き、このファイルを実行する。
開始演出が終わるまで待ち、転送ホログラムのシェーダーを温めてから、通常の捕獲と同じ経路（CaptureComponent → Cage）で
Clear条件の収容数までBoarを檻へ入れ、Clear確定からResult表示の少し後までを撮る。

-StageClearSpot を付けると、撮影前にPlayerをその場所・向きへ移し、通常カメラの向きも合わせる（地形・遮蔽物の確認用）。
場所は SPOTS（L_Stage01 のワールド座標 cm と、Playerの向き・通常カメラのYaw 度）で定義する。

撮影は `shot showui`（UIを含むスクリーンショット）で行うため、出力は Saved/Screenshots/WindowsEditor/ に連番で書かれ、
shell側が SourceArt/StageClear/Preview/frames/<label>/ へ移して f0000.png からの連番にする（Preview/ はGit管理外）。
各Tickの勝利カメラ位置・注視点・Montage位置は [StageClearCapture] trace としてログへ書く（演出時間の比較用）。

注意: World（演出Director・Montage・Niagara）は1 Tickに1/30秒ずつ進むが、UMGのWidget AnimationはSlateの実時間で進むため、
撮影が遅い分だけバナー等のUIアニメーションは実際より速く写る。Mapやアセットは保存しない。
"""
import time
import traceback

import unreal

STAGE = '/Game/REBoarGetch/Levels/Stage01/L_Stage01'
STAGE_WARMUP_TICKS = 450
"""開始演出（全景・特徴的な場所）が終わるまで待つTick数（15秒）。"""
SPOT_SETTLE_TICKS = 45
"""Playerを移した後、通常カメラの追従と接地が落ち着くまで待つTick数（1.5秒）。"""
PRE_TICKS = 10
"""捕獲の直前から撮るTick数。"""
MAX_CLEAR_TICKS = 420
"""Clear確定からの上限（14秒）。Result表示を検出したら RESULT_TAIL_TICKS で打ち切る。"""
RESULT_TAIL_TICKS = 30
"""Result表示を検出してから撮り続けるTick数（1秒）。"""
SHADER_WARMUP_SECONDS = 15.0
"""ホログラムMaterialをPlayerのMeshへ一時的に掛けて、Skeletal Mesh用のシェーダーのコンパイルを待つ実時間（秒）。"""
DEADLINE_SECONDS = 1800

SPOTS = {
    # name: (x, y, z, player_yaw, camera_yaw)。zはCapsule中心の目安で、移動後に接地させる。
    # 正面の壁（Wall_Front）を向いて立つ。正面側のカメラは壁に埋まるため、横か後ろの候補を選ぶはず。
    'wall': (120.0, 1480.0, 400.0, 90.0, 90.0),
    # 檻を向いて手前に立つ。正面側の候補は檻を挟む。
    'cage': (120.0, -1050.0, 400.0, -90.0, -90.0),
    # 西の森と西の壁の間で、壁を向いて立つ（木と壁に囲まれる）。
    'forest': (-3450.0, -500.0, 600.0, 180.0, 180.0),
    # 風車の丘の斜面（高低差）。丘の上側を向く。
    'slope': (-2700.0, -2250.0, 900.0, -90.0, -90.0),
    # 滝の上流側の段差。段差の下を向く。
    'ledge': (-2600.0, -3000.0, 900.0, 0.0, 0.0),
    # 開始地点で、横（東）を向く。
    'open_east': (120.0, 950.0, 300.0, 0.0, 0.0),
}
"""-StageClearSpot で選べる撮影位置。空のときは開始地点のまま撮る。"""

PINNED_ASSETS = [
    '/Game/REBoarGetch/DataAssets/Presentation/DA_PlayerTransfer',
    '/Game/REBoarGetch/Art/VFX/PlayerTransfer/NS_PlayerTransfer',
    '/Game/REBoarGetch/Art/VFX/PlayerTransfer/M_PlayerTransferForm',
    '/Game/REBoarGetch/Art/VFX/PlayerTransfer/M_PlayerTransferScan',
]
"""撮影の間ずっと読み込んだままにするAsset（初回使用のシェーダーコンパイルで転送の見た目が欠けないように）。"""
_pinned = [unreal.load_asset(p) for p in PINNED_ASSETS]


def arg(name, default):
    for tok in unreal.SystemLibrary.get_command_line().split():
        if tok.startswith('-%s=' % name):
            return tok.split('=', 1)[1].strip('"')
    return default


def log(msg):
    unreal.log_warning('[StageClearCapture] ' + msg)


def current_world():
    for w in unreal.ObjectIterator(unreal.World):
        if w.get_outer() is not None and unreal.GameplayStatics.get_all_actors_of_class(w, unreal.PlayerController):
            return w
    return None


def warm_hologram_shader(world):
    """転送のMaterialをPlayerのMeshへ一時的に掛け、実時間で待ってから元へ戻す（初回使用時のシェーダーコンパイルを済ませる）。"""
    pawn = unreal.GameplayStatics.get_player_pawn(world, 0)
    mesh = pawn.get_component_by_class(unreal.SkeletalMeshComponent) if pawn else None
    if mesh is None:
        return
    original = [mesh.get_material(i) for i in range(mesh.get_num_materials())]
    original_overlay = mesh.get_overlay_material()
    for i in range(len(original)):
        mesh.set_material(i, _pinned[2])
    mesh.set_overlay_material(_pinned[3])
    until = time.monotonic() + SHADER_WARMUP_SECONDS
    while time.monotonic() < until:
        yield 1
    for i, m in enumerate(original):
        mesh.set_material(i, m)
    mesh.set_overlay_material(original_overlay)


def move_to_spot(world, name):
    """Playerを SPOTS[name] へ移し、Playerの向きと通常カメラのYawを合わせる。"""
    x, y, z, player_yaw, camera_yaw = SPOTS[name]
    pawn = unreal.GameplayStatics.get_player_pawn(world, 0)
    pc = unreal.GameplayStatics.get_player_controller(world, 0)
    pawn.set_actor_location_and_rotation(unreal.Vector(x, y, z), unreal.Rotator(roll=0, pitch=0, yaw=player_yaw), False, True)
    pc.set_control_rotation(unreal.Rotator(roll=0, pitch=-15, yaw=camera_yaw))
    log('spot %s -> %s yaw=%.0f cam=%.0f' % (name, pawn.get_actor_location(), player_yaw, camera_yaw))


def fill_cage_for_clear(world):
    """通常の捕獲と同じ経路（CaptureComponent.capture → Cage.collect_boar）で、Clear条件の収容数までBoarを檻へ入れる。"""
    mode = unreal.GameplayStatics.get_game_mode(world)
    target = max(1, mode.get_stage_config().get_editor_property('target_capture_count'))
    pawn = unreal.GameplayStatics.get_player_pawn(world, 0)
    cage = next(c for c in unreal.GameplayStatics.get_all_actors_of_class(world, unreal.Cage) if not c.get_is_cage_destroyed())
    for boar in unreal.GameplayStatics.get_all_actors_of_class(world, unreal.BoarBase):
        if mode.get_captured_boar_count() >= target:
            break
        capture = boar.get_component_by_class(unreal.CaptureComponent)
        if capture and capture.capture(pawn):
            cage.collect_boar(boar)
    log('housed %d / %d' % (mode.get_captured_boar_count(), target))


def result_shown(world):
    return any('Result' in w.get_class().get_name()
               for w in unreal.WidgetLibrary.get_all_widgets_of_class(world, unreal.UserWidget, True) if w.is_in_viewport())


def trace(world, frame):
    """勝利カメラ（View Target）・Player・Montageの状態を1行で書く。"""
    pcm = unreal.GameplayStatics.get_player_camera_manager(world, 0)
    pawn = unreal.GameplayStatics.get_player_pawn(world, 0)
    directors = unreal.GameplayStatics.get_all_actors_of_class(world, unreal.StageClearPresentationDirector)
    montage = ''
    mesh = pawn.get_component_by_class(unreal.SkeletalMeshComponent) if pawn else None
    anim = mesh.get_anim_instance() if mesh else None
    if anim and directors:
        m = directors[0].get_editor_property('victory_montage')
        if m and anim.montage_is_active(m):
            montage = ' montage=%.3f' % anim.montage_get_position(m)
    loc = pcm.get_camera_location()
    rot = pcm.get_camera_rotation()
    log('trace f%04d t=%.3f cam=(%.0f,%.0f,%.0f) rot=(p%.1f,y%.1f) fov=%.1f player=%s yaw=%.1f director=%d%s' % (
        frame, unreal.GameplayStatics.get_time_seconds(world), loc.x, loc.y, loc.z, rot.pitch, rot.yaw, pcm.get_fov_angle(),
        pawn.get_actor_location() if pawn else None, pawn.get_actor_rotation().yaw if pawn else 0.0, len(directors), montage))


def run():
    while current_world() is None or current_world().get_name() != STAGE.rsplit('/', 1)[-1]:
        yield 1
    yield STAGE_WARMUP_TICKS
    world = current_world()
    yield from warm_hologram_shader(world)
    spot = arg('StageClearSpot', '')
    if spot:
        move_to_spot(world, spot)
        yield SPOT_SETTLE_TICKS

    frame = 0
    for _ in range(PRE_TICKS):
        unreal.SystemLibrary.execute_console_command(world, 'shot showui')
        trace(world, frame)
        frame += 1
        yield 0
    fill_cage_for_clear(world)
    tail = -1
    for _ in range(MAX_CLEAR_TICKS):
        unreal.SystemLibrary.execute_console_command(world, 'shot showui')
        trace(world, frame)
        frame += 1
        if tail < 0 and result_shown(world):
            tail = RESULT_TAIL_TICKS
            log('result shown at frame %d' % frame)
        if tail == 0:
            break
        if tail > 0:
            tail -= 1
        yield 0
    yield 5
    mode = unreal.GameplayStatics.get_game_mode(world)
    log('stage state %s, %d frames' % (mode.get_stage_state(), frame))
    log('COMPLETE')


state = {'gen': run(), 'wait': 0, 'h': None, 'busy': False, 'deadline': time.monotonic() + DEADLINE_SECONDS}


def finish(err=None):
    if state['h'] is not None:
        unreal.unregister_slate_post_tick_callback(state['h'])
        state['h'] = None
    if err:
        unreal.log_error('[StageClearCapture] ' + err)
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


state['h'] = unreal.register_slate_post_tick_callback(tick)
