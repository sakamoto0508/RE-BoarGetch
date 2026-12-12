"""L_Title をゲーム（-game）で再生し、LS_Title_Intro / LS_Title_IdleLoop を1フレームずつ撮る（確認用の連番PNG、PIEは使わない）。

    sh SourceArt/TitleMovie/Scripts/capture_title_movie.sh [-TitleMovieRes=960x540] [-TitleMovieSequences=intro,loop]

capture_title_movie.sh が `-game -benchmark -fps=30`（固定タイムステップ 1/30秒）で L_Title を開き、
`-ExecCmds=py <このファイル>` で実行する。Sequenceは止めたまま1 Tickに1フレームずつ進めて撮るので、撮影が遅くてもフレームは飛ばない。

エディタの Sequencer で時刻を飛ばして撮る方法では、SkeletalMesh の姿勢が更新されず（歩き・走りが止まって写る）、
Niagara の土煙も出ないため、ゲームでの実際の再生を撮る。RetroRender の画面効果もゲームと同じく写る。

出力: SourceArt/TitleMovie/Preview/frames/<intro|loop>/f0000.png（Preview/ はGit管理外）。Mapやアセットは保存しない。
"""
import os
import time
import traceback

import unreal

PROJECT_DIR = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())
OUT_DIR = os.path.join(PROJECT_DIR, 'SourceArt/TitleMovie/Preview/frames')
MAP_NAME = 'L_Title'
SEQUENCES = {'intro': 'LS_Title_Intro', 'loop': 'LS_Title_IdleLoop'}
DEFAULT_RES = '960x540'
WARMUP_TICKS = 300
"""Mapを開いてからシェーダーとストリーミングが落ち着くまで待つTick数。"""
DEADLINE_SECONDS = 3600


def arg(name, default):
    for tok in unreal.SystemLibrary.get_command_line().split():
        if tok.startswith('-%s=' % name):
            return tok.split('=', 1)[1].strip('"')
    return default


def find_world():
    for w in unreal.ObjectIterator(unreal.World):
        if w.get_name() == MAP_NAME and w.get_outer() is not None:
            for a in unreal.GameplayStatics.get_all_actors_of_class(w, unreal.LevelSequenceActor):
                return w
    return None


def sequence_players(world):
    """Sequence名で LevelSequenceActor を探す（ゲームではActorラベルが無い）。"""
    out = {}
    for a in unreal.GameplayStatics.get_all_actors_of_class(world, unreal.LevelSequenceActor):
        seq = a.get_sequence()
        for key, name in SEQUENCES.items():
            if seq is not None and seq.get_name() == name:
                out[key] = a.sequence_player
    return out


def set_frame(player, frame, method):
    params = unreal.MovieSceneSequencePlaybackParams()
    params.set_editor_property('frame', unreal.FrameTime(unreal.FrameNumber(frame)))
    params.set_editor_property('position_type', unreal.MovieScenePositionType.FRAME)
    params.set_editor_property('update_method', method)
    player.set_playback_position(params)


def run():
    res = arg('TitleMovieRes', DEFAULT_RES)
    names = arg('TitleMovieSequences', 'intro,loop').split(',')
    world = None
    while world is None:
        world = find_world()
        yield 1
    players = sequence_players(world)
    if set(names) - set(players):
        raise RuntimeError('LevelSequenceActorが見つかりません: %s' % sorted(players))
    for p in players.values():
        p.pause()
    yield WARMUP_TICKS
    for name in names:
        player = players[name]
        # もう一方のSequenceは止める（Pauseのままだと評価が続き、同じActorの位置・向き・アニメーションがこちらと平均されてしまう）。
        for other, p in players.items():
            if other != name:
                p.stop()
        length = player.get_frame_duration()
        # 一度最後まで流して、Niagara・シェーダーを温める。
        set_frame(player, 0, unreal.UpdatePositionMethod.JUMP)
        player.play()
        yield length + 5
        player.pause()
        for other, p in players.items():
            if other != name:
                p.stop()
        out = os.path.join(OUT_DIR, name)
        os.makedirs(out, exist_ok=True)
        for f in os.listdir(out):
            if f.endswith('.png'):
                os.remove(os.path.join(out, f))
        set_frame(player, 0, unreal.UpdatePositionMethod.JUMP)
        yield 3
        # Sequenceは止めたまま、1 Tickに1フレームずつ進める（PLAYで進めるので、区間の始まり・終わりの処理も再生と同じ）。
        # 撮影要求はこのTickの後の描画で撮られる。その描画の前のWorld Tickで、姿勢とNiagaraが 1/30秒 進む。
        shots = 0
        for f in range(length):
            if f > 0:
                set_frame(player, f, unreal.UpdatePositionMethod.PLAY)
            unreal.SystemLibrary.execute_console_command(world, 'HighResShot %s filename=%s/f%04d.png' % (res, out.replace(os.sep, '/'), f))
            shots += 1
            yield 0
        yield 3
        unreal.log_warning('[TitleMovie] captured %s %d frames (length %d)' % (name, shots, length))
        yield 10
    unreal.log_warning('[TitleMovie] COMPLETE capture')


state = {'gen': None, 'wait': 0, 'h': None, 'busy': False, 'deadline': time.monotonic() + DEADLINE_SECONDS}


def finish(err=None):
    if state['h'] is not None:
        unreal.unregister_slate_post_tick_callback(state['h'])
        state['h'] = None
    if err:
        unreal.log_error('[TitleMovie] ' + err)
    world = find_world()
    unreal.SystemLibrary.execute_console_command(world, 'quit')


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
