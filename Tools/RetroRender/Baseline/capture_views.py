"""固定カメラのEditorビューポートで、レトロ描画の比較基準を撮影します（PIEは使わず、アセットもLevelも保存しません）。

run_baseline.sh から実行します。Editorは -benchmark -fps=30（固定時間）で動かし、風や水の時間を撮影ごとにそろえます。
  -RRTag=<出力名>  -RRSet=<stage1,stage2,lobby,gadgetlab,archive,features の組み合わせ>
出力: Saved/RetroRender/Baseline/<tag>/views/<level>_<camera>_<look>.png と views_<set>.json（撮影条件と実際の設定値）
"""
import json, os, time, traceback, unreal

args = unreal.SystemLibrary.get_command_line().split()
arg = lambda k, d: next((t.split('=', 1)[1] for t in args if t.startswith('-' + k + '=')), d)
SETS = arg('RRSet', 'stage1').split(',')
OUT = os.path.join(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_saved_dir()), 'RetroRender/Baseline',
                   arg('RRTag', 'test'), 'views').replace('\\', '/')
P = unreal.RetroRenderPreset
LEVELS = {  # name: (level, {camera: (location, pitch, yaw)})
    'stage1': ('/Game/REBoarGetch/Levels/Stage01/L_Stage01', {'start': ((120, 1300, 260), -3, -90), 'cage': ((120, -1050, 420), -10, -90)}),
    'stage2': ('/Game/REBoarGetch/Levels/Stage02/L_Stage02', {'start': ((-3250, -385, 360), -12, 10), 'low': ((-3250, -385, 280), -4, 30)}),
    'lobby': ('/Game/REBoarGetch/Levels/Lobby/L_Lobby_Redesign', {'start': ((-1450, 0, 330), -8, 0), 'overview': ((-1650, -1350, 1250), -30, 38)}),
    'gadgetlab': ('/Game/REBoarGetch/Levels/GadgetLab/L_GadgetLab_Redesign_ArtPass', {'entry': ((-1350, 0, 420), -10, 0), 'testbay': ((400, -500, 300), -5, 20)}),
    'archive': ('/Game/REBoarGetch/Levels/Archive/L_Archive_Redesign_ArtPass', {'entry': ((-700, 0, 300), -8, 0), 'displays': ((-250, -350, 260), -4, 25)}),
}
LOOKS = [('OFF', P.OFF, False), ('PS1', P.PS1, False), ('N64', P.N64, False), ('PS2', P.PS2, False), ('CRT', P.CRT, False), ('PS1CRT', P.PS1, True)]
# 画面効果を切り、形状の効果を1つずつ単独で見るための値（PS1を元にする）。
FLAT = {'Pixelation': 0, 'ColorQuantization': 0, 'DitheringStrength': 0, 'PixelFilter': 0, 'Saturation': 1, 'Contrast': 1, 'Brightness': 1,
        'VertexSnapStrength': 0, 'AffineAmount': 0, 'TexelSnapStrength': 0}
FEATURES = [('none', {}), ('vertexsnap', {'VertexSnapStrength': 1}), ('affine', {'AffineAmount': 1}), ('texelsnap', {'TexelSnapStrength': 1})]
ues = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)
eas = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
LIB = unreal.RetroRenderEditorLibrary
state = {'gen': None, 'wait': 0, 'h': None, 'busy': False, 'deadline': time.monotonic() + 900}
info = {'sets': SETS, 'shots': {}, 'error': None}


def shaders():
    stable = 0
    while stable < 3:
        if LIB.get_remaining_shader_jobs() > 0:
            LIB.finish_shader_compilation()
            stable = 0
        else:
            stable += 1
        yield 5


def shot(name, r):
    yield 25
    yield from shaders()
    params = r.get_effective_parameters()
    info['shots'][name] = {'preset': str(r.get_preset()), 'crt': r.is_crt_overlay(), 'effective': params.export_text()}
    unreal.SystemLibrary.execute_console_command(ues.get_editor_world(), 'HighResShot 1280x720 filename=%s/%s.png' % (OUT, name))
    yield 15


def run():
    os.makedirs(OUT, exist_ok=True)
    for key in SETS:
        level, cams = LEVELS['stage1' if key == 'features' else key]
        unreal.EditorLoadingAndSavingUtils.load_map(level)
        yield 60
        yield from shaders()
        actor = eas.spawn_actor_from_class(unreal.RetroRenderActor, unreal.Vector(0, 0, 0))
        r = actor.get_component_by_class(unreal.RetroRenderComponent)
        for cam, (loc, pitch, yaw) in cams.items():
            ues.set_level_viewport_camera_info(unreal.Vector(*loc), unreal.Rotator(roll=0, pitch=pitch, yaw=yaw))
            if key == 'features':
                r.set_crt_overlay(False)
                r.set_preset(P.PS1)
                yield 40
                for name, values in FEATURES:
                    for k, v in {**FLAT, **values}.items():
                        r.set_parameter(k, float(v))
                    yield from shot('features_%s_%s' % (cam, name), r)
                continue
            r.set_preset(P.OFF)
            yield 40
            for name, preset, crt in LOOKS:
                r.set_crt_overlay(crt)
                r.set_preset(preset)
                yield from shot('%s_%s_%s' % (key, cam, name), r)


def finish(err=None):
    unreal.unregister_slate_post_tick_callback(state['h'])
    info['error'] = err
    json.dump(info, open('%s/../views_%s.json' % (OUT, '_'.join(SETS)), 'w', encoding='utf-8'), indent=1, ensure_ascii=False)
    (unreal.log_error if err else unreal.log_warning)('[RetroBaseline] %s shots=%d' % (err or 'COMPLETE', len(info['shots'])))
    unreal.EditorPythonScripting.set_keep_python_script_alive(False)
    unreal.SystemLibrary.quit_editor()


def tick(_):
    if state['busy']:
        return
    state['busy'] = True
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
    finally:
        state['busy'] = False


unreal.EditorPythonScripting.set_keep_python_script_alive(True)
state['gen'] = run()
state['h'] = unreal.register_slate_post_tick_callback(tick)
