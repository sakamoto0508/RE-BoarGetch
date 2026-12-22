"""ガジェット紹介画像と、解放状態で見え方を変える共通UI Materialを用意し、装備画面へ接続します。何度実行しても同じ結果になります。

  sh Tools/Verification/run_ue_py.sh <このファイルの絶対パス>   （エディタを閉じた状態で実行。先に capture_gadget_portraits.py・make_placeholder.js）

作るもの・変えるもの
  /Game/REBoarGetch/UI/GadgetPortrait/T_GadgetPortrait_<GadgetId>   紹介画像（SourceArt/GadgetPortrait/Textures のPNG）
  /Game/REBoarGetch/UI/GadgetPortrait/T_GadgetPortrait_Placeholder  画像が無いガジェット用の共通画像
  /Game/REBoarGetch/UI/GadgetPortrait/M_UI_GadgetPortrait           1枚の画像からシルエット・ホログラム・カラーを描くUI Material
  /Game/REBoarGetch/UI/GadgetPortrait/MI_UI_GadgetPortrait          色・走査線などの見た目の値（調整はここ）
  GadgetCatalogの各GadgetDataAsset     PortraitImage（T_GadgetPortrait_<GadgetId> があれば）、TeaserText（TEASERにあれば）
  WBP_GadgetLoadout_CRT                 詳細欄の Image_DetailIcon を UBoarGadgetPortraitImage にし、Lockの印と状態ラベルを重ねる
結果は Saved/Verification/GadgetPortrait/setup_gadget_portraits.json。
"""
import json
import pathlib
import sys
import traceback
import unreal

ROOT = pathlib.Path(unreal.Paths.project_dir()).resolve()
sys.path.insert(0, str(ROOT / 'SourceArt/CRTUI/Scripts'))
import crt_common as C  # noqa: E402

SRC = ROOT / 'SourceArt/GadgetPortrait'
DST = '/Game/REBoarGetch/UI/GadgetPortrait'
GAME_INSTANCE = '/Game/REBoarGetch/BP/Core/BP_BoarGameInstance.BP_BoarGameInstance_C'
LOADOUT = '/Game/REBoarGetch/BP/WBP/Gameplay/WBP_GadgetLoadout_CRT'
PLACEHOLDER = 'T_GadgetPortrait_Placeholder'
# 未解放でも公開する「大まかな用途」。空のガジェットはRoleTextが出ます。
TEASER = {
    'Net': 'イノシシを捕まえる基本のギア',
    'BoarRadar': '周囲の探索を補助するギア',
}
# MI_UI_GadgetPortrait の見た目（CRTの配色：暗い紺・シアン・黄）。状態の切り替え（HologramAmount・ColorAmount）はC++が書きます。
LOOK_SCALARS = {
    'OutlineWidth': 0.008, 'SilhouetteOpacity': 0.94, 'OutlineOpacity': 1.0, 'HologramOpacity': 0.65, 'EdgeOpacity': 1.0,
    'ScanlineDensity': 90.0, 'ScanlineSpeed': 0.05, 'ScanlineStrength': 0.35, 'AccentStrength': 0.7, 'Brightness': 1.0,
    # 解放演出の走査線の幅（画像の高さに対する割合）とホログラムの発光の強さ。
    'ScanBandWidth': 0.018, 'HologramGlow': 1.0,
}
LOOK_VECTORS = {
    'SilhouetteColor': (0.012, 0.028, 0.065, 1.0),
    'OutlineColor': (0.30, 0.78, 0.95, 1.0),
    'HologramColor': (0.22, 0.85, 1.0, 1.0),
    'AccentColor': (1.0, 0.72, 0.12, 1.0),
}
OUT = {'errors': [], 'textures': {}, 'definitions': {}}


def import_textures():
    pngs = sorted((SRC / 'Textures').glob('T_GadgetPortrait_*.png'))
    tasks = []
    for png in pngs:
        t = unreal.AssetImportTask()
        t.set_editor_property('filename', str(png))
        t.set_editor_property('destination_path', DST)
        t.set_editor_property('replace_existing', True)
        t.set_editor_property('automated', True)
        t.set_editor_property('save', False)
        tasks.append(t)
    C.TOOLS.import_asset_tasks(tasks)
    for png in pngs:
        tex = unreal.load_asset(DST + '/' + png.stem)
        if tex is None:
            raise C.SetupError('texture import failed: ' + png.stem)
        # UI用：ミップ・ストリーミングなし、透過の縁を潰さない非圧縮。
        tex.set_editor_property('compression_settings', unreal.TextureCompressionSettings.TC_EDITOR_ICON)
        tex.set_editor_property('lod_group', unreal.TextureGroup.TEXTUREGROUP_UI)
        tex.set_editor_property('mip_gen_settings', unreal.TextureMipGenSettings.TMGS_NO_MIPMAPS)
        tex.set_editor_property('never_stream', True)
        tex.set_editor_property('srgb', True)
        OUT['textures'][png.stem] = C.E.save_loaded_asset(tex, False)


def build_material():
    """Custom HLSLノード1つで描くUI Material（SourceArt/GadgetPortrait/Shaders/GadgetPortrait.hlsl）。"""
    mel = C.MEL
    mat = C.ensure_asset('M_UI_GadgetPortrait', DST, unreal.Material, unreal.MaterialFactoryNew())
    mel.delete_all_material_expressions(mat)
    mat.set_editor_property('material_domain', unreal.MaterialDomain.MD_UI)
    mat.set_editor_property('blend_mode', unreal.BlendMode.BLEND_TRANSLUCENT)
    scalars = [('HologramAmount', 0.0), ('ColorAmount', 1.0), ('ColorReveal', 1.0), ('FormProgress', 1.0),
               ('ScanGlow', 0.0), ('SuccessGlow', 0.0)] + list(LOOK_SCALARS.items())
    vectors = list(LOOK_VECTORS.items())
    custom = mel.create_material_expression(mat, unreal.MaterialExpressionCustom, -300, 0)
    custom.set_editor_property('code', (SRC / 'Shaders/GadgetPortrait.hlsl').read_text(encoding='utf-8'))
    custom.set_editor_property('output_type', unreal.CustomMaterialOutputType.CMOT_FLOAT4)
    custom.set_editor_property('description', 'Gadget Portrait (SourceArt/GadgetPortrait/Shaders/GadgetPortrait.hlsl)')
    inputs = []
    for n in ['UV', 'Time', 'Portrait'] + [s for s, _ in scalars] + [v for v, _ in vectors]:
        ci = unreal.CustomInput()
        ci.set_editor_property('input_name', n)
        inputs.append(ci)
    custom.set_editor_property('inputs', inputs)
    y = -900
    for n, cls in (('UV', unreal.MaterialExpressionTextureCoordinate), ('Time', unreal.MaterialExpressionTime)):
        e = mel.create_material_expression(mat, cls, -800, y)
        mel.connect_material_expressions(e, '', custom, n)
        y += 80
    tex = mel.create_material_expression(mat, unreal.MaterialExpressionTextureObjectParameter, -800, y)
    tex.set_editor_property('parameter_name', 'Portrait')
    tex.set_editor_property('texture', unreal.load_asset(DST + '/' + PLACEHOLDER))
    tex.set_editor_property('sampler_type', unreal.MaterialSamplerType.SAMPLERTYPE_COLOR)
    mel.connect_material_expressions(tex, '', custom, 'Portrait')
    y += 160
    for n, default in scalars:
        e = mel.create_material_expression(mat, unreal.MaterialExpressionScalarParameter, -800, y)
        e.set_editor_property('parameter_name', n)
        e.set_editor_property('default_value', default)
        mel.connect_material_expressions(e, '', custom, n)
        y += 70
    for n, default in vectors:
        e = mel.create_material_expression(mat, unreal.MaterialExpressionVectorParameter, -800, y)
        e.set_editor_property('parameter_name', n)
        e.set_editor_property('default_value', unreal.LinearColor(*default))
        mel.connect_material_expressions(e, '', custom, n)
        y += 130
    rgb = mel.create_material_expression(mat, unreal.MaterialExpressionComponentMask, 0, -60)
    for c, on in (('r', True), ('g', True), ('b', True), ('a', False)):
        rgb.set_editor_property(c, on)
    alpha = mel.create_material_expression(mat, unreal.MaterialExpressionComponentMask, 0, 60)
    for c, on in (('r', False), ('g', False), ('b', False), ('a', True)):
        alpha.set_editor_property(c, on)
    mel.connect_material_expressions(custom, '', rgb, '')
    mel.connect_material_expressions(custom, '', alpha, '')
    mel.connect_material_property(rgb, '', unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    mel.connect_material_property(alpha, '', unreal.MaterialProperty.MP_OPACITY)
    mel.recompile_material(mat)
    OUT['material'] = C.E.save_loaded_asset(mat, False)

    mi = C.ensure_asset('MI_UI_GadgetPortrait', DST, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    mi.set_editor_property('parent', mat)
    mel.clear_all_material_instance_parameters(mi)
    for k, v in LOOK_SCALARS.items():
        mel.set_material_instance_scalar_parameter_value(mi, k, v)
    for k, v in LOOK_VECTORS.items():
        mel.set_material_instance_vector_parameter_value(mi, k, unreal.LinearColor(*v))
    mel.update_material_instance(mi)
    OUT['instance'] = C.E.save_loaded_asset(mi, False)
    return mi


def connect_definitions():
    """Catalogの各定義へ、命名規則（T_GadgetPortrait_<GadgetId>）の画像と短い用途を設定します。画像が無いガジェットは触りません。"""
    for cls in unreal.get_default_object(unreal.load_class(None, GAME_INSTANCE)).get_editor_property('gadget_catalog'):
        d = unreal.get_default_object(cls).get_editor_property('gadget_definition')
        if d is None:
            continue
        gid = str(d.get_editor_property('gadget_id'))
        tex = unreal.load_asset('%s/T_GadgetPortrait_%s' % (DST, gid)) if C.E.does_asset_exist('%s/T_GadgetPortrait_%s' % (DST, gid)) else None
        changed = False
        if tex is not None and d.get_editor_property('portrait_image') != tex:
            d.set_editor_property('portrait_image', tex)
            changed = True
        teaser = TEASER.get(gid)
        if teaser is not None and str(d.get_editor_property('teaser_text')) != teaser:
            d.set_editor_property('teaser_text', unreal.Text(teaser))
            changed = True
        saved = C.E.save_loaded_asset(d, False) if changed else 'unchanged'
        OUT['definitions'][gid] = {'portrait': tex.get_path_name() if tex else None, 'teaser': teaser, 'saved': saved}


def connect_loadout(mi):
    wbp = unreal.load_asset(LOADOUT)
    panel = 'LoadoutPanel'
    icon = C.L.find_blueprint_widget(wbp, 'Image_DetailIcon')
    if icon is not None and not isinstance(icon, unreal.BoarGadgetPortraitImage):
        C.L.remove_widget(wbp, 'Image_DetailIcon')
    portrait = C.widget(wbp, unreal.BoarGadgetPortraitImage, 'Image_DetailIcon', panel, (58, 546), (150, 150))
    portrait.set_editor_property('portrait_material', mi)
    portrait.set_editor_property('placeholder_texture', unreal.load_asset(DST + '/' + PLACEHOLDER))
    portrait.set_visibility(unreal.SlateVisibility.HIT_TEST_INVISIBLE)

    # Lockの印（右上）と状態ラベル（下端）。表示・非表示と文言はC++が状態に合わせて切り替える。
    lock = C.widget(wbp, unreal.Image, 'Image_PortraitLock', panel, (178, 548), (26, 26))
    C.set_brush(lock, unreal.load_asset(C.TEX_DST + '/T_CRT_IconLock'), (26, 26))
    lock.set_visibility(unreal.SlateVisibility.COLLAPSED)
    # 状態ラベルは暗い帯（Border）の上に置き、画像や枠の角と重なっても読めるようにする。表示・非表示は帯ごと切り替わる。
    box = C.widget(wbp, unreal.Border, 'PortraitBadgeBox', panel, (58, 672), (150, 24))
    box.set_editor_property('brush_color', unreal.LinearColor(0.004, 0.012, 0.03, 0.82))
    box.set_editor_property('padding', unreal.Margin(0, 0, 0, 0))
    box.set_editor_property('horizontal_alignment', unreal.HorizontalAlignment.H_ALIGN_CENTER)
    box.set_editor_property('vertical_alignment', unreal.VerticalAlignment.V_ALIGN_CENTER)
    box.set_visibility(unreal.SlateVisibility.COLLAPSED)
    C.widget(wbp, unreal.TextBlock, 'Text_PortraitBadge', 'PortraitBadgeBox')
    if not C.L.move_widget(wbp, 'Text_PortraitBadge', 'PortraitBadgeBox'):
        raise C.SetupError('move failed: Text_PortraitBadge')
    badge = C.text(wbp, 'Text_PortraitBadge', '', 14, (0.62, 0.86, 1.0, 1.0), 'ExtraBold', C.CENTER, shadow=False)
    badge.set_visibility(unreal.SlateVisibility.HIT_TEST_INVISIBLE)

    # 描画順：詳細欄の背景の上に画像→印→ラベル、その上に光と走査線。
    for name in ('Image_DetailIcon', 'Image_PortraitLock', 'PortraitBadgeBox',
                 'DetailScanGlow', 'UnlockGlow', 'EquipGlow', 'LabCRTOverlay'):
        C.L.set_child_order(wbp, name, 999)
    C.compile_and_save(wbp)
    OUT['loadout'] = C.L.describe_widget_blueprint(wbp)


def main():
    import_textures()
    mi = build_material()
    connect_definitions()
    connect_loadout(mi)


try:
    main()
except Exception:
    OUT['errors'].append(traceback.format_exc())
    unreal.log_error(OUT['errors'][-1])
finally:
    out = ROOT / 'Saved/Verification/GadgetPortrait/setup_gadget_portraits.json'
    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_text(json.dumps(OUT, ensure_ascii=False, indent=1), encoding='utf-8')
    unreal.log_warning('[GadgetPortraitSetup] COMPLETE errors=%d' % len(OUT['errors']))
