"""L_Stage01 の檻を Editor Viewport の固定カメラで撮ります（PIEなし、Assetは保存しない）。
UnrealEditor.exe REBoarGetch.uproject -ExecutePythonScript=<this> -unattended -nosplash -RenderOffscreen -Windowed -ResX=1600 -ResY=900 -NoSound [-CageCapMode=<mode>]
Writes SourceArt/CageState/Screenshots/ue/<mode>_<state>_<cam>.png and quits（終了時にSegfaultすることがあるが、PNGは書き出し済み）。

mode
  survey : 現状の BP_Cage（全表示／旧 cage Mesh のみ／SM_Cage のみ）を撮る。
  states : 通常・電気ショート・消失途中・機能停止・台座の再起動・ホログラム再構築（途中）・復旧完了 を、
           UCageVisualComponent::ApplyFramePresentation と同じ対象・同じ Material Parameter を手で与えて再現して撮る。
           Editor では破壊通知も Tick も来ないため Niagara は撮らない（VFX の見た目はユーザーの PIE で確認する）。
"""
import os, sys, time, traceback, unreal

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(ROOT, 'Screenshots', 'ue').replace('\\', '/')
LEVEL = '/Game/REBoarGetch/Levels/Stage01/L_Stage01'
_ARGS = sys.argv[1:] + unreal.SystemLibrary.get_command_line().split()
MODE = next((a.split('=', 1)[1] for a in _ARGS if a.startswith('-CageCapMode=')), 'survey')
CAGE_LOC = (120.0, -1510.0, 0.0)
CAMS = {  # name: (location offset from the cage, pitch, yaw)
    'oblique': ((-900.0, -900.0, 650.0), -27.0, 45.0),
    'far': ((-2600.0, -2200.0, 900.0), -15.0, 40.0),
}
ues = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)
LIB = getattr(unreal, 'RetroRenderEditorLibrary', None)
state = {'gen': None, 'wait': 0, 'h': None, 'busy': False, 'deadline': time.monotonic() + 1500}


def shaders():
    if LIB is None:
        yield 60
        return
    stable = 0
    while stable < 3:
        if LIB.get_remaining_shader_jobs() > 0:
            LIB.finish_shader_compilation()
            stable = 0
        else:
            stable += 1
        yield 5


def find_cage():
    for a in unreal.EditorLevelLibrary.get_all_level_actors():
        if isinstance(a, unreal.Cage):
            return a
    raise RuntimeError('cage not found')


def comps(cage):
    out = {}
    for c in cage.get_components_by_class(unreal.StaticMeshComponent):
        out[c.get_name()] = c
    return out


def shoot(tag):
    world = ues.get_editor_world()
    for name, (off, pitch, yaw) in CAMS.items():
        loc = unreal.Vector(CAGE_LOC[0] + off[0], CAGE_LOC[1] + off[1], CAGE_LOC[2] + off[2])
        ues.set_level_viewport_camera_info(loc, unreal.Rotator(roll=0.0, pitch=pitch, yaw=yaw))
        yield 30
        yield from shaders()
        unreal.SystemLibrary.execute_console_command(world, 'HighResShot 1600x900 filename=%s/%s_%s_%s.png' % (OUT, MODE, tag, name))
        yield 40


def survey(cage):
    cs = comps(cage)
    yield from shoot('all')
    old = next((c for n, c in cs.items() if n.lower().startswith('cage') and n != 'CageMesh'), None)
    new = cs.get('CageMesh')
    if old:
        old.set_visibility(False)
        yield from shoot('smcage_only')
        old.set_visibility(True)
    if new:
        new.set_visibility(False)
        yield from shoot('old_only')
        new.set_visibility(True)


def source_tint(src):
    """UCageVisualComponentと同じく、元MaterialのTint（SM_Cage）かDiffuseColor（旧格子Mesh）を引き継ぐ。"""
    mel = unreal.MaterialEditingLibrary
    for name in ('Tint', 'DiffuseColor'):
        try:
            if isinstance(src, unreal.MaterialInstance):
                names = [str(n) for n in mel.get_vector_parameter_names(src)]
                if name in names:
                    return mel.get_material_instance_vector_parameter_value(src, name)
            elif isinstance(src, unreal.Material):
                names = [str(n) for n in mel.get_vector_parameter_names(src)]
                if name in names:
                    return mel.get_material_default_vector_parameter_value(src, name)
        except Exception:
            pass
    return unreal.LinearColor(0.5, 0.5, 0.5, 1.0)


def states(cage):
    vis = cage.get_components_by_class(unreal.CageVisualComponent)[0]
    root_z = cage.get_actor_location().z
    base_height = vis.get_editor_property('disabled_base_height')
    lamp_slots = list(vis.get_editor_property('lamp_material_slots'))
    warn_slots = list(vis.get_editor_property('warning_lamp_material_slots'))
    lamp_tint = vis.get_editor_property('lamp_normal_tint')
    lamp_intensity = vis.get_editor_property('lamp_normal_intensity')
    frame = vis.get_editor_property('frame_state_material')
    # 通常
    yield from shoot('1_normal')

    # UCageVisualComponent::ApplyFramePresentationと同じ対象・同じ値でMIDを差し替える（Editorでは破壊通知が来ないため手で再現）。
    bindings = []
    top = base_height
    for c in cage.get_components_by_class(unreal.StaticMeshComponent):
        if not c.get_editor_property('static_mesh') or not c.is_visible():
            continue
        origin, extent, _ = unreal.SystemLibrary.get_component_bounds(c)
        is_frame = c.get_name() == 'CageMesh'
        remain = base_height if is_frame else (origin.z - extent.z - root_z) - 1.0
        top = max(top, origin.z + extent.z - root_z + 1.0)
        for i in range(c.get_num_materials()):
            src = c.get_material(i)
            mid = c.create_dynamic_material_instance(i, frame)
            is_lamp = is_frame and i in lamp_slots
            mid.set_vector_parameter_value('Tint', lamp_tint if is_lamp else source_tint(src))
            mid.set_scalar_parameter_value('IsLamp', 1.0 if is_lamp else 0.0)
            mid.set_scalar_parameter_value('IsWarningLamp', 1.0 if (is_frame and i in warn_slots) else 0.0)
            mid.set_vector_parameter_value('LampTint', lamp_tint)
            mid.set_scalar_parameter_value('LampIntensity', lamp_intensity)
            mid.set_scalar_parameter_value('BaseZ', root_z)
            # 静止画では点滅の位相を選べないので、警告灯は点灯側で止める（周期を十分長くする）。
            mid.set_scalar_parameter_value('WarnPeriod', 100000.0)
            c.set_material(i, mid)
            bindings.append((c, i, src, mid, remain))

    def frame_state(remain_ratio=1.0, hologram=0.0, **kw):
        for c, i, src, mid, remain in bindings:
            cut = remain + (top - remain) * remain_ratio
            mid.set_scalar_parameter_value('CutHeight', cut)
            mid.set_scalar_parameter_value('HologramHeight', top if hologram > 0.0 else cut)
            mid.set_scalar_parameter_value('HologramOpacity', hologram)
            for k in ('ShortCircuit', 'Disabled', 'Warning', 'Reboot', 'CutEdge'):
                mid.set_scalar_parameter_value(k, kw.get(k, 0.0))

    # 破壊直後（電気ショート：柵全体に青白い電気が走る）
    frame_state(1.0, ShortCircuit=1.0)
    yield from shoot('2_short')
    # 柵・上部構造の消失途中（上から消える。切断線が光る）
    frame_state(0.5, ShortCircuit=0.5, Disabled=0.5, CutEdge=1.0)
    yield from shoot('3_dissolve')
    # 機能停止（台座だけ・消灯・赤い警告灯）
    frame_state(0.0, Disabled=1.0, Warning=1.0)
    yield from shoot('4_disabled')
    # 台座の再起動（復旧0.8秒前～）
    frame_state(0.0, Disabled=0.5, Reboot=0.5)
    yield from shoot('5_reboot')
    # ホログラム再構築の途中（下から上へ実体化）
    frame_state(0.4, hologram=1.0, Reboot=1.0, CutEdge=1.0)
    yield from shoot('6_hologram')
    # 復旧完了（元のMaterialへ戻す）
    for c, i, src, mid, remain in bindings:
        c.set_material(i, src)
    yield from shoot('7_restored')


def run():
    os.makedirs(OUT, exist_ok=True)
    unreal.EditorLoadingAndSavingUtils.load_map(LEVEL)
    yield 60
    yield from shaders()
    cage = find_cage()
    if MODE == 'survey':
        yield from survey(cage)
    else:
        yield from states(cage)


def finish(err=None):
    if state['h'] is not None:
        unreal.unregister_slate_post_tick_callback(state['h'])
        state['h'] = None
    with open(os.path.join(OUT, 'capture_log_%s.txt' % MODE), 'w') as f:
        f.write('level=%s\nmode=%s\nerror=%s\n' % (LEVEL, MODE, err))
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
