"""プレイヤー転送・実体化演出を、実際のLevel遷移（ACFの画面効果込み）で1フレームずつ撮る（確認用の連番PNG、PIEは使わない）。

    sh SourceArt/PlayerTransfer/Scripts/capture_player_transfer.sh

capture_player_transfer.sh が `-game -benchmark -fps=30`（固定タイムステップ 1/30秒）でロビーを開き、このファイルを実行する。
最初に各Levelを1回ずつ開いてシェーダー・Niagaraを温めた後、ゲーム内と同じ遷移関数（UBoarLevelTransitionLibrary）で
次の3本を順に撮る。遷移の要求から、到着側の演出Directorが消えて少し経つまでを撮る。

    stage_to_lobby : L_Stage01 から ReturnToLobby の画面効果で L_Lobby_Redesign?BoarArrival=Stage
    lobby_to_stage : L_Lobby_Redesign から StageDeparture の画面効果で L_Stage01（全景→特徴的な場所→転送→TPS）
    title_to_lobby : L_Title から Menu の画面効果で L_Lobby_Redesign?BoarArrival=Title
    stage_clear    : （-PlayerTransferClips で指定したときだけ）L_Stage01 でステージクリアを要求し、勝利演出の転送（消える側）を撮る
    boar_capture   : （-PlayerTransferClips で指定したときだけ）L_Stage01 でPlayerに最も近いBoarを捕獲し、捕獲演出（潰れる転送）を撮る

注意: World（演出Director・Niagara・Sequence）は1 Tickに1/30秒ずつ進むが、UMGのWidget AnimationはSlateの実時間で進むため、
撮影が遅い分だけ画面効果やタイトル表示が実際より速く写る。演出の長さは動画ではなくログ（[LobbyArrival] / [Presentation]）で確かめる。

出力: SourceArt/PlayerTransfer/Preview/frames/<clip>/f0000.png（Preview/ はGit管理外）。Mapやアセットは保存しない。
"""
import os
import time
import traceback

import unreal

PROJECT_DIR = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())
OUT_DIR = os.path.join(PROJECT_DIR, 'SourceArt/PlayerTransfer/Preview/frames')
LOBBY = '/Game/REBoarGetch/Levels/Lobby/L_Lobby_Redesign'
STAGE = '/Game/REBoarGetch/Levels/Stage01/L_Stage01'
TITLE = '/Game/REBoarGetch/Levels/Title/L_Title'
DEFAULT_RES = '960x540'
WARMUP_TICKS = 240
"""Levelを開いてから、シェーダー・ストリーミング・到着演出が落ち着くまで待つTick数（8秒）。"""
STAGE_WARMUP_TICKS = 450
"""ステージは開始演出（全景・特徴的な場所）が長いため、終わるまで待つTick数（15秒）。"""
TAIL_TICKS = 20
"""到着側の演出Directorが消えた後に撮り続けるTick数（残留粒子の消え際とTPSの最初の構図）。"""
MAX_CLIP_TICKS = 900
"""1本の上限（30秒）。超えたら演出が終わらなかったとしてログに残す。"""
DEADLINE_SECONDS = 3600
STAGE_CLEAR_TICKS = 180
# 捕獲演出（命中→データ化→潰れ→確定→余韻）を撮るフレーム数。
BOAR_CAPTURE_TICKS = 120
# 捕獲するBoarを置く、Playerの前方の距離（cm）。
BOAR_CAPTURE_DISTANCE = 700.
"""ステージクリアの要求から撮るTick数（4秒：勝利ポーズ → 発光・収束 → 消失 → 後退の始め）。"""
SHADER_WARMUP_SECONDS = 15.0
"""ホログラムMaterialをPlayerのMeshへ一時的に掛けて、Skeletal Mesh用のシェーダーのコンパイルを待つ実時間（秒）。"""

Style = unreal.BoarLevelTransitionStyle

PINNED_ASSETS = [
    '/Game/REBoarGetch/DataAssets/Presentation/DA_PlayerTransfer',
    '/Game/REBoarGetch/Art/VFX/PlayerTransfer/NS_PlayerTransfer',
    '/Game/REBoarGetch/Art/VFX/PlayerTransfer/M_PlayerTransferForm',
    '/Game/REBoarGetch/Art/VFX/PlayerTransfer/M_PlayerTransferScan',
]
"""撮影の間ずっと読み込んだままにするAsset。エディタのバイナリでの -game では、Level遷移でAssetが破棄されると
次のLevelで初回のシェーダーコンパイルからやり直しになり、ホログラムが既定Material（灰色）や非表示で写るため。"""
_pinned = [unreal.load_asset(p) for p in PINNED_ASSETS]


def arg(name, default):
    for tok in unreal.SystemLibrary.get_command_line().split():
        if tok.startswith('-%s=' % name):
            return tok.split('=', 1)[1].strip('"')
    return default


def current_world():
    """いま再生中のGame World（遷移の途中ではNone）。"""
    for w in unreal.ObjectIterator(unreal.World):
        if w.get_outer() is not None and unreal.GameplayStatics.get_all_actors_of_class(w, unreal.PlayerController):
            return w
    return None


def world_named(name):
    w = current_world()
    return w if w is not None and w.get_name() == name.rsplit('/', 1)[-1] else None


def wait_world(name):
    while world_named(name) is None:
        yield 1


def directors(world, cls):
    return [a for a in unreal.GameplayStatics.get_all_actors_of_class(world, cls) if a is not None]


def open_level(world, level, style, options):
    unreal.log_warning('[PlayerTransfer] open %s style=%s options=%s' % (level, style, options))
    unreal.BoarLevelTransitionLibrary.open_level_with_transition(world, unreal.Name(level), style, True, options)


def capture_clip(clip, source_world, level, style, options, director_cls, res):
    """source_world から遷移を要求し、到着先の演出Directorが消えるまで1 Tickに1枚撮る（source_world が None なら、いま開いているLevelをそのまま撮る）。"""
    out = os.path.join(OUT_DIR, clip)
    os.makedirs(out, exist_ok=True)
    for f in os.listdir(out):
        if f.endswith('.png'):
            os.remove(os.path.join(out, f))

    if source_world is not None:
        open_level(source_world, level, style, options)
    target = level.rsplit('/', 1)[-1]
    frame = 0
    seen_director = False
    tail = 0
    arrived_at = None
    while frame < MAX_CLIP_TICKS:
        w = current_world()
        if w is not None:
            unreal.SystemLibrary.execute_console_command(w, 'HighResShot %s filename=%s/f%04d.png' % (res, out.replace(os.sep, '/'), frame))
            frame += 1
            if arg("PlayerTransferTrace", ""):
                ds = directors(w, director_cls)
                unreal.log_warning("[PlayerTransfer] trace %s f%04d t=%.3f rt=%.3f phase=%s" % (clip, frame - 1, unreal.GameplayStatics.get_time_seconds(w),
                                   unreal.GameplayStatics.get_real_time_seconds(w), ds[0].get_arrival_phase() if ds and hasattr(ds[0], "get_arrival_phase") else len(ds)))
                # 転送VFX（NS_PlayerTransfer）の位置・再生状態・描画の有無。
                for nc in unreal.ObjectIterator(unreal.NiagaraComponent):
                    asset = nc.get_asset()
                    if asset and asset.get_name() == 'NS_PlayerTransfer' and nc.get_world() == w:
                        unreal.log_warning("[PlayerTransfer] trace vfx loc=%s active=%s visible=%s rendered=%s" % (
                            nc.get_world_location(), nc.is_active(), nc.is_visible(), nc.was_recently_rendered(0.2)))
            if w.get_name() == target:
                if arrived_at is None:
                    arrived_at = frame
                if directors(w, director_cls):
                    seen_director = True
                elif seen_director or frame - arrived_at > 60:
                    tail += 1
                    if tail >= TAIL_TICKS:
                        break
        yield 0
    yield 3
    unreal.log_warning('[PlayerTransfer] captured %s %d frames (arrived at frame %s, director seen=%s)'
                       % (clip, frame, arrived_at, seen_director))


def fill_cage_for_clear(w):
    """通常の捕獲と同じ経路（CaptureComponent.capture → Cage.collect_boar）で、Clear条件の収容数まで Boar を檻へ入れる。"""
    mode = unreal.GameplayStatics.get_game_mode(w)
    target = max(1, mode.get_stage_config().get_editor_property('target_capture_count'))
    pawn = unreal.GameplayStatics.get_player_pawn(w, 0)
    cage = next(c for c in unreal.GameplayStatics.get_all_actors_of_class(w, unreal.Cage) if not c.get_is_cage_destroyed())
    for boar in unreal.GameplayStatics.get_all_actors_of_class(w, unreal.BoarBase):
        if mode.get_captured_boar_count() >= target:
            break
        capture = boar.get_component_by_class(unreal.CaptureComponent)
        if capture and capture.capture(pawn):
            cage.collect_boar(boar)
    unreal.log_warning('[PlayerTransfer] housed %d / %d for stage clear' % (mode.get_captured_boar_count(), target))


def capture_stage_clear(res):
    """開いているステージでクリアを要求し、勝利演出の転送（消える側）を STAGE_CLEAR_TICKS 枚撮る（進行の保存はshell側で戻す）。"""
    out = os.path.join(OUT_DIR, 'stage_clear')
    os.makedirs(out, exist_ok=True)
    for f in os.listdir(out):
        if f.endswith('.png'):
            os.remove(os.path.join(out, f))
    w = current_world()
    fill_cage_for_clear(w)
    for frame in range(STAGE_CLEAR_TICKS):
        unreal.SystemLibrary.execute_console_command(w, 'HighResShot %s filename=%s/f%04d.png' % (res, out.replace(os.sep, '/'), frame))
        yield 0
    yield 3
    unreal.log_warning('[PlayerTransfer] captured stage_clear %d frames' % STAGE_CLEAR_TICKS)


def capture_boar(res):
    """開いているステージでPlayerに最も近いBoarを捕獲し（網の命中と同じ ABoarBase::Capture）、捕獲演出を BOAR_CAPTURE_TICKS 枚撮る。"""
    out = os.path.join(OUT_DIR, 'boar_capture')
    os.makedirs(out, exist_ok=True)
    for f in os.listdir(out):
        if f.endswith('.png'):
            os.remove(os.path.join(out, f))
    w = current_world()
    pawn = unreal.GameplayStatics.get_player_pawn(w, 0)
    boars = [b for b in unreal.GameplayStatics.get_all_actors_of_class(w, unreal.BoarBase) if not b.is_captured()]
    boar = min(boars, key=lambda b: (b.get_actor_location() - pawn.get_actor_location()).length())
    # 茂みの陰で撮れないことがないよう、Playerの前方の開けた道（スタート地点の先）へ移してから捕獲する。
    ahead = pawn.get_actor_location() + pawn.get_actor_forward_vector() * BOAR_CAPTURE_DISTANCE
    hit = unreal.SystemLibrary.line_trace_single(w, ahead + unreal.Vector(0, 0, 2000), ahead - unreal.Vector(0, 0, 4000),
                                                 unreal.TraceTypeQuery.TRACE_TYPE_QUERY1, False, [boar, pawn],
                                                 unreal.DrawDebugTrace.NONE, True)
    if hit:
        ground = hit.to_tuple()[4]
        half = boar.get_component_by_class(unreal.CapsuleComponent).get_scaled_capsule_half_height()
        boar.teleport(unreal.Vector(ground.x, ground.y, ground.z + half + 2), boar.get_actor_rotation())
        for _ in range(10):
            yield 0
    # 捕獲のデータ化Material（残像Proxyに掛かる）は初回使用時にシェーダーが無く描かれないため、先にBoarのMeshへ掛けて温める。
    pc = unreal.GameplayStatics.get_player_controller(w, 0)
    presentation = pc.get_component_by_class(unreal.CapturePresentationComponent)
    data_material = presentation.get_editor_property('data_material') if presentation else None
    mesh = boar.get_component_by_class(unreal.SkeletalMeshComponent)
    if data_material and mesh:
        original = [mesh.get_material(i) for i in range(mesh.get_num_materials())]
        for i in range(len(original)):
            mesh.set_material(i, data_material)
        until = time.monotonic() + SHADER_WARMUP_SECONDS
        while time.monotonic() < until:
            yield 1
        for i, m in enumerate(original):
            mesh.set_material(i, m)
        unreal.log_warning('[PlayerTransfer] capture data shader warmed for %.0fs' % SHADER_WARMUP_SECONDS)
    unreal.log_warning('[PlayerTransfer] capturing %s at %.0fcm' % (boar.get_name(), (boar.get_actor_location() - pawn.get_actor_location()).length()))
    boar.capture()
    for frame in range(BOAR_CAPTURE_TICKS):
        unreal.SystemLibrary.execute_console_command(w, 'HighResShot %s filename=%s/f%04d.png' % (res, out.replace(os.sep, '/'), frame))
        yield 0
    yield 3
    unreal.log_warning('[PlayerTransfer] captured boar_capture %d frames' % BOAR_CAPTURE_TICKS)


def warm_hologram_shader(world):
    """輪郭形成MaterialをPlayerのMeshへ、実体化スキャンMaterialをOverlayへ一時的に掛け、実時間で待ってから元へ戻す
    （初回使用時のシェーダーコンパイルを済ませる）。"""
    pawn = unreal.GameplayStatics.get_player_pawn(world, 0)
    mesh = pawn.get_component_by_class(unreal.SkeletalMeshComponent) if pawn else None
    if mesh is None:
        return
    hologram = _pinned[2]
    original = [mesh.get_material(i) for i in range(mesh.get_num_materials())]
    original_overlay = mesh.get_overlay_material()
    for i in range(len(original)):
        mesh.set_material(i, hologram)
    mesh.set_overlay_material(_pinned[3])
    until = time.monotonic() + SHADER_WARMUP_SECONDS
    while time.monotonic() < until:
        yield 1
    for i, m in enumerate(original):
        mesh.set_material(i, m)
    mesh.set_overlay_material(original_overlay)
    unreal.log_warning('[PlayerTransfer] hologram shader warmed for %.0fs' % SHADER_WARMUP_SECONDS)


def run():
    res = arg('PlayerTransferRes', DEFAULT_RES)
    clips = arg('PlayerTransferClips', 'stage_to_lobby,lobby_to_stage,title_to_lobby').split(',')
    direct = arg('PlayerTransferDirect', '')
    if direct:
        # 到着先を最初のLevelとして直接開いた場合（遷移の画面効果なし）。起動したLevelの最初のTickから撮る。
        level, director_cls = (STAGE, unreal.StageIntroductionPresentationDirector) if direct == 'stage' else (LOBBY, unreal.LobbyArrivalPresentationDirector)
        yield from wait_world(level)
        yield from capture_clip('direct_' + direct, None, level, None, '', director_cls, res)
        yield 10
        unreal.log_warning('[PlayerTransfer] COMPLETE capture')
        return

    # 温め：ロビー（到着演出つき）→ ステージ（開始演出）を一度ずつ通す。
    yield from wait_world(LOBBY)
    yield WARMUP_TICKS
    yield from warm_hologram_shader(current_world())
    unreal.SystemLibrary.execute_console_command(current_world(), 'open %s' % STAGE)
    yield from wait_world(STAGE)
    yield STAGE_WARMUP_TICKS

    if 'stage_clear' in clips:
        yield from capture_stage_clear(res)
        return
    if 'boar_capture' in clips:
        yield from capture_boar(res)
        return
    if 'stage_to_lobby' in clips:
        yield from capture_clip('stage_to_lobby', world_named(STAGE), LOBBY, Style.RETURN_TO_LOBBY, 'BoarArrival=Stage',
                                unreal.LobbyArrivalPresentationDirector, res)
        yield WARMUP_TICKS
    if 'lobby_to_stage' in clips:
        if world_named(LOBBY) is None:
            unreal.SystemLibrary.execute_console_command(current_world(), 'open %s?BoarArrival=Stage' % LOBBY)
            yield from wait_world(LOBBY)
            yield WARMUP_TICKS
        yield from capture_clip('lobby_to_stage', world_named(LOBBY), STAGE, Style.STAGE_DEPARTURE, '',
                                unreal.StageIntroductionPresentationDirector, res)
        yield 30
    if 'title_to_lobby' in clips:
        unreal.SystemLibrary.execute_console_command(current_world(), 'open %s' % TITLE)
        yield from wait_world(TITLE)
        yield WARMUP_TICKS
        yield from capture_clip('title_to_lobby', world_named(TITLE), LOBBY, Style.MENU, 'BoarArrival=Title',
                                unreal.LobbyArrivalPresentationDirector, res)
    yield 10
    unreal.log_warning('[PlayerTransfer] COMPLETE capture')


state = {'gen': None, 'wait': 0, 'h': None, 'busy': False, 'deadline': time.monotonic() + DEADLINE_SECONDS}


def finish(err=None):
    if state['h'] is not None:
        unreal.unregister_slate_post_tick_callback(state['h'])
        state['h'] = None
    if err:
        unreal.log_error('[PlayerTransfer] ' + err)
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
