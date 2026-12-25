"""研究所の試用タブで流すガジェットの実演を取り込み、装備画面の左列へ接続します。何度実行しても同じ結果になります。

  sh Tools/Verification/run_ue_py.sh <このファイルの絶対パス>   （エディタを閉じた状態で実行。先に make_preview_sheet.js）

作るもの・変えるもの
  /Game/REBoarGetch/UI/GadgetPreview/T_GadgetPreview_<GadgetId>  コマを並べた画像
  /Game/REBoarGetch/UI/GadgetPreview/M_UI_GadgetPreview          コマ送りをするUI Material
  /Game/REBoarGetch/UI/GadgetPreview/MI_UI_GadgetPreview         見た目の値（調整はここ）
  GadgetCatalogの各GadgetDataAsset  PreviewClip（CLIPSにあるガジェットだけ）
  WBP_GadgetLoadout_CRT             InfoAreaに Image_GadgetPreview と Text_PreviewCaption、Text_PreviewNoSignal を足す（既にあれば変えない）
結果は Saved/Verification/GadgetPreview/setup_gadget_preview.json。
"""
import json
import pathlib
import sys
import traceback
import unreal

ROOT = pathlib.Path(unreal.Paths.project_dir()).resolve()
sys.path.insert(0, str(ROOT / 'SourceArt/CRTUI/Scripts'))
import crt_common as C  # noqa: E402

SRC = ROOT / 'SourceArt/GadgetPreview'
DST = '/Game/REBoarGetch/UI/GadgetPreview'
GAME_INSTANCE = '/Game/REBoarGetch/BP/Core/BP_BoarGameInstance.BP_BoarGameInstance_C'
LOADOUT = '/Game/REBoarGetch/BP/WBP/Gameplay/WBP_GadgetLoadout_CRT'
# GadgetId -> 並び（make_preview_sheet.js の CLIPS と同じ値）
CLIPS = {'Net': {'columns': 7, 'rows': 7, 'frame_count': 49, 'frames_per_second': 12.0},
         'BoarRadar': {'columns': 7, 'rows': 7, 'frame_count': 49, 'frames_per_second': 12.0}}
PREVIEW_POS, PREVIEW_SIZE = (16, 46), (408, 230)
LOOK_SCALARS = {'DisplayAspect': PREVIEW_SIZE[0] / PREVIEW_SIZE[1], 'Brightness': 0.9, 'StillScale': 0.8,
                'NoiseRows': 90.0, 'NoiseFps': 12.0, 'NoiseLevel': 0.55, 'PlateHalfHeight': 0.13}
LOOK_VECTORS = {'BackColor': (0.004, 0.012, 0.03, 1.0), 'NoiseColor': (0.45, 0.75, 0.9, 1.0)}
# ガジェットごとにC++（UBoarGadgetPreviewImage）が書く値の既定値。
CLIP_SCALARS = {'Columns': 1.0, 'Rows': 1.0, 'FrameCount': 1.0, 'FramesPerSecond': 12.0, 'FrameAspect': 1.0, 'StartTime': 0.0,
                'NoSignal': 0.0}
LABEL = (0.62, 0.9, 1.0, 1.0)
OUT = {'errors': [], 'textures': {}, 'definitions': {}}


def import_sheets():
    for gid in CLIPS:
        name = 'T_GadgetPreview_' + gid
        t = unreal.AssetImportTask()
        for k, v in (('filename', str(SRC / 'Textures' / (name + '.png'))), ('destination_path', DST),
                     ('replace_existing', True), ('automated', True), ('save', False)):
            t.set_editor_property(k, v)
        C.TOOLS.import_asset_tasks([t])
        tex = unreal.load_asset(DST + '/' + name)
        if tex is None:
            raise C.SetupError('texture import failed: ' + name)
        for k, v in (('compression_settings', unreal.TextureCompressionSettings.TC_BC7),
                     ('lod_group', unreal.TextureGroup.TEXTUREGROUP_UI),
                     ('mip_gen_settings', unreal.TextureMipGenSettings.TMGS_NO_MIPMAPS),
                     ('never_stream', True), ('srgb', True)):
            tex.set_editor_property(k, v)
        OUT['textures'][name] = [C.E.save_loaded_asset(tex, False), tex.blueprint_get_size_x(), tex.blueprint_get_size_y()]


def build_material():
    mel = C.MEL
    mat = C.ensure_asset('M_UI_GadgetPreview', DST, unreal.Material, unreal.MaterialFactoryNew())
    mel.delete_all_material_expressions(mat)
    mat.set_editor_property('material_domain', unreal.MaterialDomain.MD_UI)
    mat.set_editor_property('blend_mode', unreal.BlendMode.BLEND_OPAQUE)
    scalars = dict(CLIP_SCALARS, **LOOK_SCALARS)
    custom = mel.create_material_expression(mat, unreal.MaterialExpressionCustom, -300, 0)
    custom.set_editor_property('code', (SRC / 'Shaders/GadgetPreview.hlsl').read_text(encoding='utf-8'))
    custom.set_editor_property('output_type', unreal.CustomMaterialOutputType.CMOT_FLOAT3)
    custom.set_editor_property('description', 'Gadget Preview (SourceArt/GadgetPreview/Shaders/GadgetPreview.hlsl)')
    inputs = []
    for n in ['UV', 'Time', 'Sheet'] + list(scalars) + list(LOOK_VECTORS):
        ci = unreal.CustomInput()
        ci.set_editor_property('input_name', n)
        inputs.append(ci)
    custom.set_editor_property('inputs', inputs)

    def connect(cls, name, y, **props):
        e = mel.create_material_expression(mat, cls, -800, y)
        for k, v in props.items():
            e.set_editor_property(k, v)
        if not mel.connect_material_expressions(e, '', custom, name):
            raise C.SetupError('connect failed: ' + name)

    connect(unreal.MaterialExpressionTextureCoordinate, 'UV', -500)
    connect(unreal.MaterialExpressionTime, 'Time', -420)
    connect(unreal.MaterialExpressionTextureObjectParameter, 'Sheet', -340, parameter_name='Sheet',
            texture=unreal.load_asset(DST + '/T_GadgetPreview_' + next(iter(CLIPS))), sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_COLOR)
    y = -180
    for n, v in scalars.items():
        connect(unreal.MaterialExpressionScalarParameter, n, y, parameter_name=n, default_value=v)
        y += 80
    for n, v in LOOK_VECTORS.items():
        connect(unreal.MaterialExpressionVectorParameter, n, y, parameter_name=n, default_value=unreal.LinearColor(*v))
    mel.connect_material_property(custom, '', unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    mel.recompile_material(mat)
    OUT['material'] = C.E.save_loaded_asset(mat, False)

    mi = C.ensure_asset('MI_UI_GadgetPreview', DST, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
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
    for cls in unreal.get_default_object(unreal.load_class(None, GAME_INSTANCE)).get_editor_property('gadget_catalog'):
        d = unreal.get_default_object(cls).get_editor_property('gadget_definition')
        gid = str(d.get_editor_property('gadget_id')) if d else ''
        if gid not in CLIPS:
            continue
        clip = unreal.BoarGadgetPreviewClip()
        clip.set_editor_property('sheet', unreal.load_asset('%s/T_GadgetPreview_%s' % (DST, gid)))
        for k, v in CLIPS[gid].items():
            clip.set_editor_property(k, v)
        d.set_editor_property('preview_clip', clip)
        OUT['definitions'][gid] = C.E.save_loaded_asset(d, False)
    if set(OUT['definitions']) != set(CLIPS):
        raise C.SetupError('gadget definition not found in the catalog')


def add_no_signal(wbp):
    """砂嵐の中央に重ねる文字。文章はClass DefaultsのTexts（PreviewNoSignal）から入る。"""
    C.widget(wbp, unreal.TextBlock, 'Text_PreviewNoSignal', 'InfoArea')
    label = C.text(wbp, 'Text_PreviewNoSignal', '', 24, LABEL, 'ExtraBold', C.CENTER, shadow=False,
                   pos=(PREVIEW_POS[0], PREVIEW_POS[1] + PREVIEW_SIZE[1] // 2 - 20), box=(PREVIEW_SIZE[0], 40))
    label.set_visibility(unreal.SlateVisibility.COLLAPSED)


def connect_loadout(mi):
    wbp = unreal.load_asset(LOADOUT)
    # 既にある欄には触れない（後から画面側で調整した位置・大きさを戻さないため）。
    missing_label = C.L.find_blueprint_widget(wbp, 'Text_PreviewNoSignal') is None
    existing = C.L.find_blueprint_widget(wbp, 'Image_GadgetPreview')
    if existing is not None and existing.get_editor_property('preview_material') == mi:
        if missing_label:
            add_no_signal(wbp)
            C.compile_and_save(wbp)
        OUT['loadout'] = 'label added' if missing_label else 'unchanged'
        return
    image = C.widget(wbp, unreal.BoarGadgetPreviewImage, 'Image_GadgetPreview', 'InfoArea', PREVIEW_POS, PREVIEW_SIZE)
    image.set_editor_property('preview_material', mi)
    image.set_visibility(unreal.SlateVisibility.COLLAPSED)
    C.widget(wbp, unreal.TextBlock, 'Text_PreviewCaption', 'InfoArea')
    caption = C.text(wbp, 'Text_PreviewCaption', '', 13, LABEL, 'ExtraBold', C.CENTER, shadow=False, pos=(16, 288), box=(408, 26))
    caption.set_visibility(unreal.SlateVisibility.COLLAPSED)
    if missing_label:
        add_no_signal(wbp)
    C.compile_and_save(wbp)


def main():
    import_sheets()
    mi = build_material()
    connect_definitions()
    connect_loadout(mi)


try:
    main()
except Exception:
    OUT['errors'].append(traceback.format_exc())
    unreal.log_error(OUT['errors'][-1])
finally:
    out = ROOT / 'Saved/Verification/GadgetPreview/setup_gadget_preview.json'
    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_text(json.dumps(OUT, ensure_ascii=False, indent=1), encoding='utf-8')
    unreal.log_warning('[GadgetPreviewSetup] COMPLETE errors=%d' % len(OUT['errors']))
