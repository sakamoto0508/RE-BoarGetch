"""CRT UI：World Space UI（檻HPゲージ・施設サイン）を、固定カメラのEditorビューポートで撮影します（PIEは使いません。何も保存しません）。

  sh Tools/Verification/run_ue_gui.sh "$PWD/SourceArt/CRTUI/Scripts/capture_world_ui.py" -WUITag=before [-WUIGauge=/Game/REBoarGetch/BP/Widget/WBP_CageHealth] [-WUISet=cage|signs|all]
出力: Saved/Verification/CRTUI/c5/<Tag>/<名前>.png

- RetroRenderはプラグインのRetroRenderActorを一時的に置き、ゲームの既定（PS1＋CRT Overlay）をEditorプレビューで再現します（Levelは保存しません）。
  ゲーム中の低解像度描画（r.ScreenPercentage）はEditorでは使われないため、ゲームとまったく同じではありません。
- 檻HPゲージはBeginPlay前なのでHPを持ちません。検証用の関数で表示値（比率・残像・色・被弾・点滅）を直接渡し、カメラの方へ向けて撮ります。
  色と閾値はBP_CageのUCageVisualComponentの値をそのまま読みます。
"""
import os, time, traceback, unreal

ROOT = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())
args = unreal.SystemLibrary.get_command_line().split()
arg = lambda k, d: next((t.split('=', 1)[1] for t in args if t.startswith('-' + k + '=')), d)
TAG = arg('WUITag', 'before')
GAUGE = arg('WUIGauge', '/Game/REBoarGetch/BP/Widget/WBP_CageHealth')
SET = arg('WUISet', 'all')
QUICK = arg('WUIQuick', '0') == '1'
# default：GaugeMaterialを外し、WidgetComponentの既定Material（Widget3DPassThrough_Masked）で撮ります（変更前の再現用）。
GAUGE_MATERIAL = arg('WUIMaterial', 'bp')
OUT = os.path.join(ROOT, 'Saved/Verification/CRTUI/c5', TAG).replace('\\', '/')
L = unreal.BoarUIAuthoringLibrary
ues = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)
eas = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
RLIB = getattr(unreal, 'RetroRenderEditorLibrary', None)
state = {'gen': None, 'wait': 0, 'h': None, 'busy': False, 'deadline': time.monotonic() + 1800, 'log': []}

# 檻HPゲージの状態：(名前, 比率, 残像, 被弾, 点滅)。色はUCageVisualComponentの閾値で決めます。
CAGE_STATES = [('normal', 1.0, 1.0, 0.0, 0.0), ('damage', 0.72, 0.86, 1.0, 0.0), ('medium', 0.45, 0.52, 0.0, 0.0),
               ('low', 0.18, 0.24, 0.0, 1.0), ('low_dim', 0.18, 0.24, 0.0, 0.0)]
# 檻からの水平距離（cm）と目の高さ。ゲームの追従カメラの高さ（約3m）を基準にしています。
# farは広場側（Level中心の方向）から撮ります。檻の外側は壁・地形で遮られ、Stage01の広場では30m程度が見通せる最大距離です。
CAGE_DISTANCES = [('near', 800, 320, 1), ('mid', 1800, 420, 1), ('far', 3000, 520, -1)]


def shaders():
    if RLIB is None:
        yield 60
        return
    stable = 0
    while stable < 3:
        if RLIB.get_remaining_shader_jobs() > 0:
            RLIB.finish_shader_compilation()
            stable = 0
        else:
            stable += 1
        yield 5


def look(cam, target):
    d = target - cam
    return unreal.MathLibrary.find_look_at_rotation(cam, target) if d.length() > 0 else unreal.Rotator()


def retro_actor(on):
    for a in eas.get_all_level_actors():
        if a.get_class().get_name() == 'RetroRenderActor' and a.get_actor_label() == 'WUI_RetroPreview':
            eas.destroy_actor(a)
    if not on:
        return None
    a = eas.spawn_actor_from_class(unreal.RetroRenderActor, unreal.Vector(0, 0, 0))
    a.set_actor_label('WUI_RetroPreview')
    c = a.get_component_by_class(unreal.RetroRenderComponent)
    c.set_preset(unreal.RetroRenderPreset.PS1)
    c.set_crt_overlay(True)
    return a


def shot(name, cam, target, res=(1920, 1080)):
    ues.set_level_viewport_camera_info(cam, look(cam, target))
    for _ in range(3):
        for c in state.get('draw', []):
            L.draw_verification_widget_component(c)
        yield 6
    yield from shaders()
    world = ues.get_editor_world()
    unreal.SystemLibrary.execute_console_command(world, 'HighResShot %dx%d filename=%s/%s.png' % (res[0], res[1], OUT, name))
    yield 30


def cage_color(vis, f):
    if f <= vis.get_editor_property('low_threshold'):
        return vis.get_editor_property('gauge_low_color')
    if f <= vis.get_editor_property('medium_threshold'):
        return vis.get_editor_property('gauge_medium_color')
    return vis.get_editor_property('gauge_high_color')


def present(comp, vis, f, t, fl, p):
    # 毎回Componentが今持っているWidgetへ渡します（Actorの再登録でWidgetが作り直されることがあるため）。
    w = comp.get_user_widget_object()
    ok = L.set_verification_cage_presentation(w, f, t, cage_color(vis, f), fl, p)
    state['log'].append('present %s f=%.2f ok=%s' % (w.get_name() if w else None, f, ok))


def cage_level(level, prefix, full):
    unreal.EditorLoadingAndSavingUtils.load_map(level)
    yield 60
    yield from shaders()
    cage = next(a for a in eas.get_all_level_actors() if a.get_class().get_name() == 'BP_Cage_C')
    vis = cage.get_component_by_class(unreal.CageVisualComponent)
    comp = cage.get_component_by_class(unreal.WidgetComponent)
    state['log'].append('%s gauge class(level)=%s visual class=%s draw=%s' % (level, comp.get_editor_property('widget_class'),
                        vis.get_editor_property('gauge_widget_class'), comp.get_editor_property('draw_size')))
    cls = unreal.load_class(None, GAUGE + '.' + GAUGE.split('/')[-1] + '_C')
    # ゲージのClassはUCageVisualComponent経由で差し替えます（OnRegisterでWidget Componentへ渡され、Widgetが作り直されます）。
    if vis.get_editor_property('gauge_widget_class') != cls:
        vis.set_editor_property('gauge_widget_class', cls)
    if GAUGE_MATERIAL == 'default':
        vis.set_editor_property('gauge_material', None)
        comp.set_material(0, None)
    yield 10
    state['log'].append('gauge material=%s' % comp.get_material(0).get_name())
    comp.set_editor_property('manually_redraw', False)
    comp.set_editor_property('tick_when_offscreen', True)
    state['draw'] = [comp]
    g = comp.get_world_location()
    # 檻から見てLevel中心（プレイヤーが来る側）の方向にカメラを置きます。
    away = unreal.Vector(g.x, g.y, 0)
    away = away.normal() if away.length() > 1 else unreal.Vector(1, 0, 0)
    for retro in ([False] if QUICK else [False, True] if full else [True]):
        retro_actor(retro)
        yield 30
        rtag = 'ps1crt' if retro else 'off'
        dists = CAGE_DISTANCES if full else CAGE_DISTANCES[1:2]
        for dname, dist, eye, side in dists:
            cam = unreal.Vector(g.x + away.x * dist * side, g.y + away.y * dist * side, eye)
            comp.set_world_rotation(look(g, cam), False, False)
            states = CAGE_STATES if (dname == 'mid' or not full) else CAGE_STATES[:1] + CAGE_STATES[3:4]
            for sname, f, t, fl, p in states:
                present(comp, vis, f, t, fl, p)
                yield 4
                yield from shot('%s_%s_%s_%s' % (prefix, dname, sname, rtag), cam, g)
        if full:
            # 暗い背景：上から見下ろし、地面・木を背景にします。
            cam = unreal.Vector(g.x + away.x * 1400, g.y + away.y * 1400, g.z + 900)
            comp.set_world_rotation(look(g, cam), False, False)
            for sname, f, t, fl, p in (CAGE_STATES[0], CAGE_STATES[3]):
                present(comp, vis, f, t, fl, p)
                yield 4
                yield from shot('%s_ground_%s_%s' % (prefix, sname, rtag), cam, g)
            if retro:
                cam = unreal.Vector(g.x + away.x * 1800, g.y + away.y * 1800, 420)
                comp.set_world_rotation(look(g, cam), False, False)
                present(comp, vis, *CAGE_STATES[3][1:])
                for rname, res in (('720', (1280, 720)), ('1440', (2560, 1440))):
                    yield from shot('%s_mid_low_%s_%s' % (prefix, rtag, rname), cam, g, res)
    retro_actor(False)
    state['draw'] = []


def sign_level(level, prefix):
    unreal.EditorLoadingAndSavingUtils.load_map(level)
    yield 60
    yield from shaders()
    signs = sorted([a for a in eas.get_all_level_actors() if isinstance(a, unreal.FacilitySign)], key=lambda a: a.get_actor_label())
    state['draw'] = [s.get_component_by_class(unreal.WidgetComponent) for s in signs]
    for retro in (False, True):
        retro_actor(retro)
        yield 30
        rtag = 'ps1crt' if retro else 'off'
        for i, s in enumerate(signs):
            loc, fwd = s.get_actor_location(), s.get_actor_forward_vector()
            tier = str(s.get_editor_property('tier')).split('.')[-1].split(':')[0].lower()
            near, mid = (250, 700) if 'nameplate' in tier else (500, 1400)
            for dname, d in (('near', near), ('mid', mid)):
                cam = unreal.Vector(loc.x + fwd.x * d, loc.y + fwd.y * d, max(loc.z, 160) + (40 if dname == 'near' else 120))
                yield from shot('%s_%d_%s_%s_%s' % (prefix, i, tier, dname, rtag), cam, loc)
            state['log'].append('%s sign %d %s tier=%s title=%s sub=%s' % (level, i, s.get_actor_label(), tier,
                                s.get_editor_property('title'), s.get_editor_property('subtitle')))
    retro_actor(False)
    state['draw'] = []


def run():
    os.makedirs(OUT, exist_ok=True)
    unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).editor_set_game_view(True)
    if SET in ('cage', 'all'):
        yield from cage_level('/Game/REBoarGetch/Levels/Stage01/L_Stage01', 'cage_s1', True)
        if not QUICK:
            yield from cage_level('/Game/REBoarGetch/Levels/Stage02/L_Stage02', 'cage_s2', False)
    if SET in ('signs', 'all'):
        yield from sign_level('/Game/REBoarGetch/Levels/GadgetLab/L_GadgetLab_Redesign_ArtPass', 'sign_lab')
        yield from sign_level('/Game/REBoarGetch/Levels/Archive/L_Archive_Redesign_ArtPass', 'sign_archive')


def finish(err=None):
    if state['h'] is not None:
        unreal.unregister_slate_post_tick_callback(state['h'])
        state['h'] = None
    with open(os.path.join(OUT, 'capture_log.txt'), 'w', encoding='utf-8') as f:
        f.write('gauge=%s\nerror=%s\n%s\n' % (GAUGE, err, '\n'.join(state['log'])))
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
