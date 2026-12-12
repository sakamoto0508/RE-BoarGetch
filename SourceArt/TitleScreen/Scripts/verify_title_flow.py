"""起動フロー（L_Title → イントロ → ロゴ → PRESS START → Lobby）をゲーム（-game）で実際に動かして確かめる（PIEは使わない）。

    sh SourceArt/TitleScreen/Scripts/verify_title_flow.sh <scenario> [-ResX=960 -ResY=540]

scenario:
- normal: イントロを最後まで見る → 背景ループを3周 → 決定でLobbyへ。連番PNG（UI込み）を撮る。
- skip:   イントロ3秒でEnterスキップ → ロゴ登場中にEnter連打・長押し → 入力待ちでゲームパッドSTARTを押してLobbyへ。
- race:   イントロの最終フレーム付近で ○（Gamepad_FaceButton_Right）を長押し → 入力待ちで止まることを確かめる → Spaceで遷移。
- perf:   撮影なし・実時間で、イントロ・背景ループ・遷移のフレーム時間を測り、入力待ちで1枚撮る。
- timing: 撮影なし・実時間で、3秒でスキップし、ロゴ登場（UMG Animation）からPRESS START表示までの実時間を記録する。
- options: オプションの開閉・音量・セーブリセット（中止／保存失敗／成功）を、マウス・キーボード・ゲームパッドの入力で一通り操作し、
  出力音の大きさも測ってからLobbyへ進む。画像は Saved/TitleScreen/options/。分けたSavedフォルダで動く（verify_title_flow.sh を参照）。
- options_restart: options の後に起動し直し、音量とリセット後の進行が残っていることを確かめる。

UMG AnimationはSlateの実時間で進むので、固定タイムステップの撮影（normal/skip/race）では重いフレームの分だけ速く進む。実際の速さは timing で確かめる。

入力はSlateへキーイベントとして送る（実機と同じくGameViewport → PlayerController::InputKeyを通る）。
結果は [TitleVerify] で始まるログ行と Saved/TitleScreen/frames/<scenario>/ の連番PNG。Map・アセットは保存しない。
"""
import array
import glob
import hashlib
import os
import time
import traceback
import wave

import unreal

L = unreal.BoarUIAuthoringLibrary
PROJECT_DIR = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())
OUT_ROOT = os.path.join(PROJECT_DIR, 'Saved/TitleScreen/frames')
TITLE_MAP = 'L_Title'
LOBBY_MAP = 'L_Lobby_Redesign'
DEADLINE_SECONDS = 3000
CAPTURE_EVERY = 2  # 30fps固定のTickで2 Tickに1枚 = 15fpsの確認用連番
S = unreal.BoarTitleState


def arg(name, default):
    for tok in unreal.SystemLibrary.get_command_line().split():
        if tok.startswith('-%s=' % name):
            return tok.split('=', 1)[1].strip('"')
    return default


def log(msg):
    unreal.log_warning('[TitleVerify] ' + msg)


def find_world(name):
    for w in unreal.ObjectIterator(unreal.World):
        if w.get_name() == name and w.get_outer() is not None and unreal.GameplayStatics.get_player_controller(w, 0) is not None:
            return w
    return None


def title_pc():
    w = find_world(TITLE_MAP)
    pc = unreal.GameplayStatics.get_player_controller(w, 0) if w else None
    return pc if isinstance(pc, unreal.BoarTitlePlayerController) else None


def state():
    pc = title_pc()
    return pc.get_title_state() if pc else None


def players():
    w = find_world(TITLE_MAP)
    out = {}
    if w is None:
        return out
    for a in unreal.GameplayStatics.get_all_actors_of_class(w, unreal.LevelSequenceActor):
        seq = a.get_sequence()
        if seq is not None:
            out[seq.get_name()] = a.sequence_player
    return out


def frame_of(player):
    return player.get_current_time().time.frame_number.value


def title_widgets():
    return [o for o in unreal.ObjectIterator(unreal.BoarTitleWidget) if not o.get_name().startswith('Default__')]


def widget_part(name):
    """表示中のタイトルWidget（WidgetTreeの外側がBoarTitleWidgetのインスタンス）の部品を名前で探す。"""
    for o in unreal.ObjectIterator(unreal.Widget):
        if o.get_name() != name:
            continue
        tree = o.get_outer()
        owner = tree.get_outer() if tree else None
        if isinstance(owner, unreal.BoarTitleWidget) and not owner.get_name().startswith('Default__'):
            return o
    return None


def visible(widget):
    return widget is not None and widget.get_visibility() not in (unreal.SlateVisibility.COLLAPSED, unreal.SlateVisibility.HIDDEN)


def counts():
    w = find_world(TITLE_MAP) or find_world(LOBBY_MAP)
    if w is None:
        return 'no world'
    actors = unreal.GameplayStatics.get_all_actors_of_class(w, unreal.Actor)
    comps = {'Audio': 0, 'Niagara': 0, 'ParticleSystem': 0}
    for a in actors:
        comps['Audio'] += len(a.get_components_by_class(unreal.AudioComponent))
        comps['Niagara'] += len(a.get_components_by_class(unreal.NiagaraComponent))
        comps['ParticleSystem'] += len(a.get_components_by_class(unreal.ParticleSystemComponent))
    return 'actors=%d audio=%d niagara=%d cascade=%d widgets=%d' % (len(actors), comps['Audio'], comps['Niagara'], comps['ParticleSystem'], len(title_widgets()))


class Recorder:
    """状態の変化をTick番号つきで記録し、指定Tickで連番PNGを撮る。"""

    def __init__(self, scenario, capture):
        self.tick = 0
        self.started = time.monotonic()
        self.last_state = None
        self.capture = capture
        self.shot = 0
        self.skipped = 0
        self.out = os.path.join(OUT_ROOT, scenario)
        if capture:
            os.makedirs(self.out, exist_ok=True)
            for f in os.listdir(self.out):
                if f.endswith('.png'):
                    os.remove(os.path.join(self.out, f))
        self.events = []
        self.logo_seen = False
        self.press_seen = False

    def step(self, shoot):
        self.tick += 1
        s = state()
        if s != self.last_state:
            self.note('state %s' % (s.name if s is not None else 'None'))
            self.last_state = s
        if not self.logo_seen and visible(widget_part('LogoImage')):
            self.logo_seen = True
            self.note('logo visible')
        if not self.press_seen and visible(widget_part('PressStartText')):
            self.press_seen = True
            self.note('press start visible')
        if self.capture and shoot and self.tick % CAPTURE_EVERY == 0:
            path = os.path.join(self.out, 'f%05d.png' % self.shot).replace(os.sep, '/')
            if L.request_verification_screenshot(path, True):
                self.shot += 1
            else:
                self.skipped += 1

    def note(self, what):
        intro = players().get('LS_Title_Intro')
        loop = players().get('LS_Title_IdleLoop')
        where = ''
        if intro is not None:
            where += ' intro=%d%s' % (frame_of(intro), '(playing)' if intro.is_playing() else '')
        if loop is not None:
            where += ' loop=%d%s' % (frame_of(loop), '(playing)' if loop.is_playing() else '')
        self.events.append((self.tick, what))
        log('t=%d real=%.3fs %s%s' % (self.tick, time.monotonic() - self.started, what, where))


def press(key, label, rec):
    rec.note('press %s' % label)
    L.simulate_key_hold(key, 0)


def hold(key, label, repeats, rec):
    rec.note('hold %s repeats=%d' % (label, repeats))
    L.simulate_key_hold(key, repeats)


def wait_title(rec, shoot):
    while title_pc() is None:
        yield 1
    while state() in (None, S.LOADING):
        rec.step(shoot)
        yield 0


def wait_state(rec, target, shoot, limit):
    for _ in range(limit):
        if state() == target:
            return
        rec.step(shoot)
        yield 0
    raise RuntimeError('state %s not reached in %d ticks (now %s)' % (target, limit, state()))


def ticks(rec, n, shoot):
    for _ in range(n):
        rec.step(shoot)
        yield 0


def watch_lobby(rec, shoot, limit):
    """遷移の完了を待ち、Lobbyにタイトルの物が残っていないことを確かめる。"""
    for _ in range(limit):
        if find_world(LOBBY_MAP) is not None:
            break
        rec.step(shoot)
        yield 0
    else:
        raise RuntimeError('Lobby did not open')
    rec.note('lobby world opened')
    for _ in range(150):
        rec.step(shoot)
        yield 0
    unreal.SystemLibrary.collect_garbage()
    yield 5
    w = find_world(LOBBY_MAP)
    pc = unreal.GameplayStatics.get_player_controller(w, 0)
    log('lobby pc=%s title_world_alive=%s title_widgets=%d %s' % (
        pc.get_class().get_name(), find_world(TITLE_MAP) is not None, len(title_widgets()), counts()))
    w = None
    pc = None


def scenario_normal(rec):
    yield from wait_title(rec, True)
    yield from wait_state(rec, S.WAITING_FOR_INPUT, True, 900)
    yield from ticks(rec, 90, True)
    # 背景ループ3周。各周の先頭で常駐物の数を記録する（周回で増えないこと）。
    loop = players()['LS_Title_IdleLoop']
    last = frame_of(loop)
    wraps = 0
    log('loop start %s' % counts())
    for _ in range(600 * 3 + 60):
        f = frame_of(loop)
        if f < last:
            wraps += 1
            rec.note('loop wrapped #%d %s' % (wraps, counts()))
        last = f
        # 1周目の継ぎ目の前後だけ撮る（ループ動画用）。
        rec.step(wraps == 0 or (wraps == 1 and f < 60))
        yield 0
    loop = None
    log('loop wraps=%d' % wraps)
    press('Enter', 'Enter', rec)
    for i in range(12):
        rec.step(True)
        if i % 3 == 2:
            press('Enter', 'Enter (mash during transition)', rec)
        yield 0
    yield from watch_lobby(rec, True, 300)


def scenario_skip(rec):
    yield from wait_title(rec, True)
    yield from ticks(rec, 90, True)
    # 長押しでスキップ（押下＋キーリピート30回）。同じフレームでさらに2回押す（ロゴ登場は同じフレームでは終わらない）。
    hold('Enter', 'Enter (skip)', 30, rec)
    press('Enter', 'Enter (mash, same frame)', rec)
    press('Enter', 'Enter (mash, same frame)', rec)
    log('after skip frame: state=%s' % state().name)
    # ロゴ登場が終わるまで（入力待ちになるまで）毎フレーム押し続ける。
    mashed = 0
    while state() == S.INTRO:
        press('Enter', 'Enter (mash during logo)', rec)
        mashed += 1
        rec.step(True)
        yield 0
    log('mashed during logo=%d, then state=%s' % (mashed, state().name))
    if state() != S.WAITING_FOR_INPUT:
        raise RuntimeError('skip or mash went past WaitingForInput: %s' % state())
    yield from ticks(rec, 60, True)
    log('after skip+mash: state=%s world=%s' % (state().name, 'title' if find_world(TITLE_MAP) else 'other'))
    press('Gamepad_Special_Right', 'Gamepad START', rec)
    yield from ticks(rec, 3, True)
    press('Gamepad_FaceButton_Right', 'Gamepad Circle (mash during transition)', rec)
    yield from watch_lobby(rec, True, 300)


def scenario_race(rec):
    """イントロの最終フレーム（自然終了の通知と同じ頃）に ○ を長押しし、入力待ちで止まって遷移しないことを確かめる。"""
    yield from wait_title(rec, False)
    last = players()['LS_Title_Intro'].get_frame_duration() - 1
    while frame_of(players()['LS_Title_Intro']) < last - 1:
        rec.step(False)
        yield 0
    rec.note('intro at last frame - 1')
    rec.step(True)
    yield 0
    hold('Gamepad_FaceButton_Right', 'Gamepad Circle at intro end', 20, rec)
    log('after hold: state=%s' % state().name)
    yield from ticks(rec, 40, True)
    if state() != S.WAITING_FOR_INPUT:
        raise RuntimeError('hold at intro end did not stop at WaitingForInput: %s' % state())
    log('after race: state=%s world=%s' % (state().name, 'title' if find_world(TITLE_MAP) else 'other'))
    press('SpaceBar', 'Space', rec)
    yield from watch_lobby(rec, True, 300)


def scenario_perf(rec):
    yield from wait_title(rec, False)
    samples = {}

    def sample(bucket):
        w = find_world(TITLE_MAP) or find_world(LOBBY_MAP)
        if w is not None:
            samples.setdefault(bucket, []).append((rec.tick, unreal.GameplayStatics.get_world_delta_seconds(w)))

    while state() == S.INTRO:
        sample('intro')
        rec.step(False)
        yield 0
    for _ in range(60):
        sample('logo')
        rec.step(False)
        yield 0
    t0 = time.monotonic()
    while time.monotonic() - t0 < 25.0:
        sample('loop')
        rec.step(False)
        yield 0
    # 静止画は計測の後に撮る（1920x1080のスクリーンショットは重く、計測に混ざるため）。
    path = os.path.join(PROJECT_DIR, 'Saved/TitleScreen/title_waiting.png').replace(os.sep, '/')
    L.request_verification_screenshot(path, True)
    log('still %s' % path)
    yield from ticks(rec, 10, False)
    press('Enter', 'Enter', rec)
    for _ in range(400):
        sample('transition')
        if find_world(LOBBY_MAP) is not None:
            break
        rec.step(False)
        yield 0
    for name, xs in samples.items():
        dts = sorted(dt for _, dt in xs)
        slow = [(t, round(dt * 1000, 1)) for t, dt in xs if dt > 1.0 / 30]
        if dts:
            log('perf %s frames=%d avg=%.2fms p95=%.2fms max=%.2fms over33ms=%d %s' % (
                name, len(dts), 1000 * sum(dts) / len(dts), 1000 * dts[max(0, int(len(dts) * 0.95) - 1)], 1000 * dts[-1], len(slow), slow[:8]))
    yield from watch_lobby(rec, False, 300)


def scenario_timing(rec):
    """実時間で動かし、スキップからロゴ登場（UMG Animation）完了・PRESS START表示までの実時間を記録する。"""
    yield from wait_title(rec, False)
    t0 = time.monotonic()
    while time.monotonic() - t0 < 3.0:
        rec.step(False)
        yield 0
    press('Enter', 'Enter (skip)', rec)
    yield from wait_state(rec, S.WAITING_FOR_INPUT, False, 600)
    yield from ticks(rec, 120, False)
    press('Enter', 'Enter', rec)
    yield from watch_lobby(rec, False, 600)


# ---------------------------------------------------------------- オプション
OPTIONS_OUT = os.path.join(PROJECT_DIR, 'Saved/TitleScreen/options')
SAVED_DIR = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_saved_dir())
SAVE_FILE = os.path.join(SAVED_DIR, 'SaveGames/REBoarGetch_Progress.sav')
PANEL_SETTLE_SECONDS = 0.8   # 開閉・画面の表示演出が終わるまで
RECORD_SECONDS = 4.0
failures = []


def check(what, ok, detail=''):
    log('%s %s %s' % ('OK  ' if ok else 'FAIL', what, detail))
    if not ok:
        failures.append(what)


def screen_part(owner_class, name):
    """画面に出ている owner_class のWidgetの部品を名前で探す。"""
    for o in unreal.ObjectIterator(unreal.Widget):
        if o.get_name() != name:
            continue
        tree = o.get_outer()
        owner = tree.get_outer() if tree else None
        if isinstance(owner, owner_class) and not owner.get_name().startswith('Default__') and owner.is_in_viewport():
            return o
    return None


def game():
    w = find_world(TITLE_MAP) or find_world(LOBBY_MAP)
    return unreal.GameplayStatics.get_game_instance(w)


def audio():
    return next(o for o in unreal.ObjectIterator(unreal.BoarAudioManagerSubsystem) if o.get_outer() == game())


def volumes_of(world):
    owner = unreal.GameplayStatics.get_game_instance(world)
    a = next(o for o in unreal.ObjectIterator(unreal.BoarAudioManagerSubsystem) if o.get_outer() == owner)
    return round(a.get_bgm_volume(), 2), round(a.get_sound_effect_volume(), 2)


def volumes():
    return volumes_of(find_world(TITLE_MAP) or find_world(LOBBY_MAP))


def progress():
    """メモリ上の進行を1行にまとめる（比較・記録用）。"""
    p = game().get_progress()
    out = []
    for name in ('captured_boar_history', 'archive_display_boar_ids', 'captured_boar_unique_ids', 'special_coin_ids', 'cleared_stage_ids',
                 'unlocked_gadget_ids', 'gadget_loadout'):
        out.append('%s=%s' % (name, sorted(str(i) for i in p.get_editor_property(name))))
    out.append('last_stage=%s' % p.get_editor_property('last_attempted_stage_id'))
    return ' '.join(out)


def save_hash():
    with open(SAVE_FILE, 'rb') as f:
        return hashlib.md5(f.read()).hexdigest()[:8]


def seconds(n):
    t0 = time.monotonic()
    while time.monotonic() - t0 < n:
        yield 0


def still(name):
    os.makedirs(OPTIONS_OUT, exist_ok=True)
    L.request_verification_screenshot(os.path.join(OPTIONS_OUT, name + '.png').replace(os.sep, '/'), True)
    yield 5


def click_widget(part):
    """実機のマウスと同じく、重ねてから押す（Buttonはホバーしていないクリックを決定にしない）。"""
    return part is not None and L.simulate_mouse_move_over_widget(part) is not None and L.simulate_left_click_on_widget(part)


def click(owner_class, name):
    return click_widget(screen_part(owner_class, name))


def loudness(label):
    """いま鳴っている音をゲームの最終出力から録音し、大きさ（RMS、-1〜1の振幅）を返す。"""
    yield from seconds(0.5)  # 音量を変える前に鳴り始めた操作音の残りを入れない
    w = find_world(TITLE_MAP) or find_world(LOBBY_MAP)
    unreal.AudioMixerLibrary.start_recording_output(w, RECORD_SECONDS)
    yield from seconds(RECORD_SECONDS)
    unreal.AudioMixerLibrary.stop_recording_output(w, unreal.AudioRecordingExportType.WAV_FILE, label, OPTIONS_OUT.replace(os.sep, '/'))
    yield from seconds(1.0)
    files = glob.glob(os.path.join(OPTIONS_OUT, label + '*.wav'))
    if not files:
        log('recording missing: ' + label)
        return None
    with wave.open(files[0], 'rb') as f:
        data = array.array('h', f.readframes(f.getnframes()))
    rms = (sum(v * v for v in data) / max(1, len(data))) ** 0.5 / 32768.0
    log('loudness %s rms=%.5f peak=%.4f volumes=%s' % (label, rms, max(map(abs, data), default=0) / 32768.0, volumes()))
    return rms


def set_slider(name, left_presses, right_presses):
    part = screen_part(unreal.BoarTitleOptionsWidget, name)
    part.set_keyboard_focus()
    L.simulate_key_hold('Left', left_presses)
    if right_presses:
        L.simulate_key_hold('Right', right_presses)


def open_reset_confirm():
    click(unreal.BoarTitleOptionsWidget, 'ResetButton')


def scenario_options(rec):
    for old in glob.glob(os.path.join(OPTIONS_OUT, '*.*')):
        os.remove(old)
    opt, dlg = unreal.BoarTitleOptionsWidget, unreal.BoarConfirmationWidget
    yield from wait_title(rec, False)
    log('saved dir %s progress %s' % (SAVED_DIR, progress()))
    check('初回起動の音量は100%', volumes() == (1.0, 1.0), volumes())
    L.simulate_key_hold('M', 0)
    check('イントロ中はオプションを開けない', state() == S.INTRO, state())
    check('イントロ中はボタンを出さない', not visible(widget_part('OptionsButton')))
    press('Enter', 'Enter (skip)', rec)
    yield from wait_state(rec, S.WAITING_FOR_INPUT, False, 600)
    yield from seconds(PANEL_SETTLE_SECONDS)
    check('入力待ちでボタンを表示', visible(widget_part('OptionsButton')))
    yield from still('1_title')
    both = yield from loudness('a_bgm100_se100')

    # ---- 開閉
    check('ボタンのクリックがWidgetに届く', click_widget(widget_part('OptionsButton')))
    check('クリックで開く', state() == S.OPTIONS, state())
    yield from seconds(PANEL_SETTLE_SECONDS)
    check('初期FocusはBGM', screen_part(opt, 'Slider_BGM').has_keyboard_focus())
    yield from still('2_options')
    for key in ('Enter', 'SpaceBar', 'Gamepad_FaceButton_Right', 'Gamepad_Special_Right'):
        L.simulate_key_hold(key, 3)
    check('スライダー上の決定キーで開始しない', state() == S.OPTIONS, state())
    click_widget(widget_part('OptionsButton'))
    check('もう一度クリックで閉じる', state() == S.WAITING_FOR_INPUT, state())
    yield from seconds(PANEL_SETTLE_SECONDS)
    check('閉じたパネルは非表示', screen_part(opt, 'Slider_BGM') is None or not screen_part(opt, 'Slider_BGM').is_visible()
          or not [o for o in unreal.ObjectIterator(opt) if o.is_in_viewport() and o.is_visible()])
    for _ in range(9):
        click_widget(widget_part('OptionsButton'))
        yield 1
    yield from seconds(PANEL_SETTLE_SECONDS)
    shown = [o for o in unreal.ObjectIterator(opt) if o.is_in_viewport() and o.is_visible()]
    check('9回連打の後は開いた状態で一致', state() == S.OPTIONS and len(shown) == 1, '%s shown=%d' % (state(), len(shown)))
    L.simulate_key_hold('Escape', 0)
    check('Escapeで閉じる', state() == S.WAITING_FOR_INPUT, state())
    L.simulate_key_hold('Gamepad_FaceButton_Top', 0)
    check('ゲームパッド△で開く', state() == S.OPTIONS, state())
    L.simulate_key_hold('Gamepad_FaceButton_Bottom', 0)
    check('ゲームパッド×で閉じる', state() == S.WAITING_FOR_INPUT, state())
    L.simulate_key_hold('M', 0)
    yield from seconds(PANEL_SETTLE_SECONDS)

    # ---- 音量
    check('SEスライダーの中央をクリック', click(opt, 'Slider_SE'))
    yield 2
    check('SEだけが約50%になる', volumes()[0] == 1.0 and 0.4 < volumes()[1] < 0.6, volumes())
    yield from still('3_options_se50')
    set_slider('Slider_BGM', 200, 0)
    set_slider('Slider_SE', 0, 200)
    check('BGM 0%・SE 100%', volumes() == (0.0, 1.0), volumes())
    se_only = yield from loudness('b_bgm0_se100')
    set_slider('Slider_SE', 200, 0)
    check('BGM 0%・SE 0%', volumes() == (0.0, 0.0), volumes())
    silent = yield from loudness('c_bgm0_se0')
    set_slider('Slider_BGM', 0, 200)
    bgm_only = yield from loudness('d_bgm100_se0')
    if None not in (both, se_only, silent, bgm_only):
        check('両方0%は無音', silent < 0.0005, silent)
        check('BGMだけ消してもSEは鳴る', se_only > 0.001, se_only)
        check('SEだけ消してもBGMは鳴り、0%から復帰する', bgm_only > 0.001, bgm_only)
    set_slider('Slider_SE', 0, 200)
    set_slider('Slider_SE', 6, 0)
    set_slider('Slider_BGM', 200, 0)
    chosen = volumes()
    log('chosen volumes %s' % (chosen,))

    # ---- セーブリセット：中止
    before, before_progress = save_hash(), progress()
    open_reset_confirm()
    check('リセットを押すと確認になる', state() == S.RESET_CONFIRM, state())
    check('押しただけではセーブが変わらない', save_hash() == before and progress() == before_progress)
    yield from seconds(PANEL_SETTLE_SECONDS)
    check('初期Focusはキャンセル', screen_part(dlg, 'Button_No').has_keyboard_focus())
    yield from still('4_reset_confirm')
    click_widget(widget_part('OptionsButton'))
    click_widget(screen_part(opt, 'Slider_SE'))
    L.simulate_key_hold('M', 0)
    L.simulate_key_hold('Gamepad_Special_Right', 0)
    check('確認中は背後を操作できない', state() == S.RESET_CONFIRM and volumes() == chosen, '%s %s' % (state(), volumes()))
    screen_part(dlg, 'Button_No').set_keyboard_focus()
    L.simulate_key_hold('Enter', 0)
    yield 2
    check('初期Focusのまま決定すると中止', state() == S.OPTIONS and save_hash() == before and progress() == before_progress, state())
    check('中止後はリセットの項目へFocusが戻る', screen_part(opt, 'ResetButton').has_keyboard_focus())
    L.simulate_key_hold('Gamepad_FaceButton_Right', 0)
    yield 2
    check('ゲームパッド○で確認を開く', state() == S.RESET_CONFIRM, state())
    L.simulate_key_hold('Gamepad_DPad_Down', 0)
    check('十字キー下で「削除する」へ移る', screen_part(dlg, 'Button_Yes').has_keyboard_focus())
    L.simulate_key_hold('Gamepad_FaceButton_Bottom', 0)
    yield 2
    check('ゲームパッド×で中止', state() == S.OPTIONS and save_hash() == before, state())

    # ---- セーブリセット：保存失敗
    w = find_world(TITLE_MAP)
    unreal.SystemLibrary.execute_console_command(w, 'Boar.Save.SimulateFailure 1')
    open_reset_confirm()
    yield 3
    click(dlg, 'Button_Yes')
    yield from seconds(PANEL_SETTLE_SECONDS)
    check('保存失敗は結果画面になる', state() == S.RESET_RESULT, state())
    check('保存失敗ではディスクもメモリも変わらない', save_hash() == before and progress() == before_progress)
    yield from still('5_reset_failed')
    L.simulate_key_hold('Enter', 0)
    yield 2
    check('失敗通知を閉じるとパネルへ戻る', state() == S.OPTIONS, state())
    unreal.SystemLibrary.execute_console_command(w, 'Boar.Save.SimulateFailure 0')

    # ---- セーブリセット：成功
    open_reset_confirm()
    yield 3
    yes = screen_part(dlg, 'Button_Yes')
    click_widget(yes)
    click_widget(yes)
    L.simulate_key_hold('Enter', 0)
    yield from seconds(PANEL_SETTLE_SECONDS)
    log('after reset state=%s save %s -> %s' % (state(), before, save_hash()))
    check('成功するとセーブが初期化される', save_hash() != before and progress() != before_progress, progress())
    check('リセットで音量は変わらない', volumes() == chosen, volumes())
    yield from still('6_reset_succeeded')
    if state() == S.RESET_RESULT:
        L.simulate_key_hold('Enter', 0)
        yield 2
    check('削除の決定でLobbyへ進まない', state() == S.OPTIONS, state())
    L.simulate_key_hold('Escape', 0)
    yield from seconds(PANEL_SETTLE_SECONDS)
    for path in glob.glob(os.path.join(SAVED_DIR, 'Config/*/GameUserSettings.ini')):
        with open(path, encoding='utf-8-sig', errors='replace') as f:
            log('ini %s %s' % (os.path.basename(os.path.dirname(path)), [x.strip() for x in f if 'Volume' in x]))

    # ---- 開始とLobby
    press('Enter', 'Enter (start)', rec)
    check('閉じた後の決定で開始する', state() == S.TRANSITIONING, state())
    L.simulate_key_hold('M', 0)
    click_widget(widget_part('OptionsButton'))
    check('遷移の開始後はオプションを開けない', state() == S.TRANSITIONING, state())
    yield from watch_lobby(rec, False, 3000)
    check('Lobbyでも音量を維持', volumes() == chosen, volumes())
    check('BGM 0%でもLobbyのBGMは再生状態', audio().is_bgm_playing())
    yield from loudness('e_lobby_bgm0')
    audio().set_bgm_volume(1.0)
    back = yield from loudness('f_lobby_bgm100')
    check('LobbyのBGMが0%から復帰する', back is None or back > 0.001, back)
    audio().set_bgm_volume(chosen[0])
    log('lobby progress %s' % progress())
    log('RESULT failures=%s' % failures)


def scenario_options_restart(rec):
    yield from wait_title(rec, False)
    log('restart volumes %s progress %s' % (volumes(), progress()))
    check('起動し直してもBGM 0%', volumes()[0] == 0.0, volumes())
    check('起動し直してもSEは途中の値', 0.0 < volumes()[1] < 1.0, volumes())
    check('起動し直しても進行は初期状態', game().get_special_coin_count() == 0)
    press('Enter', 'Enter (skip)', rec)
    yield from wait_state(rec, S.WAITING_FOR_INPUT, False, 600)
    L.simulate_key_hold('M', 0)
    yield from seconds(PANEL_SETTLE_SECONDS)
    yield from still('7_restart_options')
    # 進行を初期状態に戻した後も、Stageで始められること。
    unreal.GameplayStatics.open_level(find_world(TITLE_MAP), 'L_Stage01')
    while find_world('L_Stage01') is None:
        yield 1
    yield from seconds(3.0)
    pawn = unreal.GameplayStatics.get_player_pawn(find_world('L_Stage01'), 0)
    gadgets = pawn.get_component_by_class(unreal.GadgetComponent) if pawn else None
    log('stage pawn=%s slots=%s' % (pawn.get_name() if pawn else None, [str(gadgets.get_gadget_slot_class(i)) for i in range(4)] if gadgets else None))
    log('stage volumes %s' % (volumes_of(find_world('L_Stage01')),))
    log('RESULT failures=%s' % failures)


SCENARIOS = {'options': scenario_options, 'options_restart': scenario_options_restart, 'normal': scenario_normal, 'skip': scenario_skip, 'race': scenario_race, 'perf': scenario_perf, 'timing': scenario_timing}


def run():
    name = arg('TitleVerify', 'normal')
    rec = Recorder(name, name not in ('perf', 'timing', 'options', 'options_restart'))
    log('scenario %s' % name)
    yield from SCENARIOS[name](rec)
    log('shots=%d skipped=%d' % (rec.shot, rec.skipped))
    log('COMPLETE %s' % name)


st = {'gen': None, 'wait': 0, 'h': None, 'busy': False, 'deadline': time.monotonic() + DEADLINE_SECONDS}


def finish(err=None):
    if st['h'] is not None:
        unreal.unregister_slate_post_tick_callback(st['h'])
        st['h'] = None
    if err:
        unreal.log_error('[TitleVerify] ' + err)
    w = find_world(LOBBY_MAP) or find_world(TITLE_MAP) or find_world('L_Stage01')
    unreal.SystemLibrary.execute_console_command(w, 'quit')


def tick(_dt):
    if st['busy']:
        return
    st['busy'] = True
    try:
        if time.monotonic() > st['deadline']:
            raise TimeoutError('timeout')
        if st['wait'] > 0:
            st['wait'] -= 1
            return
        st['wait'] = next(st['gen']) or 0
    except StopIteration:
        finish()
    except Exception:
        finish(traceback.format_exc())
    finally:
        st['busy'] = False


st['gen'] = run()
st['h'] = unreal.register_slate_post_tick_callback(tick)
