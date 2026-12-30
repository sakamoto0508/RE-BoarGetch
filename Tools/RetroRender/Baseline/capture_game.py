"""-game（ゲーム本体）で自動適用されたレトロ描画を、HUD込みで1枚撮り、設定・CVar・MPCの値をJSONに残します。

run_baseline.sh から -benchmark -fps=30 で実行します。セーブは -saveddirsuffix で隔離したフォルダを使います。
  -RRTag=<出力名> -RRName=<level名> -RROut=<出力先の絶対パス>
自動適用の状態 → Retro.Preset OFF → Retro.CRT 0 → 元の設定、の順に切り替え、CVarが戻ることも記録します。
"""
import json, os, time, traceback, unreal

args = unreal.SystemLibrary.get_command_line().split()
arg = lambda k, d: next((t.split('=', 1)[1] for t in args if t.startswith('-' + k + '=')), d)
OUT, NAME = arg('RROut', ''), arg('RRName', 'game')
CVARS = ['r.AntiAliasingMethod', 'r.ScreenPercentage', 'r.Upscale.Quality']
SNAP = ['VertexSnapStrength', 'SnapResolutionX', 'SnapResolutionY', 'SnapMaxObjectRadius', 'SnapFlatRatio']
MPCS = {'/RetroRender/MPC_Retro': SNAP + ['AffineAmount', 'TexelSnapStrength', 'TextureResolution', 'TextureMipBias'],
        '/Game/ThirdParty/LPRiverForest/Materials/Common/MPC_UnlitStrength': SNAP + ['UnlitStrength']}
state = {'gen': None, 'wait': 0, 'h': None, 'deadline': time.monotonic() + 400}
info = {'name': NAME, 'steps': {}, 'error': None}


def world():
    for w in unreal.ObjectIterator(unreal.World):
        if unreal.GameplayStatics.get_player_controller(w, 0):
            return w
    return None


def record(label):
    w = world()
    comps = [c for c in unreal.ObjectIterator(unreal.RetroRenderComponent) if c.get_world() == w]
    entry = {'map': w.get_name(), 'cvars': {n: unreal.SystemLibrary.get_console_variable_string_value(n) for n in CVARS}, 'components': []}
    for c in comps:
        entry['components'].append({'owner': c.get_owner().get_name(), 'world_owner': c.is_world_owner(), 'preset': str(c.get_preset()),
                                    'crt': c.is_crt_overlay(), 'ready': c.is_ready(), 'effective': c.get_effective_parameters().export_text()})
    for path, names in MPCS.items():
        mpc = unreal.load_asset(path)
        # -game ではMPCのパラメータ一覧を読めないので、名前を決め打ちで読む。
        entry[path] = {n: round(unreal.MaterialLibrary.get_scalar_parameter_value(w, mpc, n), 5) for n in names} if mpc else None
    info['steps'][label] = entry


def cmd(text):
    unreal.SystemLibrary.execute_console_command(world(), text)


def run():
    while world() is None:
        yield 5
    yield 240
    record('auto')
    cmd('Shot showui filename=%s/game_%s_auto.png' % (OUT, NAME))
    yield 20
    for label, command in [('preset_off', 'Retro.Preset OFF'), ('crt_off', 'Retro.CRT 0'), ('ps1', 'Retro.Preset PS1'), ('ps1_crt', 'Retro.CRT 1')]:
        cmd(command)
        yield 10
        record(label)
        if label == 'crt_off':
            yield 30
            cmd('Shot showui filename=%s/game_%s_off.png' % (OUT, NAME))
            yield 20


def finish(err=None):
    unreal.unregister_slate_post_tick_callback(state['h'])
    info['error'] = err
    json.dump(info, open('%s/game_%s.json' % (OUT, NAME), 'w', encoding='utf-8'), indent=1, ensure_ascii=False)
    (unreal.log_error if err else unreal.log_warning)('[RetroBaseline] %s %s' % (NAME, err or 'COMPLETE'))
    unreal.SystemLibrary.quit_game(world(), None, unreal.QuitPreference.QUIT, False)


def tick(_):
    try:
        if time.monotonic() > state['deadline']:
            raise TimeoutError('timeout')
        if state['wait'] > 0:
            state['wait'] -= 1
        else:
            state['wait'] = next(state['gen']) or 0
    except StopIteration:
        finish()
    except Exception:
        finish(traceback.format_exc())


os.makedirs(OUT, exist_ok=True)
state['gen'] = run()
state['h'] = unreal.register_slate_post_tick_callback(tick)
