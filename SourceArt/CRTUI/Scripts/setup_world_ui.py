"""CRT UI Phase C-5：World Space UI（檻HPゲージ・施設サイン）の見た目を整えるセットアップ（再実行可）。

  node SourceArt/CRTUI/build_world_textures.js
  bash Plugins/ActionCameraFramework/Scripts/RunEditorPython.sh "<絶対パス>/SourceArt/CRTUI/Scripts/setup_world_ui.py"

作るもの・変えるもの
- M_WorldUI_Widget（新規）：Widget ComponentのRender Target（SlateUI）を貼るMaterial。Render Targetの値はガンマ空間なので、
  2.2乗して線形へ戻してからEmissiveへ出します（そのまま出すと色が白っぽく抜けるため）。Masked・Unlit。
- MI_WorldUI_CageGauge（新規）：檻HPゲージ用。BP_CageのCagePresentation.GaugeMaterialへ設定します。
- WBP_CageHealth_CRT（新規、WBP_CageHealthの複製）：低HP警告（PulseIndicator）を、下端の細い線からパネル外形の赤い縁取りへ変えます。
  Binding名・点滅の仕組み（UCageHealthWidget）は同じです。BP_CageのGaugeWidgetClassをこれへ切り替えます（旧WBPは残します）。
- M_FacilityUI_Widget（既存）：同じ理由で、Render Targetの色を2.2乗してから明るさ（Intensity）を掛けます。
- WBP_FacilitySign（既存）：副題（日本語の案内）をM PLUS 1p ExtraBoldにし、施設ラベル・銘板の副題を少し大きくします
  （PS1の画素化で読めなかったため）。2.2乗で暗くなる副題の分だけ明るさ（Intensity）を上げます。Title・色・レイアウトの計算は変えません。
"""
import pathlib
import sys

import unreal

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
import crt_common as C  # noqa: E402

WORLD = '/Game/REBoarGetch/UI/World'
TEX = WORLD + '/Textures'
E, MEL, L = C.E, C.MEL, C.L
GAUGE_OLD = '/Game/REBoarGetch/BP/Widget/WBP_CageHealth'
GAUGE_NEW = '/Game/REBoarGetch/BP/Widget/WBP_CageHealth_CRT'
GAMMA = 2.2


def import_world_texture(name):
    t = unreal.AssetImportTask()
    t.set_editor_property('filename', str(C.SRC / 'Textures' / (name + '.png')))
    t.set_editor_property('destination_path', TEX)
    t.set_editor_property('replace_existing', True)
    t.set_editor_property('automated', True)
    t.set_editor_property('save', False)
    C.TOOLS.import_asset_tasks([t])
    tex = unreal.load_asset(TEX + '/' + name)
    if tex is None:
        raise C.SetupError('texture import failed: ' + name)
    tex.set_editor_property('compression_settings', unreal.TextureCompressionSettings.TC_EDITOR_ICON)
    tex.set_editor_property('lod_group', unreal.TextureGroup.TEXTUREGROUP_UI)
    tex.set_editor_property('mip_gen_settings', unreal.TextureMipGenSettings.TMGS_NO_MIPMAPS)
    tex.set_editor_property('never_stream', True)
    tex.set_editor_property('srgb', True)
    E.save_loaded_asset(tex, False)
    return tex


def world_widget_material():
    """SlateUI（ガンマ空間のRender Target）→ 2.2乗 → ×Intensity → Emissive、Alpha → Opacity Mask。"""
    m = C.ensure_asset('M_WorldUI_Widget', WORLD, unreal.Material, unreal.MaterialFactoryNew())
    MEL.delete_all_material_expressions(m)
    m.set_editor_property('shading_model', unreal.MaterialShadingModel.MSM_UNLIT)
    m.set_editor_property('blend_mode', unreal.BlendMode.BLEND_MASKED)
    m.set_editor_property('opacity_mask_clip_value', 0.333)
    tex = MEL.create_material_expression(m, unreal.MaterialExpressionTextureSampleParameter2D, -700, 0)
    tex.set_editor_property('parameter_name', 'SlateUI')
    tex.set_editor_property('texture', unreal.load_asset('/Engine/EngineResources/DefaultTexture'))
    power = MEL.create_material_expression(m, unreal.MaterialExpressionPower, -420, -40)
    power.set_editor_property('const_exponent', GAMMA)
    intensity = MEL.create_material_expression(m, unreal.MaterialExpressionScalarParameter, -420, 120)
    intensity.set_editor_property('parameter_name', 'Intensity')
    intensity.set_editor_property('default_value', 1.0)
    mul = MEL.create_material_expression(m, unreal.MaterialExpressionMultiply, -200, 0)
    MEL.connect_material_expressions(tex, 'RGB', power, 'Base')
    MEL.connect_material_expressions(power, '', mul, 'A')
    MEL.connect_material_expressions(intensity, '', mul, 'B')
    MEL.connect_material_property(mul, '', unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    MEL.connect_material_property(tex, 'A', unreal.MaterialProperty.MP_OPACITY_MASK)
    MEL.recompile_material(m)
    if not E.save_loaded_asset(m, False):
        raise C.SetupError('save failed: M_WorldUI_Widget')
    return m


def make_world_mi(name, parent, scalars):
    mi = C.ensure_asset(name, WORLD, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    mi.set_editor_property('parent', parent)
    MEL.clear_all_material_instance_parameters(mi)
    for k, v in scalars.items():
        MEL.set_material_instance_scalar_parameter_value(mi, k, v)
    MEL.update_material_instance(mi)
    E.save_loaded_asset(mi, False)
    return mi


def linearize_facility_widget_material():
    """M_FacilityUI_Widget：Texture.RGB と Intensity の掛け算の間へ2.2乗を入れます（入っていれば何もしません）。"""
    m = unreal.load_asset(WORLD + '/M_FacilityUI_Widget')
    mul = MEL.get_material_property_input_node(m, unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    inputs = MEL.get_inputs_for_material_expression(m, mul)
    if any(isinstance(i, unreal.MaterialExpressionPower) for i in inputs):
        return 'already'
    pin = next(i for i, n in enumerate(inputs) if isinstance(n, unreal.MaterialExpressionTextureSampleParameter2D))
    tex = inputs[pin]
    power = MEL.create_material_expression(m, unreal.MaterialExpressionPower, -260, -60)
    power.set_editor_property('const_exponent', GAMMA)
    MEL.connect_material_expressions(tex, 'RGB', power, 'Base')
    MEL.connect_material_expressions(power, '', mul, 'A' if pin == 0 else 'B')
    MEL.recompile_material(m)
    E.save_loaded_asset(m, False)
    return 'inserted'


def cage_gauge_widget(rim):
    wbp = C.duplicate(GAUGE_OLD, GAUGE_NEW)
    pulse = C.find(wbp, 'PulseIndicator')
    C.set_brush(pulse, rim, size=(632, 96))
    pulse.set_editor_property('color_and_opacity', unreal.LinearColor(1.0, 0.045, 0.025, 1.0))
    # パネル（Frame：位置4,1・大きさ632x96）と同じ矩形に重ね、外形に沿って光らせます。
    C.layout(wbp, 'PulseIndicator', (4, 1), (632, 96))
    d = C.cdo(wbp)
    # 不透明度＝Min + Range × Pulse。縁取りは面積が小さいので、点滅の上側を1まで上げて遠くでも見えるようにします。
    d.set_editor_property('pulse_min_opacity', 0.35)
    d.set_editor_property('pulse_opacity_range', 0.65)
    C.compile_and_save(wbp)
    return wbp


def assign_cage(wbp, mi):
    bp = unreal.load_asset('/Game/REBoarGetch/BP/Cage/BP_Cage')
    cls = wbp.generated_class()
    sub = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
    count = 0
    for h in sub.k2_gather_subobject_data_for_blueprint(bp):
        o = unreal.SubobjectDataBlueprintFunctionLibrary.get_object(unreal.SubobjectDataBlueprintFunctionLibrary.get_data(h))
        if isinstance(o, unreal.CageVisualComponent):
            o.set_editor_property('gauge_widget_class', cls)
            o.set_editor_property('gauge_material', mi)
            count += 1
    if not count:
        raise C.SetupError('CageVisualComponent not found in BP_Cage')
    C.compile_and_save(bp)
    return count


def facility_sign():
    wbp = unreal.load_asset(WORLD + '/WBP_FacilitySign')
    sub = C.find(wbp, 'SubtitleText')
    f = sub.get_editor_property('font')
    f.set_editor_property('font_object', unreal.load_asset(C.MPLUS))
    f.set_editor_property('typeface_font_name', 'ExtraBold')
    sub.set_editor_property('font', f)
    d = C.cdo(wbp)
    styles = d.get_editor_property('tier_styles')
    # 2.2乗で中間色（シアンの副題）が暗くなる分を、明るさ（Intensity）で補います。白い題名は元から上限付近なので変わりません。
    for tier, size, intensity in ((unreal.FacilitySignTier.FACILITY_LABEL, 9.0, 2.0), (unreal.FacilitySignTier.NAMEPLATE, 7.0, 1.6)):
        s = styles[tier]
        s.set_editor_property('subtitle_size', size)
        s.set_editor_property('intensity', intensity)
        styles[tier] = s
    d.set_editor_property('tier_styles', styles)
    C.compile_and_save(wbp)


rim = import_world_texture('T_WorldUI_GaugeAlertRim')
base = world_widget_material()
gauge_mi = make_world_mi('MI_WorldUI_CageGauge', base, {'Intensity': 1.0})
state = linearize_facility_widget_material()
gauge = cage_gauge_widget(rim)
n = assign_cage(gauge, gauge_mi)
facility_sign()
unreal.log_warning('[WorldUI] COMPLETE facility_material=%s cage_components=%d' % (state, n))
