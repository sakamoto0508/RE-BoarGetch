"""Stage選択のMission Data小枠（236×106）に出すステージ写真を、実際のステージLevelから撮影する（PIEを使わない、何も保存しない）。
  sh Tools/Verification/run_ue_gui.sh "$PWD/SourceArt/StageSelectUI/Photos/capture_stage_photos.py" [-PhotoSet=candidates]

カメラは cams_<set>.json（既定 final）: name -> [level, x, y, z, pitch, yaw, fov]。
SceneCapture（Final Color LDR, sRGB）で 944×424（小枠の4倍、同じ比率）を撮り、SourceArt/StageSelectUI/Photos/<set>/<name>.png へ書き出す。
final の出力は T_StagePhoto_Stage0N.png として import_stage_photos.py が取り込む。"""
import json
import time
import traceback
from pathlib import Path
import unreal

HERE = Path(__file__).resolve().parent
args = unreal.SystemLibrary.get_command_line().split()
SET = next((t.split('=', 1)[1] for t in args if t.startswith('-PhotoSet=')), 'final')
CAMS = json.loads((HERE / ('cams_%s.json' % SET)).read_text(encoding='utf-8'))
OUT = HERE / SET
OUT.mkdir(parents=True, exist_ok=True)
W, H = 944, 424
les = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
ues = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)
eas = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
state = {'gen': None, 'wait': 0, 'busy': False, 'deadline': time.monotonic() + 1500, 'h': None}


def log(m):
    unreal.log_warning('[StagePhoto] ' + m)


def wait_shaders():
    lib = getattr(unreal, 'RetroRenderEditorLibrary', None)
    stable = 0
    while stable < 5:
        if lib and lib.get_remaining_shader_jobs() > 0:
            lib.finish_shader_compilation()
            stable = 0
        else:
            stable += 1
        yield 10


def shoot_level(level, shots):
    assert les.load_level(level), level
    yield 60
    world = ues.get_editor_world()
    assert world.get_path_name().startswith(level), world.get_path_name()
    yield from wait_shaders()
    rt = unreal.RenderingLibrary.create_render_target2d(world, W, H, unreal.TextureRenderTargetFormat.RTF_RGBA8_SRGB)
    cap = eas.spawn_actor_from_class(unreal.SceneCapture2D, unreal.Vector(0, 0, 0))
    comp = cap.capture_component2d
    comp.set_editor_property('texture_target', rt)
    comp.set_editor_property('capture_source', unreal.SceneCaptureSource.SCS_FINAL_COLOR_LDR)
    comp.set_editor_property('capture_every_frame', False)
    for name, (x, y, z, p, yw, fov) in shots:
        cap.set_actor_location_and_rotation(unreal.Vector(x, y, z), unreal.Rotator(roll=0, pitch=p, yaw=yw), False, False)
        comp.set_editor_property('fov_angle', fov)
        for _ in range(3):
            comp.capture_scene()
            yield 10
        yield from wait_shaders()
        comp.capture_scene()
        yield 5
        unreal.RenderingLibrary.export_render_target(world, rt, str(OUT), name + '.png')
        log('shot ' + name)
        yield 2
    eas.destroy_actor(cap)  # Editor Worldだけ。Levelは保存しない。


def run():
    levels = {}
    for name, c in CAMS.items():
        levels.setdefault(c[0], []).append((name, c[1:]))
    for level, shots in levels.items():
        yield from shoot_level(level, shots)


def finish(err=None):
    unreal.unregister_slate_post_tick_callback(state['h'])
    log('ERROR ' + err if err else 'COMPLETE')
    unreal.EditorPythonScripting.set_keep_python_script_alive(False)
    if '-VerificationQuit' in args:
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
        try:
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
