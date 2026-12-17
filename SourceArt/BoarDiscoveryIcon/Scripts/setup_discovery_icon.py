"""発見アイコン（Boarの頭上の「！」）のTexture・Material・Material InstanceをImport／作成します（再実行可）。

  "C:/Program Files/Blender Foundation/Blender 5.2/blender.exe" -b --python build_discovery_icon.py
  bash Tools/Verification/run_ue_py.sh "<絶対パス>/SourceArt/BoarDiscoveryIcon/Scripts/setup_discovery_icon.py"

作るもの（/Game/REBoarGetch/UI/World/DiscoveryIcon）
- T_BoarDiscoveryIcon：Blenderで描いた透過PNG。周囲が透明なので、Clampで板の外側は透明になります。
- M_BoarDiscoveryIcon：Translucent・Unlit。UBoarDiscoveryIconComponentが渡すIconRect（板のUVでのアイコンの範囲 U0,V0,U1,V1）へ
  画像を写し、Fade（不透明度）を掛けます。ポップアップの拡大・持ち上がり・Fadeはこの2つのParameterだけで行います。
- MI_BoarDiscoveryIcon：上のMaterialにTextureを設定したもの。
- C_BoarDiscoveryIconDistanceScale：カメラからの距離→大きさの倍率（遠くでも「！」が潰れないように）。
変えるもの
- BP_NormalBoar（Red／Blueはその子）：ABoarBaseから継承したDiscoveryIconComponentへMI_BoarDiscoveryIconと距離カーブを設定します
  （C++で既定値を読み込むと起動時からMaterialが常駐し、このスクリプトでMaterialを作り直せなくなるため、BP側で持たせます）。
"""
import pathlib

import unreal

ROOT = pathlib.Path(unreal.Paths.project_dir()).resolve()
PNG = ROOT / 'SourceArt/BoarDiscoveryIcon/Textures/T_BoarDiscoveryIcon.png'
DST = '/Game/REBoarGetch/UI/World/DiscoveryIcon'
BOARS = ['/Game/REBoarGetch/BP/Boar/BP_NormalBoar', '/Game/REBoarGetch/BP/Boar/BP_RedBoar', '/Game/REBoarGetch/BP/Boar/BP_BlueBoar']
# カメラからの距離（cm）と大きさの倍率。プレイヤーの視認範囲（約12m）＋追従カメラの距離までは見分けやすい大きさを保ちます。
DISTANCE_SCALE = [(0.0, 1.0), (1000.0, 1.0), (2500.0, 2.0)]

E = unreal.EditorAssetLibrary
MEL = unreal.MaterialEditingLibrary
TOOLS = unreal.AssetToolsHelpers.get_asset_tools()


class SetupError(RuntimeError):
    pass


def ensure_asset(name, cls, factory):
    path = DST + '/' + name
    if E.does_asset_exist(path):
        return unreal.load_asset(path)
    return TOOLS.create_asset(name, DST, cls, factory)


def import_texture():
    t = unreal.AssetImportTask()
    t.set_editor_property('filename', str(PNG))
    t.set_editor_property('destination_path', DST)
    t.set_editor_property('destination_name', 'T_BoarDiscoveryIcon')
    t.set_editor_property('replace_existing', True)
    t.set_editor_property('automated', True)
    t.set_editor_property('save', False)
    TOOLS.import_asset_tasks([t])
    tex = unreal.load_asset(DST + '/T_BoarDiscoveryIcon')
    if tex is None:
        raise SetupError('texture import failed')
    # 少ない色面の境目を圧縮でにじませないよう非圧縮にし、遠くで細かく揺れないようMipは残します。
    tex.set_editor_property('compression_settings', unreal.TextureCompressionSettings.TC_EDITOR_ICON)
    tex.set_editor_property('lod_group', unreal.TextureGroup.TEXTUREGROUP_EFFECTS)
    tex.set_editor_property('mip_gen_settings', unreal.TextureMipGenSettings.TMGS_FROM_TEXTURE_GROUP)
    tex.set_editor_property('never_stream', True)
    tex.set_editor_property('srgb', True)
    tex.set_editor_property('address_x', unreal.TextureAddress.TA_CLAMP)
    tex.set_editor_property('address_y', unreal.TextureAddress.TA_CLAMP)
    if not E.save_loaded_asset(tex, False):
        raise SetupError('save failed: T_BoarDiscoveryIcon')
    return tex


def expr(m, cls, x, y):
    return MEL.create_material_expression(m, cls, x, y)


def build_material(tex):
    m = ensure_asset('M_BoarDiscoveryIcon', unreal.Material, unreal.MaterialFactoryNew())
    MEL.delete_all_material_expressions(m)
    m.set_editor_property('shading_model', unreal.MaterialShadingModel.MSM_UNLIT)
    m.set_editor_property('blend_mode', unreal.BlendMode.BLEND_TRANSLUCENT)
    m.set_editor_property('two_sided', False)

    uv = expr(m, unreal.MaterialExpressionTextureCoordinate, -1200, 0)
    rect = expr(m, unreal.MaterialExpressionVectorParameter, -1200, 160)
    rect.set_editor_property('parameter_name', 'IconRect')
    rect.set_editor_property('default_value', unreal.LinearColor(0.0, 0.0, 1.0, 1.0))
    rect_min = expr(m, unreal.MaterialExpressionComponentMask, -950, 120)
    rect_min.set_editor_property('r', True)
    rect_min.set_editor_property('g', True)
    rect_max = expr(m, unreal.MaterialExpressionComponentMask, -950, 240)
    # ComponentMaskはR・Gが既定でONなので、右下（B・A）だけを取るにはR・Gを外します。
    rect_max.set_editor_property('r', False)
    rect_max.set_editor_property('g', False)
    rect_max.set_editor_property('b', True)
    rect_max.set_editor_property('a', True)
    # VectorParameterの既定の出力はRGB（3成分）なので、Aも使う範囲はRGBA出力から取ります。
    MEL.connect_material_expressions(rect, 'RGBA', rect_min, '')
    MEL.connect_material_expressions(rect, 'RGBA', rect_max, '')

    # 板のUV → アイコン画像のUV：(UV - 範囲の左上) / 範囲の大きさ。大きさ0（倍率0）でも割り算が壊れないよう下限を付けます。
    size = expr(m, unreal.MaterialExpressionSubtract, -750, 220)
    MEL.connect_material_expressions(rect_max, '', size, 'A')
    MEL.connect_material_expressions(rect_min, '', size, 'B')
    safe = expr(m, unreal.MaterialExpressionMax, -600, 220)
    safe.set_editor_property('const_b', 0.0001)
    MEL.connect_material_expressions(size, '', safe, 'A')
    offset = expr(m, unreal.MaterialExpressionSubtract, -750, 60)
    MEL.connect_material_expressions(uv, '', offset, 'A')
    MEL.connect_material_expressions(rect_min, '', offset, 'B')
    icon_uv = expr(m, unreal.MaterialExpressionDivide, -450, 100)
    MEL.connect_material_expressions(offset, '', icon_uv, 'A')
    MEL.connect_material_expressions(safe, '', icon_uv, 'B')

    sample = expr(m, unreal.MaterialExpressionTextureSampleParameter2D, -250, 60)
    sample.set_editor_property('parameter_name', 'IconTexture')
    sample.set_editor_property('texture', tex)
    MEL.connect_material_expressions(icon_uv, '', sample, 'UVs')

    fade = expr(m, unreal.MaterialExpressionScalarParameter, -250, 300)
    fade.set_editor_property('parameter_name', 'Fade')
    fade.set_editor_property('default_value', 1.0)
    opacity = expr(m, unreal.MaterialExpressionMultiply, -20, 220)
    MEL.connect_material_expressions(sample, 'A', opacity, 'A')
    MEL.connect_material_expressions(fade, '', opacity, 'B')

    MEL.connect_material_property(sample, 'RGB', unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    MEL.connect_material_property(opacity, '', unreal.MaterialProperty.MP_OPACITY)
    MEL.recompile_material(m)
    if not E.save_loaded_asset(m, False):
        raise SetupError('save failed: M_BoarDiscoveryIcon')
    return m


def build_instance(parent, tex):
    mi = ensure_asset('MI_BoarDiscoveryIcon', unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    mi.set_editor_property('parent', parent)
    MEL.clear_all_material_instance_parameters(mi)
    MEL.set_material_instance_texture_parameter_value(mi, 'IconTexture', tex)
    MEL.update_material_instance(mi)
    if not E.save_loaded_asset(mi, False):
        raise SetupError('save failed: MI_BoarDiscoveryIcon')
    return mi


def build_distance_curve():
    """カメラからの距離（cm）→ 大きさの倍率。10mまでは等倍（約40cm）、25mで2倍まで直線で大きくします。"""
    curve = ensure_asset('C_BoarDiscoveryIconDistanceScale', unreal.CurveFloat, unreal.CurveFloatFactory())
    # PythonにはRichCurveのKey編集APIが無いため、C++の補助関数でKeyを丸ごと置き換えます（再実行しても同じ内容になります）。
    if not unreal.BoarUIAuthoringLibrary.set_curve_float_keys(curve, [unreal.Vector2D(d, s) for d, s in DISTANCE_SCALE]):
        raise SetupError('curve keys failed')
    for distance, scale in DISTANCE_SCALE:
        got = curve.get_float_value(distance)
        if abs(got - scale) > 1e-3:
            raise SetupError('curve key mismatch at %s: %s' % (distance, got))
    if not E.save_loaded_asset(curve, False):
        raise SetupError('save failed: C_BoarDiscoveryIconDistanceScale')
    return curve


def assign_boars(mi, curve):
    sub = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
    lib = unreal.SubobjectDataBlueprintFunctionLibrary
    for path in BOARS:
        bp = unreal.load_asset(path)
        comps = [lib.get_object(lib.get_data(h)) for h in sub.k2_gather_subobject_data_for_blueprint(bp)]
        comps = [c for c in comps if isinstance(c, unreal.BoarDiscoveryIconComponent)]
        if len(comps) != 1:
            raise SetupError('DiscoveryIconComponent not found once in ' + path)
        # Red／BlueはNormalの子なので、Normalへの設定を継承していれば保存しません（差分を出さない）。
        if comps[0].get_editor_property('icon_material') == mi and comps[0].get_editor_property('distance_to_size_curve') == curve:
            continue
        comps[0].set_editor_property('icon_material', mi)
        comps[0].set_editor_property('distance_to_size_curve', curve)
        unreal.BlueprintEditorLibrary.compile_blueprint(bp)
        if not E.save_loaded_asset(bp, False):
            raise SetupError('save failed: ' + path)


tex = import_texture()
mat = build_material(tex)
mi = build_instance(mat, tex)
curve = build_distance_curve()
assign_boars(mi, curve)
unreal.log_warning('[DiscoveryIcon] COMPLETE texture=%s material=%s instance=%s' % (
    tex.get_path_name(), mat.get_path_name(), mi.get_path_name()))
