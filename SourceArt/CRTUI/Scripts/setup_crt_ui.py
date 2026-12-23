"""CRT UI（Phase B：インゲームHUD代表画面）のAssetを作成・更新します。何度実行しても同じ結果になります。

  bash Plugins/ActionCameraFramework/Scripts/RunEditorPython.sh SourceArt/CRTUI/Scripts/setup_crt_ui.py
  （エディタを閉じた状態で実行。Textureは先に node SourceArt/CRTUI/build_textures.js で生成）

作成するもの（既存Assetは削除・上書きしません。旧HUD WBP_PlayerHUD は比較用にそのまま残します）
  /Game/REBoarGetch/UI/CRT/Textures/T_CRT_*             ガジェット枠・発光Mask
  /Game/REBoarGetch/UI/CRT/M_UI_CRT_Overlay             常時の走査線・微細ノイズ（UI、Translucent）
  /Game/REBoarGetch/UI/CRT/M_UI_CRT_SignalEffect        Retainer Box用の信号演出（RGB分離・水平Glitch）
  /Game/REBoarGetch/UI/CRT/M_UI_CRT_Glow                選択・成功・警告の発光（UI、Additive）
  /Game/REBoarGetch/UI/CRT/MI_UI_CRT_Overlay_Weak / _Medium、MI_UI_CRT_Glow_Focus / _Capture / _Warning
  /Game/REBoarGetch/BP/Widget/WBP_PlayerHUD_CRT         新HUD（WBP_PlayerHUDを複製して再構成）
  BP_BoarPlayerController                   PlayerHUDWidgetClass=新HUD、LegacyPlayerHUDWidgetClass=旧HUD
結果は Saved/Verification/CRTUI/setup_result.json に書きます。
"""
import json
import os
import pathlib
import sys
import unreal

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
import tune_overlay  # noqa: E402

ROOT = pathlib.Path(unreal.Paths.project_dir()).resolve()
SRC = ROOT / 'SourceArt/CRTUI'
DST = '/Game/REBoarGetch/UI/CRT'
TEX_DST = DST + '/Textures'
OLD_HUD = '/Game/REBoarGetch/BP/Widget/WBP_PlayerHUD'
NEW_HUD = '/Game/REBoarGetch/BP/Widget/WBP_PlayerHUD_CRT'
PC_BP = '/Game/REBoarGetch/BP/Player/BP_BoarPlayerController'
DELA = '/Game/REBoarGetch/UI/Fonts/DelaGothicOne_Font'
MPLUS = '/Game/REBoarGetch/UI/Fonts/MPLUS1p_Font'
WHITE = '/Engine/EngineResources/WhiteSquareTexture'

E = unreal.EditorAssetLibrary
MEL = unreal.MaterialEditingLibrary
TOOLS = unreal.AssetToolsHelpers.get_asset_tools()
L = unreal.BoarUIAuthoringLibrary
OUT = {'errors': []}


def ensure(name, folder, cls, factory):
    path = folder + '/' + name
    if E.does_asset_exist(path):
        return unreal.load_asset(path)
    return TOOLS.create_asset(name, folder, cls, factory)


# ---------------------------------------------------------------- Textures
def import_textures():
    tasks = []
    for png in sorted((SRC / 'Textures').glob('*.png')):
        t = unreal.AssetImportTask()
        t.set_editor_property('filename', str(png))
        t.set_editor_property('destination_path', TEX_DST)
        t.set_editor_property('replace_existing', True)
        t.set_editor_property('automated', True)
        t.set_editor_property('save', False)
        tasks.append(t)
    TOOLS.import_asset_tasks(tasks)
    out = {}
    for png in sorted((SRC / 'Textures').glob('*.png')):
        tex = unreal.load_asset(TEX_DST + '/' + png.stem)
        # UI用：ミップ・ストリーミングなし、UI用の圧縮（ガジェット枠の細い線を潰さない）。
        tex.set_editor_property('compression_settings', unreal.TextureCompressionSettings.TC_EDITOR_ICON)
        tex.set_editor_property('lod_group', unreal.TextureGroup.TEXTUREGROUP_UI)
        tex.set_editor_property('mip_gen_settings', unreal.TextureMipGenSettings.TMGS_NO_MIPMAPS)
        tex.set_editor_property('never_stream', True)
        tex.set_editor_property('srgb', True)
        out[png.stem] = E.save_loaded_asset(tex, False)
    OUT['textures'] = out


# ---------------------------------------------------------------- Materials
def build_custom_material(name, hlsl, blend, scalars, vectors, textures, output, extra_inputs=()):
    """Custom HLSLノード1つで描くUI Material。output: 'float4'（rgb＋opacity）/ 'float3'（加算の発光）。"""
    code = (SRC / 'Shaders' / hlsl).read_text(encoding='utf-8')
    mat = ensure(name, DST, unreal.Material, unreal.MaterialFactoryNew())
    MEL.delete_all_material_expressions(mat)
    mat.set_editor_property('material_domain', unreal.MaterialDomain.MD_UI)
    mat.set_editor_property('blend_mode', blend)

    custom = MEL.create_material_expression(mat, unreal.MaterialExpressionCustom, -300, 0)
    custom.set_editor_property('code', code)
    custom.set_editor_property('output_type', unreal.CustomMaterialOutputType.CMOT_FLOAT4 if output == 'float4'
                               else unreal.CustomMaterialOutputType.CMOT_FLOAT3)
    custom.set_editor_property('description', 'CRT UI (SourceArt/CRTUI/Shaders/%s)' % hlsl)
    names = ['UV'] + [n for n, _ in extra_inputs] + [s[0] for s in scalars] + [v[0] for v in vectors] + [t[0] for t in textures]
    inputs = []
    for n in names:
        ci = unreal.CustomInput()
        ci.set_editor_property('input_name', n)
        inputs.append(ci)
    custom.set_editor_property('inputs', inputs)

    y = -900
    uv = MEL.create_material_expression(mat, unreal.MaterialExpressionTextureCoordinate, -800, y)
    MEL.connect_material_expressions(uv, '', custom, 'UV')
    for n, cls in extra_inputs:
        y += 80
        e = MEL.create_material_expression(mat, cls, -800, y)
        MEL.connect_material_expressions(e, '', custom, n)
    for n, default in scalars:
        y += 70
        e = MEL.create_material_expression(mat, unreal.MaterialExpressionScalarParameter, -800, y)
        e.set_editor_property('parameter_name', n)
        e.set_editor_property('default_value', default)
        MEL.connect_material_expressions(e, '', custom, n)
    for n, default in vectors:
        y += 130
        e = MEL.create_material_expression(mat, unreal.MaterialExpressionVectorParameter, -800, y)
        e.set_editor_property('parameter_name', n)
        e.set_editor_property('default_value', unreal.LinearColor(*default))
        MEL.connect_material_expressions(e, '', custom, n)
    for n, default in textures:
        y += 160
        e = MEL.create_material_expression(mat, unreal.MaterialExpressionTextureObjectParameter, -800, y)
        e.set_editor_property('parameter_name', n)
        e.set_editor_property('texture', unreal.load_asset(default))
        e.set_editor_property('sampler_type', unreal.MaterialSamplerType.SAMPLERTYPE_COLOR)
        MEL.connect_material_expressions(e, '', custom, n)

    if output == 'float4':
        rgb = MEL.create_material_expression(mat, unreal.MaterialExpressionComponentMask, 0, -60)
        for c, on in (('r', True), ('g', True), ('b', True), ('a', False)):
            rgb.set_editor_property(c, on)
        alpha = MEL.create_material_expression(mat, unreal.MaterialExpressionComponentMask, 0, 60)
        for c, on in (('r', False), ('g', False), ('b', False), ('a', True)):
            alpha.set_editor_property(c, on)
        MEL.connect_material_expressions(custom, '', rgb, '')
        MEL.connect_material_expressions(custom, '', alpha, '')
        MEL.connect_material_property(rgb, '', unreal.MaterialProperty.MP_EMISSIVE_COLOR)
        MEL.connect_material_property(alpha, '', unreal.MaterialProperty.MP_OPACITY)
    else:
        one = MEL.create_material_expression(mat, unreal.MaterialExpressionConstant, 0, 80)
        one.set_editor_property('r', 1.0)
        MEL.connect_material_property(custom, '', unreal.MaterialProperty.MP_EMISSIVE_COLOR)
        MEL.connect_material_property(one, '', unreal.MaterialProperty.MP_OPACITY)
    MEL.recompile_material(mat)
    OUT.setdefault('materials', {})[name] = E.save_loaded_asset(mat, False)
    return mat


def build_overlay_and_effect():
    """常時の質感（Overlay）と信号演出（SignalEffect）のMaterialを作り直します。apply_crt_polish.py からも使います。"""
    overlay = build_custom_material(
        'M_UI_CRT_Overlay', 'CRTOverlay.hlsl', unreal.BlendMode.BLEND_TRANSLUCENT,
        scalars=[('ScanlineIntensity', 0.12), ('ScanlinePeriod', 3.0), ('ScanlineWidth', 0.4), ('ScanlineGlow', 0.0), ('ScanlineSpeed', 0.0),
                 ('NoiseIntensity', 0.04), ('NoiseScale', 2.0), ('NoiseSpeed', 24.0),
                 ('RollIntensity', 0.03), ('RollDarkness', 1.0), ('RollWidth', 0.2), ('RollSpeed', 0.2), ('FlickerIntensity', 0.0),
                 ('LineNoiseIntensity', 0.5), ('LineNoiseInterval', 2.0), ('LineNoiseDuration', 0.28), ('LineNoiseLength', 0.7),
                 ('LineNoiseThickness', 3.0), ('LineNoiseCount', 5.0), ('LineNoiseScale', 1.0),
                 ('Signal', 0.0), ('EffectOpacity', 1.0)],
        vectors=[('NoiseColor', (0.72, 0.95, 1.0, 1.0)), ('LineNoiseColor', (0.25, 0.85, 1.0, 1.0)),
                 ('LineNoiseDarkColor', (0.0, 0.02, 0.10, 1.0)), ('RetainAnchor', (0.0, 0.0, 0.0, 0.0))],
        textures=[('Mask', WHITE)],
        output='float4',
        extra_inputs=[('Time', unreal.MaterialExpressionTime), ('ViewSize', unreal.MaterialExpressionViewSize)])
    effect = build_custom_material(
        'M_UI_CRT_SignalEffect', 'CRTSignalEffect.hlsl', unreal.BlendMode.BLEND_TRANSLUCENT,
        scalars=[('RGBSplitIntensity', 0.0), ('BaseSplitRatio', 0.6), ('GlitchIntensity', 0.0), ('GlitchAmount', 0.0), ('GlitchLineHeight', 7.0),
                 ('NoiseIntensity', 0.0), ('FlickerIntensity', 0.0), ('Seed', 0.0)],
        vectors=[('WidgetSize', (400.0, 100.0, 0.0, 0.0))],
        textures=[('Texture', WHITE)],
        output='float4')
    return overlay, effect


def build_materials():
    overlay, effect = build_overlay_and_effect()
    glow = build_custom_material(
        'M_UI_CRT_Glow', 'CRTGlow.hlsl', unreal.BlendMode.BLEND_ADDITIVE,
        scalars=[('Pulse', 0.0), ('PulseProgress', 1.0), ('GlowIntensity', 1.0), ('SweepWidth', 0.12),
                 ('BaseGlow', 0.45), ('EffectOpacity', 1.0)],
        vectors=[('GlowColor', (1.0, 0.62, 0.08, 1.0))],
        textures=[('Mask', WHITE)],
        output='float3')
    return overlay, effect, glow


def make_mi(name, parent, scalars=None, vectors=None, textures=None):
    mi = ensure(name, DST, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    mi.set_editor_property('parent', parent)
    MEL.clear_all_material_instance_parameters(mi)
    for k, v in (scalars or {}).items():
        MEL.set_material_instance_scalar_parameter_value(mi, k, v)
    for k, v in (vectors or {}).items():
        MEL.set_material_instance_vector_parameter_value(mi, k, unreal.LinearColor(*v))
    for k, v in (textures or {}).items():
        MEL.set_material_instance_texture_parameter_value(mi, k, unreal.load_asset(v))
    MEL.update_material_instance(mi)
    OUT.setdefault('instances', {})[name] = E.save_loaded_asset(mi, False)
    return mi


def build_instances(overlay, glow):
    # Weak：常時は「よく見ると走査線とノイズがある」程度。Medium：CRTの質感が分かる程度（文字は読める範囲）。
    # 常時Overlayの値は tune_overlay.py の OVERLAY_VALUES が正本（エディタ起動中にも同じ値を適用できるようにするため）。
    for path, values in tune_overlay.OVERLAY_VALUES.items():
        make_mi(path.split('/')[-1], overlay, scalars=values)
    make_mi('MI_UI_CRT_Glow_Focus', glow, vectors={'GlowColor': (1.0, 0.62, 0.08, 1.0)},
            scalars={'GlowIntensity': 1.4, 'BaseGlow': 0.35, 'SweepWidth': 0.12},
            textures={'Mask': TEX_DST + '/T_CRT_SlotGlowMask'})
    make_mi('MI_UI_CRT_Glow_Capture', glow, vectors={'GlowColor': (1.0, 0.72, 0.18, 1.0)},
            scalars={'GlowIntensity': 0.5, 'BaseGlow': 0.2, 'SweepWidth': 0.10},
            textures={'Mask': TEX_DST + '/T_CRT_PanelGlowMask'})
    make_mi('MI_UI_CRT_Glow_Warning', glow, vectors={'GlowColor': (1.0, 0.10, 0.08, 1.0)},
            scalars={'GlowIntensity': 0.6, 'BaseGlow': 0.45, 'SweepWidth': 0.2},
            textures={'Mask': TEX_DST + '/T_CRT_PanelGlowMask'})


# ---------------------------------------------------------------- HUD Widget
def brush_texture(widget):
    return widget.get_editor_property('brush').get_editor_property('resource_object')


def set_brush(widget, resource, size=None):
    b = widget.get_editor_property('brush')
    b.set_editor_property('resource_object', resource)
    b.set_editor_property('draw_as', unreal.SlateBrushDrawType.IMAGE)
    if size:
        v = unreal.DeprecateSlateVector2D()
        v.set_editor_property('x', size[0])
        v.set_editor_property('y', size[1])
        b.set_editor_property('image_size', v)
    widget.set_editor_property('brush', b)


def layout(wbp, name, pos, size):
    if not L.set_canvas_slot_layout(wbp, name, unreal.Vector2D(*pos), unreal.Vector2D(*size), False):
        OUT['errors'].append('layout failed: ' + name)


def find(wbp, name):
    w = L.find_blueprint_widget(wbp, name)
    if w is None:
        raise RuntimeError('widget not found: ' + name)
    return w


def crt_image(wbp, name, parent, pos, size, overlay=True, mask=None, material=None, intensity=1.0):
    img = L.ensure_widget(wbp, unreal.BoarCRTImage, name, parent, False)
    img.set_editor_property('use_level_overlay_material', overlay)
    img.set_editor_property('intensity_scale', intensity)
    img.set_editor_property('pulse_parameter_name', 'Signal' if overlay else 'Pulse')
    if mask is not None:
        img.set_editor_property('mask_texture', mask)
    if material is not None:
        set_brush(img, material, size)
    img.set_visibility(unreal.SlateVisibility.HIT_TEST_INVISIBLE)
    layout(wbp, name, pos, size)
    return img


def text(wbp, name, value, size, color, face, pos, box, justify, shadow=True):
    t = find(wbp, name)
    f = t.get_editor_property('font')
    f.set_editor_property('font_object', unreal.load_asset(DELA if face == 'dela' else MPLUS))
    f.set_editor_property('typeface_font_name', 'None' if face == 'dela' else face)
    f.set_editor_property('size', size)
    t.set_editor_property('font', f)
    if value is not None:
        t.set_text(value)
    t.set_color_and_opacity(unreal.SlateColor(unreal.LinearColor(*color)))
    t.set_editor_property('justification', justify)
    t.set_shadow_offset(unreal.Vector2D(0, 2) if shadow else unreal.Vector2D(0, 0))
    t.set_shadow_color_and_opacity(unreal.LinearColor(0.0, 0.02, 0.06, 0.85 if shadow else 0.0))
    layout(wbp, name, pos, box)


WHITE_TEXT = (1.0, 1.0, 1.0, 1.0)
LABEL = (0.62, 0.93, 1.0, 1.0)
SUB = (0.72, 0.9, 1.0, 1.0)
SLASH = (0.36, 0.78, 0.95, 1.0)
LEFT, RIGHT, CENTER = unreal.TextJustify.LEFT, unreal.TextJustify.RIGHT, unreal.TextJustify.CENTER
SLOT_POS = [(78, -8), (-8, 78), (164, 78), (78, 164)]
GADGET_PAD = 24


def build_hud():
    if not E.does_asset_exist(NEW_HUD):
        E.duplicate_asset(OLD_HUD, NEW_HUD)
    wbp = unreal.load_asset(NEW_HUD)

    # 1) 部品ごとに受信画面（UBoarCRTScreen）で包む。通常時はRetainしないので描画コストは変わらない。
    for panel, screen in (('HPPanel', 'HealthScreen'), ('CapturePanel', 'CaptureScreen'), ('GadgetPanel', 'GadgetScreen')):
        if not L.wrap_widget(wbp, panel, unreal.BoarCRTScreen, screen, False):
            raise RuntimeError('wrap failed: ' + panel)
    for screen in ('HealthScreen', 'CaptureScreen', 'GadgetScreen'):
        find(wbp, screen).set_visibility(unreal.SlateVisibility.SELF_HIT_TEST_INVISIBLE)
    find(wbp, 'CaptureScreen').set_editor_property('distortion_scale', 1.0)
    find(wbp, 'GadgetScreen').set_editor_property('distortion_scale', 0.8)

    # ガジェット枠は外側の発光がPanelの外へ出るため、演出中のRender Targetで切れないよう余白を足す。
    gadget_slot = find(wbp, 'GadgetScreen').get_editor_property('slot')
    if gadget_slot.get_size().x < 252 + GADGET_PAD * 2 - 1:
        layout(wbp, 'GadgetScreen', (-48 + GADGET_PAD, -48 + GADGET_PAD), (252 + GADGET_PAD * 2, 252 + GADGET_PAD * 2))
    for i, (x, y) in enumerate(SLOT_POS, start=1):
        for part, off, size in (('Background', 0, 96), ('Icon', 16, 64), ('Selection', 0, 96)):
            layout(wbp, 'GadgetSlot%d%s' % (i, part), (x + off + GADGET_PAD, y + off + GADGET_PAD), (size, size))

    # 2) ガジェット枠：新規制作した枠Textureへ差し替え（旧Textureは残す）。
    slot_tex = unreal.load_asset(TEX_DST + '/T_CRT_Slot')
    sel_tex = unreal.load_asset(TEX_DST + '/T_CRT_SlotSelected')
    for i in range(1, 5):
        set_brush(find(wbp, 'GadgetSlot%dBackground' % i), slot_tex, (96, 96))
        set_brush(find(wbp, 'GadgetSlot%dSelection' % i), sel_tex, (96, 96))
        # 空き・未選択の枠は低輝度にしつつ、背景の色が透けて濁らない程度の不透明度を保つ。
        background = find(wbp, 'GadgetSlot%dBackground' % i)
        background.set_color_and_opacity(unreal.LinearColor(0.78, 0.86, 0.92, 0.95))
        background.set_render_opacity(1.0)
        icon = find(wbp, 'GadgetSlot%dIcon' % i)
        icon.set_color_and_opacity(unreal.LinearColor(0.92, 0.98, 1.0, 1.0))

    # 3) 文字：数字はDela Gothic One（Result画面と統一）、ラベルはM PLUS 1p。現在値を最も大きく、最大値・区切りは控えめに。
    text(wbp, 'HPLabel', None, 20, LABEL, 'ExtraBold', (26, 12), (96, 30), LEFT)
    text(wbp, 'CurrentHP', None, 38, WHITE_TEXT, 'dela', (214, 12), (62, 58), RIGHT)
    text(wbp, 'TextBlock_196', None, 22, SLASH, 'dela', (279, 31), (20, 34), CENTER)
    text(wbp, 'MaxHP', None, 26, SUB, 'dela', (302, 25), (48, 40), LEFT)
    layout(wbp, 'HealthMeter', (24, 50), (186, 22))

    text(wbp, 'CaptureLabel', None, 20, LABEL, 'ExtraBold', (72, 26), (84, 32), LEFT)
    text(wbp, 'CurrentCaptureCount', None, 38, WHITE_TEXT, 'dela', (160, 8), (62, 58), RIGHT)
    text(wbp, 'CaptureLabel_2', None, 22, SLASH, 'dela', (224, 27), (20, 34), CENTER)
    text(wbp, 'TargetCaptureCount', None, 26, SUB, 'dela', (246, 21), (56, 40), LEFT)
    layout(wbp, 'CaptureBoar', (20, 27), (48, 32))

    # 4) 常時Overlay（Panelの形でMask）と発光。Overlayは最前面、発光はその上。
    hp_tex = brush_texture(find(wbp, 'HPHoloPanel'))
    cap_tex = brush_texture(find(wbp, 'CaptureHoloPanel'))
    OUT['panel_textures'] = [str(hp_tex.get_path_name() if hp_tex else None), str(cap_tex.get_path_name() if cap_tex else None)]
    crt_image(wbp, 'HPCRTOverlay', 'HPPanel', (0, 0), (370, 94), mask=hp_tex)
    crt_image(wbp, 'CaptureCRTOverlay', 'CapturePanel', (0, 0), (318, 86), mask=cap_tex)
    for i, (x, y) in enumerate(SLOT_POS, start=1):
        crt_image(wbp, 'GadgetSlot%dCRTOverlay' % i, 'GadgetPanel', (x + GADGET_PAD, y + GADGET_PAD), (96, 96), mask=slot_tex, intensity=0.8)
    crt_image(wbp, 'HPWarningGlow', 'HPPanel', (0, 0), (370, 94), overlay=False,
              material=unreal.load_asset(DST + '/MI_UI_CRT_Glow_Warning'))
    crt_image(wbp, 'CaptureFocusGlow', 'CapturePanel', (0, 0), (318, 86), overlay=False,
              material=unreal.load_asset(DST + '/MI_UI_CRT_Glow_Capture'))
    for i, (x, y) in enumerate(SLOT_POS, start=1):
        crt_image(wbp, 'GadgetSlot%dFocusGlow' % i, 'GadgetPanel', (x + GADGET_PAD, y + GADGET_PAD), (96, 96), overlay=False,
                  material=unreal.load_asset(DST + '/MI_UI_CRT_Glow_Focus'))

    unreal.BlueprintEditorLibrary.compile_blueprint(wbp)
    cdo = unreal.get_default_object(wbp.generated_class())
    cdo.set_editor_property('health_screen_widget_name', 'HealthScreen')
    cdo.set_editor_property('capture_screen_widget_name', 'CaptureScreen')
    cdo.set_editor_property('gadget_screen_widget_name', 'GadgetScreen')
    cdo.set_editor_property('health_warning_glow_widget_name', 'HPWarningGlow')
    cdo.set_editor_property('capture_focus_glow_widget_name', 'CaptureFocusGlow')
    cdo.set_editor_property('gadget_focus_glow_widget_names', ['GadgetSlot%dFocusGlow' % i for i in range(1, 5)])
    cdo.set_editor_property('tint_health_by_ratio', True)
    OUT['hud_saved'] = E.save_loaded_asset(wbp, False)
    OUT['hud_tree'] = L.describe_widget_blueprint(wbp)


def wire_controller():
    bp = unreal.load_asset(PC_BP)
    cdo = unreal.get_default_object(bp.generated_class())
    old_cls = unreal.load_class(None, OLD_HUD + '.WBP_PlayerHUD_C')
    new_cls = unreal.load_class(None, NEW_HUD + '.WBP_PlayerHUD_CRT_C')
    OUT['pc_before'] = str(cdo.get_editor_property('player_hud_widget_class'))
    cdo.set_editor_property('player_hud_widget_class', new_cls)
    cdo.set_editor_property('legacy_player_hud_widget_class', old_cls)
    OUT['pc_saved'] = E.save_loaded_asset(bp, False)


def main():
    import_textures()
    overlay, _, glow = build_materials()
    build_instances(overlay, glow)
    build_hud()
    wire_controller()


if __name__ == '__main__':
    try:
        main()
    except Exception as e:
        import traceback
        OUT['errors'].append(traceback.format_exc())
        unreal.log_error(str(e))
    finally:
        out = ROOT / 'Saved/Verification/CRTUI/setup_result.json'
        os.makedirs(out.parent, exist_ok=True)
        out.write_text(json.dumps(OUT, ensure_ascii=False, indent=1), encoding='utf-8')
        unreal.log_warning('[CRTSetup] COMPLETE errors=%d' % len(OUT['errors']))
