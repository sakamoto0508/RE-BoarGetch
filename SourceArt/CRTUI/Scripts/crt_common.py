"""CRT UIのセットアップスクリプトで共有する小さな関数（Texture Import・MI作成・Widget配置・文字設定）。

setup_crt_screens.py などから import して使います。単体では実行しません。
"""
import pathlib
import unreal

ROOT = pathlib.Path(unreal.Paths.project_dir()).resolve()
SRC = ROOT / 'SourceArt/CRTUI'
DST = '/Game/REBoarGetch/UI/CRT'
TEX_DST = DST + '/Textures'
DELA = '/Game/REBoarGetch/UI/Fonts/DelaGothicOne_Font'
MPLUS = '/Game/REBoarGetch/UI/Fonts/MPLUS1p_Font'

E = unreal.EditorAssetLibrary
MEL = unreal.MaterialEditingLibrary
TOOLS = unreal.AssetToolsHelpers.get_asset_tools()
L = unreal.BoarUIAuthoringLibrary

LEFT, RIGHT, CENTER = unreal.TextJustify.LEFT, unreal.TextJustify.RIGHT, unreal.TextJustify.CENTER


class SetupError(RuntimeError):
    pass


def ensure_asset(name, folder, cls, factory):
    path = folder + '/' + name
    if E.does_asset_exist(path):
        return unreal.load_asset(path)
    return TOOLS.create_asset(name, folder, cls, factory)


def import_textures(names):
    """SourceArt/CRTUI/Textures の指定PNGを /Game/REBoarGetch/UI/CRT/Textures へImportし、UI用の設定にします。"""
    tasks = []
    for name in names:
        t = unreal.AssetImportTask()
        t.set_editor_property('filename', str(SRC / 'Textures' / (name + '.png')))
        t.set_editor_property('destination_path', TEX_DST)
        t.set_editor_property('replace_existing', True)
        t.set_editor_property('automated', True)
        t.set_editor_property('save', False)
        tasks.append(t)
    TOOLS.import_asset_tasks(tasks)
    result = {}
    for name in names:
        tex = unreal.load_asset(TEX_DST + '/' + name)
        if tex is None:
            raise SetupError('texture import failed: ' + name)
        # UI用：ミップ・ストリーミングなし、UI用の圧縮（細い線を潰さない）。
        tex.set_editor_property('compression_settings', unreal.TextureCompressionSettings.TC_EDITOR_ICON)
        tex.set_editor_property('lod_group', unreal.TextureGroup.TEXTUREGROUP_UI)
        tex.set_editor_property('mip_gen_settings', unreal.TextureMipGenSettings.TMGS_NO_MIPMAPS)
        tex.set_editor_property('never_stream', True)
        tex.set_editor_property('srgb', True)
        result[name] = E.save_loaded_asset(tex, False)
    return result


def make_mi(name, parent_path, scalars=None, vectors=None, textures=None):
    mi = ensure_asset(name, DST, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    mi.set_editor_property('parent', unreal.load_asset(parent_path))
    MEL.clear_all_material_instance_parameters(mi)
    for k, v in (scalars or {}).items():
        MEL.set_material_instance_scalar_parameter_value(mi, k, v)
    for k, v in (vectors or {}).items():
        MEL.set_material_instance_vector_parameter_value(mi, k, unreal.LinearColor(*v))
    for k, v in (textures or {}).items():
        MEL.set_material_instance_texture_parameter_value(mi, k, unreal.load_asset(v))
    MEL.update_material_instance(mi)
    if not E.save_loaded_asset(mi, False):
        raise SetupError('save failed: ' + name)
    return mi


def vec(x, y):
    v = unreal.DeprecateSlateVector2D()
    v.set_editor_property('x', x)
    v.set_editor_property('y', y)
    return v


def find(wbp, name):
    w = L.find_blueprint_widget(wbp, name)
    if w is None:
        raise SetupError('widget not found: ' + name)
    return w


def set_brush(widget, resource, size=None, box_margin=None):
    """ImageのBrushを差し替えます。box_marginを渡すとBox（9スライス）描画にして角の形を保ちます。"""
    b = widget.get_editor_property('brush')
    b.set_editor_property('resource_object', resource)
    if box_margin is not None:
        b.set_editor_property('draw_as', unreal.SlateBrushDrawType.BOX)
        b.set_editor_property('margin', unreal.Margin(box_margin, box_margin, box_margin, box_margin))
    else:
        b.set_editor_property('draw_as', unreal.SlateBrushDrawType.IMAGE)
    if size:
        b.set_editor_property('image_size', vec(*size))
    widget.set_editor_property('brush', b)


def layout(wbp, name, pos, size):
    if not L.set_canvas_slot_layout(wbp, name, unreal.Vector2D(*pos), unreal.Vector2D(*size), False):
        raise SetupError('layout failed: ' + name)


def anchors(wbp, name, amin, amax, align=(0, 0)):
    if not L.set_canvas_slot_anchors(wbp, name, unreal.Vector2D(*amin), unreal.Vector2D(*amax), unreal.Vector2D(*align)):
        raise SetupError('anchors failed: ' + name)


def widget(wbp, cls, name, parent, pos=None, size=None, var=False):
    w = L.ensure_widget(wbp, cls, name, parent if parent else 'None', var)
    if w is None:
        raise SetupError('ensure_widget failed: ' + name)
    if pos is not None:
        layout(wbp, name, pos, size)
    return w


def overlay(wbp, name, parent, pos, size, mask=None, intensity=1.0):
    """常時の走査線・ノイズ（CRTの強さに応じたMaterialへ自動で切り替わる）。"""
    img = widget(wbp, unreal.BoarCRTImage, name, parent, pos, size)
    img.set_editor_property('use_level_overlay_material', True)
    img.set_editor_property('intensity_scale', intensity)
    img.set_editor_property('pulse_parameter_name', 'Signal')
    if mask is not None:
        img.set_editor_property('mask_texture', mask)
    img.set_visibility(unreal.SlateVisibility.HIT_TEST_INVISIBLE)
    return img


def glow(wbp, name, parent, pos, size, material_path, with_screen=False, duration_scale=1.0, mask=None):
    """発光（Pulseの間だけ描画）。with_screen=Trueなら親のCRT Screenの信号演出に合わせて光る。"""
    img = widget(wbp, unreal.BoarCRTImage, name, parent, pos, size)
    img.set_editor_property('use_level_overlay_material', False)
    img.set_editor_property('pulse_parameter_name', 'Pulse')
    img.set_editor_property('collapse_when_idle', True)
    img.set_editor_property('pulse_with_screen_signal', with_screen)
    img.set_editor_property('glow_duration_scale', duration_scale)
    if mask is not None:
        # Materialの "Mask" を部品ごとに差し替える（同じ色のMIを複数の形で使い回すため）。
        img.set_editor_property('mask_texture', mask)
    set_brush(img, unreal.load_asset(material_path), size)
    img.set_visibility(unreal.SlateVisibility.COLLAPSED)
    return img


def text(wbp, name, value, size, color, face, justify=None, shadow=True, pos=None, box=None):
    """face: 'dela'（数字・見出し）、'ExtraBold' / 'Medium'（M PLUS 1p）。"""
    t = find(wbp, name)
    f = t.get_editor_property('font')
    f.set_editor_property('font_object', unreal.load_asset(DELA if face == 'dela' else MPLUS))
    f.set_editor_property('typeface_font_name', 'None' if face == 'dela' else face)
    f.set_editor_property('size', size)
    t.set_editor_property('font', f)
    if value is not None:
        t.set_text(value)
    t.set_color_and_opacity(unreal.SlateColor(unreal.LinearColor(*color)))
    if justify is not None:
        t.set_editor_property('justification', justify)
    t.set_shadow_offset(unreal.Vector2D(0, 2) if shadow else unreal.Vector2D(0, 0))
    t.set_shadow_color_and_opacity(unreal.LinearColor(0.0, 0.02, 0.06, 0.85 if shadow else 0.0))
    if pos is not None:
        layout(wbp, name, pos, box)
    return t


def screen(wbp, wrap_target, screen_name, show=None, delay=0.0, duration=1.0, distortion=1.0):
    """wrap_targetをCRT Screenで包みます。showを渡すと表示されたときにその信号演出を再生します。"""
    if not L.wrap_widget(wbp, wrap_target, unreal.BoarCRTScreen, screen_name, False):
        raise SetupError('wrap failed: ' + wrap_target)
    s = find(wbp, screen_name)
    s.set_visibility(unreal.SlateVisibility.SELF_HIT_TEST_INVISIBLE)
    s.set_editor_property('distortion_scale', distortion)
    s.set_editor_property('duration_scale', duration)
    s.set_editor_property('play_signal_on_show', show is not None)
    if show is not None:
        s.set_editor_property('show_signal', show)
        s.set_editor_property('show_signal_delay', delay)
    return s


def duplicate(src, dst):
    if not E.does_asset_exist(dst):
        if not E.duplicate_asset(src, dst):
            raise SetupError('duplicate failed: %s -> %s' % (src, dst))
    return unreal.load_asset(dst)


def compile_and_save(wbp):
    unreal.BlueprintEditorLibrary.compile_blueprint(wbp)
    if not E.save_loaded_asset(wbp, False):
        raise SetupError('save failed: ' + wbp.get_path_name())


def cdo(bp):
    return unreal.get_default_object(bp.generated_class())
