"""発見アイコンを、固定カメラのEditorビューポートで撮影します（PIEは使いません。何も保存しません）。

  sh Tools/Verification/run_ue_gui.sh "$PWD/SourceArt/BoarDiscoveryIcon/Scripts/capture_discovery_icon.py"
出力: Saved/Verification/DiscoveryIcon/<名前>.png

- L_Stage01の檻の近くへBP_NormalBoar／BP_RedBoar／BP_BlueBoarを一時的に並べ、BoarUIAuthoringLibrary.preview_verification_discovery_iconで
  ポップアップの各時刻の見た目を止めて撮ります（Levelは保存しません）。
- RetroRenderはRetroRenderActorを一時的に置き、ゲームの既定（PS1＋CRT Overlay）をEditorプレビューで再現します。
"""
import os, time, traceback, unreal

ROOT = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())
OUT = os.path.join(ROOT, 'Saved/Verification/DiscoveryIcon').replace('\\', '/')
L = unreal.BoarUIAuthoringLibrary
ues = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)
eas = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
RLIB = getattr(unreal, 'RetroRenderEditorLibrary', None)
BOARS = ['/Game/REBoarGetch/BP/Boar/BP_NormalBoar', '/Game/REBoarGetch/BP/Boar/BP_RedBoar', '/Game/REBoarGetch/BP/Boar/BP_BlueBoar']
state = {'gen': None, 'wait': 0, 'h': None, 'busy': False, 'deadline': time.monotonic() + 1200, 'log': []}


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


def retro_actor(on):
    for a in eas.get_all_level_actors():
        if a.get_class().get_name() == 'RetroRenderActor' and a.get_actor_label() == 'DI_RetroPreview':
            eas.destroy_actor(a)
    if not on:
        return
    a = eas.spawn_actor_from_class(unreal.RetroRenderActor, unreal.Vector(0, 0, 0))
    a.set_actor_label('DI_RetroPreview')
    c = a.get_component_by_class(unreal.RetroRenderComponent)
    c.set_preset(unreal.RetroRenderPreset.PS1)
    c.set_crt_overlay(True)


def shot(name, cam, target):
    ues.set_level_viewport_camera_info(cam, unreal.MathLibrary.find_look_at_rotation(cam, target))
    yield 10
    yield from shaders()
    world = ues.get_editor_world()
    unreal.SystemLibrary.execute_console_command(world, 'HighResShot 1920x1080 filename=%s/%s.png' % (OUT, name))
    yield 30


def pose(icons, times):
    for comp, t in zip(icons, times):
        ok = L.preview_verification_discovery_icon(comp, t)
        state['log'].append('preview %s t=%.2f ok=%s loc=%s' % (comp.get_owner().get_actor_label(), t, ok, comp.get_world_location()))


def run():
    os.makedirs(OUT, exist_ok=True)
    unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).editor_set_game_view(True)
    unreal.EditorLoadingAndSavingUtils.load_map('/Game/REBoarGetch/Levels/Stage01/L_Stage01')
    yield 60
    yield from shaders()
    cage = next(a for a in eas.get_all_level_actors() if a.get_class().get_name() == 'BP_Cage_C')
    c = cage.get_actor_location()
    # 檻からLevel中心の方向へ6m出た広場に、3種を横一列に置きます。
    away = unreal.Vector(-c.x, -c.y, 0)
    away = away.normal() if away.length() > 1 else unreal.Vector(1, 0, 0)
    side = unreal.Vector(-away.y, away.x, 0)
    base = unreal.Vector(c.x + away.x * 600, c.y + away.y * 600, c.z)
    icons = []
    for i, path in enumerate(BOARS):
        cls = unreal.EditorAssetLibrary.load_blueprint_class(path)
        half = unreal.get_default_object(cls).get_component_by_class(unreal.CapsuleComponent)
        z = c.z + (half.get_unscaled_capsule_half_height() if half else 60) + 5
        loc = unreal.Vector(base.x + side.x * (i - 1) * 220, base.y + side.y * (i - 1) * 220, z)
        boar = eas.spawn_actor_from_class(cls, loc, unreal.MathLibrary.find_look_at_rotation(loc, loc + away))
        boar.set_actor_label('DI_' + path.split('_')[-1])
        icons.append(boar.get_component_by_class(unreal.BoarDiscoveryIconComponent))
    yield 30
    yield from shaders()
    center = unreal.Vector(base.x, base.y, c.z + 120)
    # 最初の1枚はアイコンの描画準備が間に合わず映らないことがあるため、捨て撮りします。
    pose(icons, (0.4, 0.4, 0.4))
    yield from shot('_warmup', unreal.Vector(base.x + away.x * 650, base.y + away.y * 650, c.z + 300), center)
    for retro in (False, True):
        retro_actor(retro)
        yield 30
        tag = 'ps1crt' if retro else 'off'
        for dname, dist, eye in (('near', 650, 300), ('mid', 1200, 340), ('far', 2000, 420)):
            cam = unreal.Vector(base.x + away.x * dist, base.y + away.y * dist, c.z + eye)
            pose(icons, (0.4, 0.4, 0.4))
            yield 4
            yield from shot('hold_%s_%s' % (dname, tag), cam, center)
        cam = unreal.Vector(base.x + away.x * 650, base.y + away.y * 650, c.z + 300)
        for label, times in (('pop', (0.0, 0.05, 0.10)), ('settle', (0.14, 0.18, 0.24)), ('fade', (0.66, 0.71, 0.77))):
            pose(icons, times)
            yield 4
            yield from shot('%s_%s' % (label, tag), cam, center)
    retro_actor(False)


def finish(err=None):
    if state['h'] is not None:
        unreal.unregister_slate_post_tick_callback(state['h'])
        state['h'] = None
    with open(os.path.join(OUT, 'capture_log.txt'), 'w', encoding='utf-8') as f:
        f.write('error=%s\n%s\n' % (err, '\n'.join(state['log'])))
    unreal.EditorPythonScripting.set_keep_python_script_alive(False)
    unreal.SystemLibrary.quit_editor()


def tick(dt):
    if state['busy']:
        return
    state['busy'] = True
    try:
        if time.monotonic() > state['deadline']:
            finish('timeout')
            return
        if state['wait'] > 0:
            state['wait'] -= 1
            return
        if state['gen'] is None:
            state['gen'] = run()
        try:
            state['wait'] = next(state['gen'])
        except StopIteration:
            finish()
    except Exception:
        finish(traceback.format_exc())
    finally:
        state['busy'] = False


unreal.EditorPythonScripting.set_keep_python_script_alive(True)
state['h'] = unreal.register_slate_post_tick_callback(tick)
