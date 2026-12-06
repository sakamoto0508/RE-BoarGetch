"""ステージ開始演出のUE側Assetを作成・設定します（headless commandlet、Editorを閉じて実行、再実行可）。

  bash Tools/Verification/run_ue_py.sh SourceArt/StageIntroduction/Scripts/ue_setup_stage_introduction.py -introstep=<step>

step
  assets : M_CaptureDataTransfer を複製して M_StageIntroHologramForm（下から上へ形成する判定に反転）を作成、
           WBP_StageIntroductionTitle（Stage名・捕獲目標、CRTのDataPanel＋走査線＋表示時の信号演出）を作成、
           BP_StageIntroductionPresentation（Director）を作成して既存Asset（NS_CaptureTeleport / M_CaptureGlow /
           SFX_Capture_Transfer）を設定し、BP_BoarPlayerController の StageIntroductionPresentation.DirectorClass へ設定
  maps   : L_Stage01 / L_Stage02 に AStageIntroductionCameraRig を1つ置き（既にあれば値だけ更新）、全景と特徴的な場所のカットを設定
Log: SourceArt/StageIntroduction/Logs/ue_setup_stage_introduction_<step>.json

元のAsset（M_CaptureDataTransfer など）は変更しません。カメラの座標は各Mapの既存ランドマーク（風車・滝・見張り台・尾根）の
位置から決めた初期値です。PIEで見て、CameraRigを選んでDetailsかViewportの菱形ウィジェットで調整してください。
"""
import os
import sys
import json
import traceback
import unreal

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
_ARGS = sys.argv[1:] + unreal.SystemLibrary.get_command_line().split()
STEP = next((a.split('=', 1)[1] for a in _ARGS if a.startswith('-introstep=')), 'assets')

VFX = '/Game/REBoarGetch/Art/VFX/StageIntro'
SRC_MATERIAL = '/Game/REBoarGetch/Art/VFX/Capture/M_CaptureDataTransfer'
HOLOGRAM = VFX + '/M_StageIntroHologramForm'
GLOW = '/Game/REBoarGetch/Art/VFX/Capture/M_CaptureGlow'
TELEPORT = '/Game/REBoarGetch/Art/VFX/Capture/NS_CaptureTeleport'
TRANSFER_SOUND = '/Game/REBoarGetch/Art/Audio/Capture/SFX_Capture_Transfer'
WIDGET_DIR, WIDGET_NAME = '/Game/BP/Widget', 'WBP_StageIntroductionTitle'
DIRECTOR_DIR, DIRECTOR_NAME = '/Game/BP/Presentation', 'BP_StageIntroductionPresentation'
CONTROLLER = '/Game/BP/Player/BP_BoarPlayerController'
DATA_PANEL = '/Game/UI/CRT/Textures/T_CRT_DataPanel'
DELA = '/Game/UI/Fonts/DelaGothicOne_Font'
MPLUS = '/Game/UI/Fonts/MPLUS1p_Font'

E, MEL = unreal.EditorAssetLibrary, unreal.MaterialEditingLibrary
TOOLS = unreal.AssetToolsHelpers.get_asset_tools()
L = unreal.BoarUIAuthoringLibrary
rep = {'step': STEP}

# 元の判定（下から消える）と、形成用の判定（下から現れる）。進みは-0.06～1.06へ広げ、0で全く無く・1で全部ある状態にする。
ALIVE_SRC = 'float threshold = Progress + (jitter-0.5)*0.105;\nfloat alive = (z > threshold) ? 1.0 : 0.0;\nfloat scan = 1.0-smoothstep(0.0,0.075,abs(z-Progress));'
ALIVE_DST = ('float edge = Progress*1.12-0.06;\nfloat threshold = edge + (jitter-0.5)*0.105;\n'
             'float alive = (z < threshold) ? 1.0 : 0.0;\nfloat scan = 1.0-smoothstep(0.0,0.075,abs(z-edge));')

# 各MapのCameraRig（Rigは原点・回転なしに置くため、値はワールド座標と同じ）。cm・度・秒。
# 全景：PlayerStartの背後の上空からStage全体を見下ろし、少し寄る。Stageは高さ約2100～2200cmの境界壁で囲まれているため、
# カメラは壁の内側・壁の上端より低い位置に置く（外側からだと壁しか写らない）。特徴的な場所：実在するランドマークだけ。
RIGS = {
    '/Game/Level/L_Stage01': {
        'overview': dict(start=(120, 1500, 1900), end=(120, 1150, 1600), look_start=(0, -1400, 0), look_end=(0, -1600, 100),
                         fov=(74, 68), duration=0.8),
        'landmarks': [
            # 西の風車と滝（S01R/Windmill・S01R/Water）。
            dict(start=(-1150, -850, 700), end=(-1400, -1100, 640), look_start=(-3050, -2450, 520), look_end=(-3000, -2650, 480),
                 fov=(58, 54), duration=0.5),
            # 東の丘の見張り台（S01R/Hill）。
            dict(start=(850, -250, 720), end=(1100, -500, 660), look_start=(2900, -1850, 560), look_end=(2900, -1950, 540),
                 fov=(58, 54), duration=0.5),
        ],
    },
    '/Game/Level/L_Stage02': {
        'overview': dict(start=(-3600, -700, 1950), end=(-3300, -600, 1700), look_start=(700, 0, 0), look_end=(400, 100, 100),
                         fov=(74, 68), duration=0.8),
        'landmarks': [
            # 北の風車（Windmill）。
            dict(start=(-2050, 1550, 760), end=(-1850, 1850, 800), look_start=(-430, 3650, 900), look_end=(-430, 3720, 960),
                 fov=(58, 54), duration=0.5),
            # 東の尾根と近道（Ridge・Shortcut）。
            dict(start=(700, -1700, 950), end=(850, -1450, 980), look_start=(2700, -250, 720), look_end=(2700, 0, 760),
                 fov=(58, 54), duration=0.5),
        ],
    },
}


class SetupError(RuntimeError):
    pass


def vec(t):
    return unreal.Vector(float(t[0]), float(t[1]), float(t[2]))


def save(asset):
    if not E.save_loaded_asset(asset, False):
        raise SetupError('save failed: ' + asset.get_path_name())


# ---------------------------------------------------------------- assets
def build_hologram_material():
    if not E.does_asset_exist(HOLOGRAM):
        if not E.duplicate_asset(SRC_MATERIAL, HOLOGRAM):
            raise SetupError('duplicate failed: ' + HOLOGRAM)
    m = unreal.load_asset(HOLOGRAM)
    changed = 0
    for e in MEL.get_material_expressions(m) if hasattr(MEL, 'get_material_expressions') else []:
        if not isinstance(e, unreal.MaterialExpressionCustom):
            continue
        code = e.get_editor_property('code')
        if ALIVE_DST in code:
            changed += 1
            continue
        if ALIVE_SRC not in code:
            raise SetupError('custom code layout changed; update ALIVE_SRC')
        e.set_editor_property('code', code.replace(ALIVE_SRC, ALIVE_DST))
        changed += 1
    if changed == 0:
        raise SetupError('custom expression not found in ' + HOLOGRAM)
    MEL.recompile_material(m)
    save(m)
    rep['hologram_custom_expressions'] = changed


def widget(wbp, cls, name, parent, var=False):
    w = L.ensure_widget(wbp, cls, name, parent if parent else 'None', var)
    if w is None:
        raise SetupError('ensure_widget failed: ' + name)
    return w


def layout(wbp, name, pos, size):
    if not L.set_canvas_slot_layout(wbp, name, unreal.Vector2D(*pos), unreal.Vector2D(*size), False):
        raise SetupError('layout failed: ' + name)


def anchors(wbp, name, amin, amax, align):
    if not L.set_canvas_slot_anchors(wbp, name, unreal.Vector2D(*amin), unreal.Vector2D(*amax), unreal.Vector2D(*align)):
        raise SetupError('anchors failed: ' + name)


def text(t, size, color, face):
    f = t.get_editor_property('font')
    f.set_editor_property('font_object', unreal.load_asset(DELA if face == 'dela' else MPLUS))
    f.set_editor_property('typeface_font_name', 'None' if face == 'dela' else face)
    f.set_editor_property('size', size)
    t.set_editor_property('font', f)
    t.set_color_and_opacity(unreal.SlateColor(unreal.LinearColor(*color)))
    t.set_editor_property('justification', unreal.TextJustify.CENTER)
    t.set_shadow_offset(unreal.Vector2D(0, 2))
    t.set_shadow_color_and_opacity(unreal.LinearColor(0.0, 0.02, 0.06, 0.85))
    t.set_visibility(unreal.SlateVisibility.HIT_TEST_INVISIBLE)


def build_title_widget():
    path = WIDGET_DIR + '/' + WIDGET_NAME
    if not E.does_asset_exist(path):
        factory = unreal.WidgetBlueprintFactory()
        factory.set_editor_property('parent_class', unreal.BoarStageIntroductionTitleWidget)
        TOOLS.create_asset(WIDGET_NAME, WIDGET_DIR, unreal.WidgetBlueprint, factory)
    wbp = unreal.load_asset(path)
    widget(wbp, unreal.CanvasPanel, 'Root', None)

    # 2回目以降はTitlePanelがCRT Screenで包まれているため、配置は初回だけ行う。
    first_run = L.find_blueprint_widget(wbp, 'TitleScreen') is None
    widget(wbp, unreal.CanvasPanel, 'TitlePanel', 'Root')
    if first_run:
        anchors(wbp, 'TitlePanel', (0.5, 0.0), (0.5, 0.0), (0.5, 0.0))
        layout(wbp, 'TitlePanel', (0, 96), (880, 168))

    back = widget(wbp, unreal.Image, 'Backing', 'TitlePanel')
    layout(wbp, 'Backing', (0, 0), (880, 168))
    b = back.get_editor_property('brush')
    b.set_editor_property('resource_object', unreal.load_asset(DATA_PANEL))
    b.set_editor_property('draw_as', unreal.SlateBrushDrawType.BOX)
    b.set_editor_property('margin', unreal.Margin(0.2, 0.2, 0.2, 0.2))
    back.set_editor_property('brush', b)
    back.set_color_and_opacity(unreal.LinearColor(1, 1, 1, 0.92))
    back.set_visibility(unreal.SlateVisibility.HIT_TEST_INVISIBLE)

    name = widget(wbp, unreal.TextBlock, 'StageNameText', 'TitlePanel', True)
    layout(wbp, 'StageNameText', (40, 18), (800, 78))
    text(name, 52, (1.0, 1.0, 1.0, 1.0), 'dela')
    name.set_text('Stage')

    rule = widget(wbp, unreal.Image, 'Rule', 'TitlePanel')
    layout(wbp, 'Rule', (180, 102), (520, 2))
    rule.set_color_and_opacity(unreal.LinearColor(0.25, 0.85, 0.97, 0.55))
    rule.set_visibility(unreal.SlateVisibility.HIT_TEST_INVISIBLE)

    target = widget(wbp, unreal.TextBlock, 'TargetText', 'TitlePanel', True)
    layout(wbp, 'TargetText', (40, 112), (800, 40))
    text(target, 24, (0.62, 0.93, 1.0, 1.0), 'ExtraBold')
    target.set_text('Target')

    scan = widget(wbp, unreal.BoarCRTImage, 'TitleCRTOverlay', 'TitlePanel')
    layout(wbp, 'TitleCRTOverlay', (0, 0), (880, 168))
    scan.set_editor_property('use_level_overlay_material', True)
    scan.set_editor_property('intensity_scale', 0.8)
    scan.set_editor_property('pulse_parameter_name', 'Signal')
    scan.set_editor_property('mask_texture', unreal.load_asset(DATA_PANEL))
    scan.set_visibility(unreal.SlateVisibility.HIT_TEST_INVISIBLE)

    # 表示時にCRTの信号が乱れてから安定する（他のCRT画面と同じ受信の見せ方）。
    if first_run and not L.wrap_widget(wbp, 'TitlePanel', unreal.BoarCRTScreen, 'TitleScreen', False):
        raise SetupError('wrap failed: TitlePanel')
    screen = L.find_blueprint_widget(wbp, 'TitleScreen')
    screen.set_visibility(unreal.SlateVisibility.HIT_TEST_INVISIBLE)
    screen.set_editor_property('distortion_scale', 0.8)
    screen.set_editor_property('duration_scale', 0.6)
    screen.set_editor_property('play_signal_on_show', True)
    screen.set_editor_property('show_signal', unreal.BoarCRTSignal.TRANSITION)
    screen.set_editor_property('show_signal_delay', 0.0)

    unreal.BlueprintEditorLibrary.compile_blueprint(wbp)
    save(wbp)
    rep['title_widget'] = L.describe_widget_blueprint(wbp)
    return unreal.load_class(None, path + '.' + WIDGET_NAME + '_C')


def build_director(title_class):
    path = DIRECTOR_DIR + '/' + DIRECTOR_NAME
    if not E.does_asset_exist(path):
        factory = unreal.BlueprintFactory()
        factory.set_editor_property('parent_class', unreal.StageIntroductionPresentationDirector)
        TOOLS.create_asset(DIRECTOR_NAME, DIRECTOR_DIR, unreal.Blueprint, factory)
    bp = unreal.load_asset(path)
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    cdo = unreal.get_default_object(bp.generated_class())
    cdo.set_editor_property('transfer_vfx', unreal.load_asset(TELEPORT))
    cdo.set_editor_property('hologram_material', unreal.load_asset(HOLOGRAM))
    cdo.set_editor_property('glow_material', unreal.load_asset(GLOW))
    cdo.set_editor_property('transfer_sound', unreal.load_asset(TRANSFER_SOUND))
    cdo.set_editor_property('title_widget_class', title_class)
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    save(bp)
    rep['director'] = {k: str(cdo.get_editor_property(k)) for k in
                       ('transfer_vfx', 'hologram_material', 'glow_material', 'transfer_sound', 'title_widget_class')}
    return bp.generated_class()


def wire_controller(director_class):
    bp = unreal.load_asset(CONTROLLER)
    comp = unreal.get_default_object(bp.generated_class()).get_component_by_class(unreal.StageIntroductionPresentationComponent)
    if comp is None:
        raise SetupError('StageIntroductionPresentation component not found (rebuild C++ first)')
    comp.set_editor_property('director_class', director_class)
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    save(bp)
    rep['controller'] = str(comp.get_editor_property('director_class'))


# ---------------------------------------------------------------- maps
def make_shot(d):
    s = unreal.StageIntroductionCameraShot()
    s.set_editor_property('start_location', vec(d['start']))
    s.set_editor_property('end_location', vec(d['end']))
    s.set_editor_property('start_look_at', vec(d['look_start']))
    s.set_editor_property('end_look_at', vec(d['look_end']))
    s.set_editor_property('start_fov', float(d['fov'][0]))
    s.set_editor_property('end_fov', float(d['fov'][1]))
    s.set_editor_property('duration', float(d['duration']))
    return s


def place_rigs():
    sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    out = {}
    for level, cfg in RIGS.items():
        unreal.EditorLoadingAndSavingUtils.load_map(level)
        world = unreal.EditorLevelLibrary.get_editor_world()
        if not world.get_path_name().startswith(level):
            raise SetupError('map not loaded: ' + level)
        rigs = [a for a in sub.get_all_level_actors() if isinstance(a, unreal.StageIntroductionCameraRig)]
        rig = rigs[0] if rigs else sub.spawn_actor_from_class(unreal.StageIntroductionCameraRig, unreal.Vector(0, 0, 0))
        if rig is None:
            raise SetupError('spawn failed: ' + level)
        rig.set_actor_location_and_rotation(unreal.Vector(0, 0, 0), unreal.Rotator(roll=0, pitch=0, yaw=0), False, False)
        rig.set_actor_label('StageIntroductionCameraRig')
        rig.set_folder_path('Presentation')
        rig.set_editor_property('overview_shot', make_shot(cfg['overview']))
        rig.set_editor_property('landmark_shots', [make_shot(d) for d in cfg['landmarks']])
        if not unreal.EditorLoadingAndSavingUtils.save_packages([world.get_outermost()], False):
            raise SetupError('save failed: ' + level)
        out[level] = {'rigs_before': len(rigs), 'landmarks': len(rig.get_editor_property('landmark_shots'))}
    rep['maps'] = out


def main():
    if STEP == 'assets':
        build_hologram_material()
        title_class = build_title_widget()
        director_class = build_director(title_class)
        wire_controller(director_class)
    elif STEP == 'maps':
        place_rigs()
    else:
        raise SetupError('unknown step: ' + STEP)


try:
    main()
    rep['ok'] = True
except Exception:
    rep['ok'] = False
    rep['error'] = traceback.format_exc()
finally:
    os.makedirs(os.path.join(ROOT, 'Logs'), exist_ok=True)
    with open(os.path.join(ROOT, 'Logs', 'ue_setup_stage_introduction_%s.json' % STEP), 'w', encoding='utf-8') as f:
        json.dump(rep, f, ensure_ascii=False, indent=1)
    unreal.log_warning('COMPLETE ue_setup_stage_introduction %s ok=%s' % (STEP, rep.get('ok')))
