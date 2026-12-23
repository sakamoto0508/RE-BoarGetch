"""チュートリアル表示のUE側Assetを作成・設定します（headless commandlet、Editorを閉じて実行、再実行可）。

  bash Tools/Verification/run_ue_py.sh SourceArt/Tutorial/Scripts/ue_setup_tutorial.py

作るもの
  /Game/REBoarGetch/BP/WBP/Tutorial/WBP_Tutorial_CRT         A（操作ガイド）・B（研究所からのCRT通信）・C（Menu強調）の共通表示
  /Game/REBoarGetch/UI/Tutorial/Textures/T_Tutorial_*        枠・装飾・マウスの絵（make_tutorial_textures.js / make_mouse_icon.js のPNG）
  /Game/REBoarGetch/Levels/Tutorial/DA_TutorialCatalog              本番の定義一覧（空。Stage 1などの定義は後のPhaseで追加）
  /Game/REBoarGetch/Levels/Tutorial/Dev/DA_TutorialCatalog_DevCheck 開発時の表示確認用（Boar.Tutorial.Preview）。Cookしない
設定するもの
  BP_BoarPlayerController / BP_PC_Lobby の Tutorial.Catalog と TutorialPresenter.WidgetClass
Log: SourceArt/Tutorial/Logs/ue_setup_tutorial.json

配置は既存のPauseのCRT画面と同じく、Canvasの固定のレイアウト（1920x1080基準、DPI Scaleで拡縮）で、文は折り返して切らない。
"""
import os
import sys
import json
import traceback
import unreal

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))

WIDGET_DIR, WIDGET_NAME = '/Game/REBoarGetch/BP/WBP/Tutorial', 'WBP_Tutorial_CRT'
CATALOG_DIR, CATALOG_NAME = '/Game/REBoarGetch/Levels/Tutorial', 'DA_TutorialCatalog'
DEV_DIR, DEV_NAME = '/Game/REBoarGetch/Levels/Tutorial/Dev', 'DA_TutorialCatalog_DevCheck'
CONTROLLERS = ['/Game/REBoarGetch/BP/Player/BP_BoarPlayerController', '/Game/REBoarGetch/BP/Lobby/BP_PC_Lobby']
HUD = '/Game/REBoarGetch/BP/WBP/Gameplay/WBP_PlayerHUD_CRT'
DATA_PANEL = '/Game/REBoarGetch/UI/CRT/Textures/T_CRT_DataPanel'
DELA = '/Game/REBoarGetch/UI/Fonts/DelaGothicOne_Font'
MPLUS = '/Game/REBoarGetch/UI/Fonts/MPLUS1p_Font'
ACTIONS = '/Game/REBoarGetch/Input/Actions/'
TEX_DIR = '/Game/REBoarGetch/UI/Tutorial/Textures'

E = unreal.EditorAssetLibrary
TOOLS = unreal.AssetToolsHelpers.get_asset_tools()
L = unreal.BoarUIAuthoringLibrary
rep = {}


class SetupError(RuntimeError):
    pass


def srgb(hex_code, alpha=1.0):
    """#RRGGBB（デザイン資料のsRGB）をUMGのLinear色へ。"""
    def lin(c):
        c = c / 255.0
        return c / 12.92 if c <= 0.04045 else ((c + 0.055) / 1.055) ** 2.4
    h = hex_code.lstrip('#')
    return unreal.LinearColor(lin(int(h[0:2], 16)), lin(int(h[2:4], 16)), lin(int(h[4:6], 16)), alpha)


# 世界観・UIデザインの配色：背景・輪郭（シアン）・本文・確認/重要（アンバー）。
BG = '#0C2033'
CYAN = '#62DCE9'
BODY = '#EAF6FF'
AMBER = '#FFCC60'
# 閉じる操作など補助情報のアンバー（彩度・明るさを抑える）と、入力チップの地。
AMBER_DIM = '#CDB27A'
CHIP_BG = '#14324C'


def save(asset):
    if not E.save_loaded_asset(asset, False):
        raise SetupError('save failed: ' + asset.get_path_name())


def widget(wbp, cls, name, parent, var=False):
    w = L.ensure_widget(wbp, cls, name, parent if parent else 'None', var)
    if w is None:
        raise SetupError('ensure_widget failed: ' + name)
    return w


def canvas(wbp, name, anchor, align, pos, size=None):
    """Canvasの子の配置。sizeがNoneなら内容に合わせる（文の長さで切れない）。"""
    if not L.set_canvas_slot_anchors(wbp, name, unreal.Vector2D(*anchor[0]), unreal.Vector2D(*anchor[1]), unreal.Vector2D(*align)):
        raise SetupError('anchors failed: ' + name)
    if not L.set_canvas_slot_layout(wbp, name, unreal.Vector2D(*pos), unreal.Vector2D(*(size or (0, 0))), size is None):
        raise SetupError('layout failed: ' + name)


def border(w, color, padding):
    w.set_editor_property('brush_color', color)
    w.set_editor_property('padding', unreal.Margin(*padding))
    w.set_visibility(unreal.SlateVisibility.SELF_HIT_TEST_INVISIBLE)


def slot_pad(w, padding=(0, 0, 0, 0), h=None, v=None):
    s = w.get_editor_property('slot')
    if s is None:
        return
    if hasattr(s, 'set_padding'):
        s.set_padding(unreal.Margin(*padding))
    if h is not None and hasattr(s, 'set_horizontal_alignment'):
        s.set_horizontal_alignment(h)
    if v is not None and hasattr(s, 'set_vertical_alignment'):
        s.set_vertical_alignment(v)


def fill(w):
    s = w.get_editor_property('slot')
    if s is not None and hasattr(s, 'set_size'):
        size = unreal.SlateChildSize()
        size.set_editor_property('size_rule', unreal.SlateSizeRule.FILL)
        size.set_editor_property('value', 1.0)
        s.set_size(size)


def text(t, value, size, color, face, justify=unreal.TextJustify.LEFT, wrap=0):
    f = t.get_editor_property('font')
    f.set_editor_property('font_object', unreal.load_asset(DELA if face == 'dela' else MPLUS))
    f.set_editor_property('typeface_font_name', 'None' if face == 'dela' else face)
    f.set_editor_property('size', size)
    t.set_editor_property('font', f)
    t.set_text(value)
    t.set_color_and_opacity(unreal.SlateColor(color))
    t.set_editor_property('justification', justify)
    t.set_shadow_offset(unreal.Vector2D(0, 2))
    t.set_shadow_color_and_opacity(unreal.LinearColor(0.0, 0.01, 0.03, 0.85))
    # 長い文は折り返して全文を出す（省略・切り捨てをしない）。
    if wrap > 0:
        t.set_editor_property('wrap_text_at', float(wrap))
    t.set_visibility(unreal.SlateVisibility.HIT_TEST_INVISIBLE)
    return t


def overlay_scan(wbp, name, parent, intensity):
    """常時の走査線・軽いノイズ（CRTの強さの設定に合わせて切り替わる既存Material）。"""
    img = widget(wbp, unreal.BoarCRTImage, name, parent)
    img.set_editor_property('use_level_overlay_material', True)
    img.set_editor_property('intensity_scale', intensity)
    img.set_editor_property('pulse_parameter_name', 'Signal')
    img.set_editor_property('mask_texture', unreal.load_asset(DATA_PANEL))
    img.set_visibility(unreal.SlateVisibility.HIT_TEST_INVISIBLE)
    slot_pad(img, (0, 0, 0, 0), unreal.HorizontalAlignment.H_ALIGN_FILL, unreal.VerticalAlignment.V_ALIGN_FILL)
    return img


def wrap_screen(wbp, target, name, first_run):
    """表示開始・終了の短い乱れだけを出すCRT Screen（読む間は安定）。"""
    if first_run and not L.wrap_widget(wbp, target, unreal.BoarCRTScreen, name, False):
        raise SetupError('wrap failed: ' + target)
    s = L.find_blueprint_widget(wbp, name)
    s.set_visibility(unreal.SlateVisibility.SELF_HIT_TEST_INVISIBLE)
    s.set_editor_property('distortion_scale', 0.6)
    s.set_editor_property('duration_scale', 0.5)
    s.set_editor_property('play_signal_on_show', False)
    s.set_editor_property('feedback_tags', ['TutorialSignal'])
    s.set_editor_property('feedback_signal', unreal.BoarCRTSignal.TRANSITION)
    return s


def rounded(img, fill, outline=None, width=0.0, radii=(0, 0, 0, 0)):
    """Textureを使わない角丸（塗りと輪郭）。Cの強調枠に使う。"""
    b = img.get_editor_property('brush')
    b.set_editor_property('resource_object', None)
    b.set_editor_property('draw_as', unreal.SlateBrushDrawType.ROUNDED_BOX)
    b.set_editor_property('tint_color', unreal.SlateColor(fill))
    o = b.get_editor_property('outline_settings')
    o.set_editor_property('width', width)
    o.set_editor_property('color', unreal.SlateColor(outline or unreal.LinearColor(0, 0, 0, 0)))
    o.set_editor_property('rounding_type', unreal.SlateBrushRoundingType.FIXED_RADIUS)
    o.set_editor_property('corner_radii', unreal.Vector4(*radii))
    b.set_editor_property('outline_settings', o)
    img.set_editor_property('brush', b)
    img.set_color_and_opacity(unreal.LinearColor(1, 1, 1, 1))
    img.set_visibility(unreal.SlateVisibility.HIT_TEST_INVISIBLE)


def vec2(x, y):
    v = unreal.DeprecateSlateVector2D()
    v.set_editor_property('x', float(x))
    v.set_editor_property('y', float(y))
    return v


def picture(wbp, name, parent, tex, color, size=None, box_margin=None, var=False):
    """Texture（白＋透明度）を色付きで置く。box_marginを渡すと9-sliceで伸ばす（角の形を保つ）。texがNoneなら単色。"""
    img = widget(wbp, unreal.Image, name, parent, var)
    b = img.get_editor_property('brush')
    t = unreal.load_asset(TEX_DIR + '/' + tex) if tex else None
    if tex and t is None:
        raise SetupError('texture missing: ' + tex)
    b.set_editor_property('resource_object', t)
    if box_margin is not None:
        b.set_editor_property('draw_as', unreal.SlateBrushDrawType.BOX)
        b.set_editor_property('margin', unreal.Margin(box_margin, box_margin, box_margin, box_margin))
    else:
        b.set_editor_property('draw_as', unreal.SlateBrushDrawType.IMAGE)
    if t is not None:
        b.set_editor_property('image_size', vec2(t.blueprint_get_size_x(), t.blueprint_get_size_y()))
    if size is not None:
        b.set_editor_property('image_size', vec2(*size))
    b.set_editor_property('tint_color', unreal.SlateColor(unreal.LinearColor(1, 1, 1, 1)))
    img.set_editor_property('brush', b)
    if box_margin is not None:
        # 9-sliceの絵は角の大きさのためにImage Sizeを持つが、枠の大きさは内容で決める（絵の大きさで最小の高さを作らない）。
        img.set_desired_size_override(unreal.Vector2D(1, 1))
    img.set_color_and_opacity(color)
    img.set_visibility(unreal.SlateVisibility.HIT_TEST_INVISIBLE)
    return img


FILL, FILL_V = unreal.HorizontalAlignment.H_ALIGN_FILL, unreal.VerticalAlignment.V_ALIGN_FILL
LEFT, RIGHT, HCENTER = unreal.HorizontalAlignment.H_ALIGN_LEFT, unreal.HorizontalAlignment.H_ALIGN_RIGHT, unreal.HorizontalAlignment.H_ALIGN_CENTER
TOP, BOTTOM, VCENTER = unreal.VerticalAlignment.V_ALIGN_TOP, unreal.VerticalAlignment.V_ALIGN_BOTTOM, unreal.VerticalAlignment.V_ALIGN_CENTER
INSET, CUT = 10, 14  # make_tutorial_textures.js の枠の内側への余白と、角の切り落とし（px）


def frame_panel(wbp, prefix, root, padding, line=CYAN, accent=AMBER, fill_alpha=0.9, scan=0.55):
    """A・B・Cの吹き出しで共通の枠。表示側（C++）が名前で部品を探して出現・終了の演出を付ける。
      <prefix>Body      開閉する本体（背景・走査線・輪郭・アクセント・流れる光・成功の発光・内容）
      <prefix>ScanLine  出現・終了の細いライン（本体の外。本体が潰れても残る）
    返り値は内容を入れるBorder（<prefix>Content）の中身を置く名前。"""
    body = widget(wbp, unreal.Overlay, prefix + 'Body', root)
    body.set_visibility(unreal.SlateVisibility.SELF_HIT_TEST_INVISIBLE)
    slot_pad(body, (0, 0, 0, 0), FILL, FILL_V)
    for name, tex, color in ((prefix + 'Fill', 'T_Tutorial_FrameFill', srgb(BG, fill_alpha)),):
        slot_pad(picture(wbp, name, prefix + 'Body', tex, color, box_margin=0.25), (0, 0, 0, 0), FILL, FILL_V)
    if scan > 0:
        img = overlay_scan(wbp, prefix + 'CRTOverlay', prefix + 'Body', scan)
        slot_pad(img, (INSET + 2, INSET + 2, INSET + 2, INSET + 2), FILL, FILL_V)
    slot_pad(picture(wbp, prefix + 'Line', prefix + 'Body', 'T_Tutorial_FrameLine', srgb(line), box_margin=0.25), (0, 0, 0, 0), FILL, FILL_V)
    slot_pad(picture(wbp, prefix + 'Accent', prefix + 'Body', 'T_Tutorial_FrameAccent', srgb(accent), box_margin=0.25), (0, 0, 0, 0), FILL, FILL_V)
    # 通信端末らしい短い装飾ライン：上辺に強いシアン、下辺にアンバー（四辺を均一に光らせない）。
    slot_pad(picture(wbp, prefix + 'TopMark', prefix + 'Body', None, srgb(line), size=(54, 3)), (INSET + CUT + 16, INSET - 1, 0, 0), LEFT, TOP)
    slot_pad(picture(wbp, prefix + 'BottomMark', prefix + 'Body', None, srgb(accent, 0.9), size=(34, 3)), (0, 0, INSET + CUT + 14, INSET - 1), RIGHT, BOTTOM)
    glint = picture(wbp, prefix + 'Glint', prefix + 'Body', 'T_Tutorial_Glint', srgb('#D8FBFF', 0.95), size=(120, 14))
    glint.set_visibility(unreal.SlateVisibility.COLLAPSED)
    slot_pad(glint, (0, INSET - 6, 0, 0), LEFT, TOP)
    flash = picture(wbp, prefix + 'Flash', prefix + 'Body', 'T_Tutorial_FrameLine', srgb('#FFE7A8'), box_margin=0.25)
    flash.set_visibility(unreal.SlateVisibility.COLLAPSED)
    slot_pad(flash, (-4, -4, -4, -4), FILL, FILL_V)
    content = widget(wbp, unreal.Border, prefix + 'Content', prefix + 'Body')
    border(content, unreal.LinearColor(0, 0, 0, 0), tuple(INSET + p for p in padding))
    slot_pad(content, (0, 0, 0, 0), FILL, FILL_V)
    sl = picture(wbp, prefix + 'ScanLine', root, 'T_Tutorial_ScanLine', srgb(line), size=(128, 8))
    sl.set_visibility(unreal.SlateVisibility.COLLAPSED)
    slot_pad(sl, (INSET, 0, INSET, 0), FILL, VCENTER)
    return prefix + 'Content'


def chip(wbp, name, parent, key_name, key_text, key_size, pad=(12, 3, 12, 3), back=CHIP_BG, line=AMBER, key_color=AMBER, corner=48):
    """入力表記のチップ（角を切り落とした小さな枠）。cornerは絵の大きさ（小さいほど角と線が細かい）。"""
    ov = widget(wbp, unreal.Overlay, name, parent, True)
    ov.set_visibility(unreal.SlateVisibility.SELF_HIT_TEST_INVISIBLE)
    slot_pad(picture(wbp, name + 'Fill', name, 'T_Tutorial_ChipFill', srgb(back, 0.95), size=(corner, corner), box_margin=0.3334), (0, 0, 0, 0), FILL, FILL_V)
    slot_pad(picture(wbp, name + 'Line', name, 'T_Tutorial_ChipLine', srgb(line), size=(corner, corner), box_margin=0.3334), (0, 0, 0, 0), FILL, FILL_V)
    p = widget(wbp, unreal.Border, name + 'Pad', name)
    border(p, unreal.LinearColor(0, 0, 0, 0), pad)
    p.set_editor_property('horizontal_alignment', HCENTER)
    p.set_editor_property('vertical_alignment', VCENTER)
    slot_pad(p, (0, 0, 0, 0), FILL, FILL_V)
    if key_name:
        text(widget(wbp, unreal.TextBlock, key_name, name + 'Pad', True), key_text, key_size, srgb(key_color), 'dela',
             unreal.TextJustify.CENTER)
    return ov


def confirm_row(wbp, prefix, parent, key_size, text_size):
    """閉じる操作（停止型だけ）：小さいチップに入力（○ または 左ボタンを塗ったマウスの絵）＋「閉じる／クリックで閉じる」。
    本文より小さく、彩度と発光を抑えた補助情報として右下に置く。"""
    row = widget(wbp, unreal.HorizontalBox, prefix + 'ConfirmRow', parent, True)
    row.set_visibility(unreal.SlateVisibility.SELF_HIT_TEST_INVISIBLE)
    c = chip(wbp, prefix + 'ConfirmChip', prefix + 'ConfirmRow', None, None, key_size, (6, 2, 6, 2), line=AMBER_DIM, corner=30)
    slot_pad(c, (0, 0, 0, 0), None, VCENTER)
    box = widget(wbp, unreal.Overlay, prefix + 'ConfirmChipBox', prefix + 'ConfirmChipPad')
    box.set_visibility(unreal.SlateVisibility.SELF_HIT_TEST_INVISIBLE)
    key = text(widget(wbp, unreal.TextBlock, prefix + 'ConfirmKeyText', prefix + 'ConfirmChipBox', True), '○', key_size,
               srgb(AMBER_DIM), 'dela', unreal.TextJustify.CENTER)
    slot_pad(key, (0, 0, 0, 0), HCENTER, VCENTER)
    icon = picture(wbp, prefix + 'ConfirmMouseIcon', prefix + 'ConfirmChipBox', 'T_Tutorial_MouseLeft', srgb(AMBER_DIM),
                   size=(key_size * 0.85, key_size * 1.25), var=True)
    icon.set_visibility(unreal.SlateVisibility.COLLAPSED)
    slot_pad(icon, (0, 1, 0, 1), HCENTER, VCENTER)
    label = text(widget(wbp, unreal.TextBlock, prefix + 'ConfirmText', prefix + 'ConfirmRow', True), '閉じる', text_size,
                 srgb(AMBER_DIM), 'Bold')
    label.set_shadow_offset(unreal.Vector2D(0, 1))
    slot_pad(label, (8, 0, 0, 0), None, VCENTER)
    return row


LEGACY_ROOTS = ('GuideScreen', 'GuidePanel', 'CommunicationScreen', 'CommunicationPanel', 'FocusPanel')


def reset_legacy_layout(wbp):
    """以前の矩形パネルの構成（Border・Buttonの積み重ね）を外す。新しい構成（GuideBodyがある）なら何もしない。"""
    if L.find_blueprint_widget(wbp, 'GuideBody') is not None:
        return False
    for name in LEGACY_ROOTS:
        if L.find_blueprint_widget(wbp, name) is not None:
            L.remove_widget(wbp, name)
    return True


def import_textures():
    """make_tutorial_textures.js / make_mouse_icon.js のPNGをUI用のTextureとしてImportする（ミップなし・非圧縮）。"""
    names = [f[:-4] for f in sorted(os.listdir(os.path.join(ROOT, 'Textures'))) if f.startswith('T_Tutorial_') and f.endswith('.png')]
    if 'T_Tutorial_FrameLine' not in names or 'T_Tutorial_MouseLeft' not in names:
        raise SetupError('run make_tutorial_textures.js and make_mouse_icon.js first')
    tasks = []
    for n in names:
        t = unreal.AssetImportTask()
        t.set_editor_property('filename', os.path.join(ROOT, 'Textures', n + '.png'))
        t.set_editor_property('destination_path', TEX_DIR)
        t.set_editor_property('replace_existing', True)
        t.set_editor_property('automated', True)
        t.set_editor_property('save', False)
        tasks.append(t)
    TOOLS.import_asset_tasks(tasks)
    for n in names:
        tex = unreal.load_asset(TEX_DIR + '/' + n)
        if tex is None:
            raise SetupError('texture import failed: ' + n)
        tex.set_editor_property('compression_settings', unreal.TextureCompressionSettings.TC_EDITOR_ICON)
        tex.set_editor_property('lod_group', unreal.TextureGroup.TEXTUREGROUP_UI)
        tex.set_editor_property('mip_gen_settings', unreal.TextureMipGenSettings.TMGS_NO_MIPMAPS)
        tex.set_editor_property('never_stream', True)
        tex.set_editor_property('srgb', True)
        save(tex)
    rep['textures'] = names


def build_widget():
    path = WIDGET_DIR + '/' + WIDGET_NAME
    if not E.does_asset_exist(path):
        factory = unreal.WidgetBlueprintFactory()
        factory.set_editor_property('parent_class', unreal.BoarTutorialWidget)
        TOOLS.create_asset(WIDGET_NAME, WIDGET_DIR, unreal.WidgetBlueprint, factory)
    wbp = unreal.load_asset(path)
    if wbp is None:
        raise SetupError('widget create failed')

    widget(wbp, unreal.CanvasPanel, 'Root', None)
    rep['reset_legacy_layout'] = reset_legacy_layout(wbp)
    guide_new = L.find_blueprint_widget(wbp, 'GuideScreen') is None
    comm_new = L.find_blueprint_widget(wbp, 'CommunicationScreen') is None

    # 停止型の背景の暗転（読む間は止まっていることを伝える。HUDは透けて見える濃さ）。非停止型は暗くしない。
    dim = widget(wbp, unreal.Image, 'Dimmer', 'Root', True)
    canvas(wbp, 'Dimmer', ((0, 0), (1, 1)), (0, 0), (0, 0), (0, 0))
    dim.set_color_and_opacity(unreal.LinearColor(0.0, 0.004, 0.012, 0.38))
    dim.set_visibility(unreal.SlateVisibility.COLLAPSED)

    # ---- A：横長でコンパクトな操作ガイド（画面下中央。四隅のHP・捕獲数・ガジェットと中央のプレイヤーに掛からない） ----
    #   [入力チップ] │ 操作説明           上に小さな識別ラベル、必要な場合だけ右下に小さい閉じる操作
    gp = widget(wbp, unreal.Overlay, 'GuidePanel', 'Root', True)
    gp.set_visibility(unreal.SlateVisibility.SELF_HIT_TEST_INVISIBLE)
    if guide_new:
        canvas(wbp, 'GuidePanel', ((0.5, 1.0), (0.5, 1.0)), (0.5, 1.0), (0, -176))
    gc = frame_panel(wbp, 'Guide', 'GuidePanel', (20, 9, 22, 10), scan=0.45)
    gbox = widget(wbp, unreal.VerticalBox, 'GuideBox', gc)
    gbox.set_visibility(unreal.SlateVisibility.SELF_HIT_TEST_INVISIBLE)
    tag = widget(wbp, unreal.HorizontalBox, 'GuideTagRow', 'GuideBox')
    tag.set_visibility(unreal.SlateVisibility.SELF_HIT_TEST_INVISIBLE)
    slot_pad(tag, (0, 0, 0, 5))
    slot_pad(picture(wbp, 'GuideTagMark', 'GuideTagRow', None, srgb(CYAN), size=(6, 6)), (0, 0, 6, 0), None, VCENTER)
    t = text(widget(wbp, unreal.TextBlock, 'GuideTagText', 'GuideTagRow'), 'CONTROL', 11, srgb(CYAN, 0.9), 'dela')
    slot_pad(t, (0, 0, 8, 0), None, VCENTER)
    slot_pad(picture(wbp, 'GuideTagLine', 'GuideTagRow', None, srgb(CYAN, 0.45), size=(36, 2)), (0, 0, 0, 0), None, VCENTER)
    main = widget(wbp, unreal.HorizontalBox, 'GuideMainRow', 'GuideBox')
    main.set_visibility(unreal.SlateVisibility.SELF_HIT_TEST_INVISIBLE)
    c = chip(wbp, 'GuideInputChip', 'GuideMainRow', 'GuideKeyText', 'R1 + □', 22, (14, 3, 14, 3))
    slot_pad(c, (0, 0, 0, 0), None, VCENTER)
    div = picture(wbp, 'GuideDivider', 'GuideMainRow', None, srgb(CYAN, 0.6), size=(2, 30), var=True)
    slot_pad(div, (16, 0, 16, 0), None, VCENTER)
    gm = text(widget(wbp, unreal.TextBlock, 'GuideMessageText', 'GuideMainRow', True), 'ガジェットを使う', 22, srgb(BODY),
              'ExtraBold', unreal.TextJustify.LEFT, 520)
    slot_pad(gm, (0, 0, 4, 0), None, VCENTER)
    gr = confirm_row(wbp, 'Guide', 'GuideBox', 13, 13)
    slot_pad(gr, (0, 6, 0, 0), RIGHT)
    wrap_screen(wbp, 'GuidePanel', 'GuideScreen', guide_new)

    # ---- B：研究所からのCRT通信（画面下部中央）。Header（見出し・通信状態・装飾）/ Body（本文）/ Footer（閉じる操作） ----
    cp = widget(wbp, unreal.Overlay, 'CommunicationPanel', 'Root', True)
    cp.set_visibility(unreal.SlateVisibility.SELF_HIT_TEST_INVISIBLE)
    if comm_new:
        canvas(wbp, 'CommunicationPanel', ((0.5, 1.0), (0.5, 1.0)), (0.5, 1.0), (0, -164))
    cc = frame_panel(wbp, 'Comm', 'CommunicationPanel', (26, 13, 28, 14), fill_alpha=0.92, scan=0.6)
    cbox = widget(wbp, unreal.VerticalBox, 'CommBox', cc)
    cbox.set_visibility(unreal.SlateVisibility.SELF_HIT_TEST_INVISIBLE)
    head = widget(wbp, unreal.HorizontalBox, 'CommHeaderRow', 'CommBox')
    head.set_visibility(unreal.SlateVisibility.SELF_HIT_TEST_INVISIBLE)
    slot_pad(picture(wbp, 'CommSignalIcon', 'CommHeaderRow', 'T_Tutorial_Signal', srgb(CYAN), size=(22, 22)), (0, 0, 8, 0), None, VCENTER)
    ht = text(widget(wbp, unreal.TextBlock, 'CommunicationHeaderText', 'CommHeaderRow', True), 'LAB SUPPORT', 16, srgb(CYAN), 'dela')
    slot_pad(ht, (0, 0, 0, 0), None, VCENTER)
    slot_pad(picture(wbp, 'CommHeaderLine', 'CommHeaderRow', None, srgb(CYAN, 0.85), size=(44, 2)), (12, 0, 12, 0), None, VCENTER)
    wave = widget(wbp, unreal.HorizontalBox, 'CommWave', 'CommHeaderRow')
    wave.set_visibility(unreal.SlateVisibility.HIT_TEST_INVISIBLE)
    slot_pad(wave, (0, 0, 0, 0), None, VCENTER)
    for i, h in enumerate((8, 14, 10, 16, 9, 12)):
        bar = picture(wbp, 'CommWaveBar%d' % i, 'CommWave', None, srgb(AMBER, 0.9), size=(3, h))
        slot_pad(bar, (0 if i == 0 else 2, 0, 0, 0), None, BOTTOM)
    sp = widget(wbp, unreal.Spacer, 'CommHeaderSpacer', 'CommHeaderRow')
    fill(sp)
    st = text(widget(wbp, unreal.TextBlock, 'CommStatusText', 'CommHeaderRow'), 'LINK', 11, srgb(CYAN, 0.75), 'dela')
    slot_pad(st, (12, 0, 6, 0), None, VCENTER)
    slot_pad(picture(wbp, 'CommStatusDot', 'CommHeaderRow', None, srgb(CYAN), size=(6, 6)), (0, 0, 12, 0), None, VCENTER)
    slot_pad(picture(wbp, 'CommHatch', 'CommHeaderRow', 'T_Tutorial_Hatch', srgb(CYAN, 0.4), size=(52, 10)), (0, 0, 0, 0), None, VCENTER)
    rule = picture(wbp, 'CommHeaderRule', 'CommBox', None, srgb(CYAN, 0.28), size=(4, 1))
    slot_pad(rule, (0, 8, 0, 11), FILL)
    brow = widget(wbp, unreal.HorizontalBox, 'CommBodyRow', 'CommBox')
    brow.set_visibility(unreal.SlateVisibility.SELF_HIT_TEST_INVISIBLE)
    ic = chip(wbp, 'CommunicationInputChip', 'CommBodyRow', 'CommunicationKeyText', '○', 18, (10, 2, 10, 2), corner=40)
    slot_pad(ic, (0, 3, 14, 0), None, TOP)
    msg = text(widget(wbp, unreal.TextBlock, 'CommunicationMessageText', 'CommBodyRow', True),
               'こちら研究所。通信テスト中です。', 24, srgb(BODY), 'Medium', unreal.TextJustify.LEFT, 860)
    msg.set_editor_property('line_height_percentage', 1.08)
    slot_pad(msg, (0, 0, 0, 0), None, TOP)
    foot = widget(wbp, unreal.HorizontalBox, 'CommunicationFooterRow', 'CommBox', True)
    foot.set_visibility(unreal.SlateVisibility.SELF_HIT_TEST_INVISIBLE)
    slot_pad(foot, (0, 10, 0, 0))
    fsp = widget(wbp, unreal.Spacer, 'CommFooterSpacer', 'CommunicationFooterRow')
    fill(fsp)
    cr = confirm_row(wbp, 'Communication', 'CommunicationFooterRow', 14, 14)
    slot_pad(cr, (0, 0, 0, 0), None, VCENTER)
    wrap_screen(wbp, 'CommunicationPanel', 'CommunicationScreen', comm_new)

    # ---- C：Menu強調（全画面のCanvas。枠・広がる光・マーカー・接続ライン・吹き出しは表示側が対象の位置へ毎フレーム合わせる） ----
    fp = widget(wbp, unreal.CanvasPanel, 'FocusPanel', 'Root', True)
    canvas(wbp, 'FocusPanel', ((0, 0), (1, 1)), (0, 0), (0, 0), (0, 0))
    fp.set_visibility(unreal.SlateVisibility.SELF_HIT_TEST_INVISIBLE)
    rip = widget(wbp, unreal.Image, 'FocusRipple', 'FocusPanel', True)
    rounded(rip, unreal.LinearColor(0, 0, 0, 0), srgb(AMBER, 0.9), 3.0, (10, 10, 10, 10))
    rip.set_visibility(unreal.SlateVisibility.COLLAPSED)
    ff = widget(wbp, unreal.Overlay, 'FocusFrame', 'FocusPanel', True)
    ff.set_visibility(unreal.SlateVisibility.HIT_TEST_INVISIBLE)
    # 外側の淡い光・内側の細い発光枠・四隅のL字（中は塗らず、強調する項目をそのまま見せる）。
    for name, alpha, width, pad in (('FocusGlowRing', 0.35, 9.0, -6), ('FocusRing', 1.0, 2.5, 0)):
        ring = widget(wbp, unreal.Image, name, 'FocusFrame')
        rounded(ring, unreal.LinearColor(0, 0, 0, 0), srgb(AMBER, alpha), width, (8, 8, 8, 8))
        slot_pad(ring, (pad, pad, pad, pad), FILL, FILL_V)
    corners = picture(wbp, 'FocusCorners', 'FocusFrame', 'T_Tutorial_FocusCorners', srgb('#FFE3A0'), box_margin=0.375, size=(48, 48))
    slot_pad(corners, (-5, -5, -5, -5), FILL, FILL_V)
    link = picture(wbp, 'FocusLink', 'FocusPanel', None, srgb(AMBER, 0.85), var=True)
    link.set_visibility(unreal.SlateVisibility.COLLAPSED)
    marker = picture(wbp, 'FocusMarker', 'FocusPanel', 'T_Tutorial_Marker', srgb(AMBER), size=(16, 16), var=True)
    marker.set_visibility(unreal.SlateVisibility.COLLAPSED)
    fc = widget(wbp, unreal.Overlay, 'FocusCallout', 'FocusPanel', True)
    fc.set_visibility(unreal.SlateVisibility.SELF_HIT_TEST_INVISIBLE)
    # 下の余白はM PLUSの字面の下の空きで足りるため詰める（上下の見た目の余白を揃える）。
    co = frame_panel(wbp, 'Callout', 'FocusCallout', (18, 9, 20, -4), line=AMBER, accent=CYAN, fill_alpha=0.94, scan=0.0)
    text(widget(wbp, unreal.TextBlock, 'FocusMessageText', co, True), 'ここから装備を変更できます。', 20, srgb(BODY),
         'ExtraBold', unreal.TextJustify.LEFT, 440)

    unreal.BlueprintEditorLibrary.compile_blueprint(wbp)
    save(wbp)
    rep['widget'] = L.describe_widget_blueprint(wbp)
    cls = unreal.load_class(None, path + '.' + WIDGET_NAME + '_C')
    if cls is None:
        raise SetupError('widget class not found')
    return cls


def definition(tid, presentation, message, completion=unreal.BoarTutorialCompletion.CONFIRM, pauses=False, action=None,
               priority=0, duration=0.0, focus=None):
    d = unreal.BoarTutorialDefinition()
    d.set_editor_property('tutorial_id', tid)
    d.set_editor_property('presentation', presentation)
    d.set_editor_property('message', message)
    d.set_editor_property('completion', completion)
    d.set_editor_property('pauses_gameplay', pauses)
    d.set_editor_property('priority', priority)
    d.set_editor_property('display_duration', duration)
    d.set_editor_property('scope', unreal.BoarTutorialScope.ANYWHERE)
    if action:
        d.set_editor_property('input_action', unreal.load_asset(ACTIONS + action))
    if focus:
        d.set_editor_property('focus_target_id', focus)
    return d


def ensure_catalog(folder, name):
    path = folder + '/' + name
    if E.does_asset_exist(path):
        return unreal.load_asset(path)
    factory = unreal.DataAssetFactory()
    factory.set_editor_property('data_asset_class', unreal.BoarTutorialCatalog)
    asset = TOOLS.create_asset(name, folder, unreal.BoarTutorialCatalog, factory)
    if asset is None:
        raise SetupError('catalog create failed: ' + path)
    return asset


def build_catalogs():
    # 本番の一覧は空で作る（定義が無い間は何も表示しない。後のPhaseで行を追加する）。既存の行は消さない。
    main = ensure_catalog(CATALOG_DIR, CATALOG_NAME)
    save(main)

    P, C = unreal.BoarTutorialPresentation, unreal.BoarTutorialCompletion
    dev = ensure_catalog(DEV_DIR, DEV_NAME)
    dev.set_editor_property('definitions', [
        definition('Tutorial.Dev.ControlGuide', P.CONTROL_GUIDE, 'ガジェットを使う', pauses=True, action='IA_Gadget', priority=5),
        definition('Tutorial.Dev.CommunicationPaused', P.COMMUNICATION,
                   'こちら研究所。イノシシを捕まえるには、ケージの近くまで誘導しよう。', pauses=True, action='IA_FacilityInteract'),
        # 非停止型は閉じる入力を持たない：本文の長さから決めた時間（DisplayDuration 0）で閉じる。
        definition('Tutorial.Dev.CommunicationContinue', P.COMMUNICATION,
                   '移動しながらでも読めるよう、この通信ではゲームを止めていません。', completion=C.TIMED, action='IA_Jump'),
        # 非停止型の実践：実際のガジェット使用の成功通知（確認ではBoar.Tutorial.Practice）で閉じる。
        definition('Tutorial.Dev.GuidePractice', P.CONTROL_GUIDE, 'ガジェットを使ってみよう', completion=C.PRACTICE,
                   action='IA_Gadget', priority=5),
        definition('Tutorial.Dev.TimedPaused', P.COMMUNICATION, '研究所へようこそ。この通信は数秒で自動的に閉じます。',
                   completion=C.TIMED, pauses=True, priority=10, duration=3.0),
        definition('Tutorial.Dev.MenuFocus', P.MENU_FOCUS, 'ここから装備を変更できます。', completion=C.PRACTICE,
                   focus='Pause.Loadout'),
        definition('Tutorial.Dev.LongText', P.COMMUNICATION,
                   'こちら研究所。長い説明文の折り返しを確認しています。文字の大きさや解像度が変わっても、'
                   '文の途中で切れたり省略されたりせずに、最後まで読めることを確かめてください。'
                   '確認が終わったら閉じる操作で通信を終了できます。', pauses=True, action='IA_Gadget'),
    ])
    save(dev)
    rep['catalogs'] = {'main_definitions': len(main.get_editor_property('definitions')),
                       'dev_definitions': len(dev.get_editor_property('definitions'))}
    return main


def wire_controllers(widget_class, catalog):
    out = {}
    for path in CONTROLLERS:
        bp = unreal.load_asset(path)
        if bp is None:
            raise SetupError('controller not found: ' + path)
        cdo = unreal.get_default_object(bp.generated_class())
        tutorial = cdo.get_component_by_class(unreal.BoarTutorialComponent)
        presenter = cdo.get_component_by_class(unreal.BoarTutorialPresenterComponent)
        if tutorial is None or presenter is None:
            raise SetupError('tutorial components missing (rebuild C++ first): ' + path)
        tutorial.set_editor_property('catalog', catalog)
        presenter.set_editor_property('widget_class', widget_class)
        unreal.BlueprintEditorLibrary.compile_blueprint(bp)
        save(bp)
        out[path] = {'catalog': str(tutorial.get_editor_property('catalog')),
                     'widget_class': str(presenter.get_editor_property('widget_class'))}
    rep['controllers'] = out


def validate(paths):
    sub = unreal.get_editor_subsystem(unreal.EditorValidatorSubsystem)
    out = {}
    for p in paths:
        settings = unreal.ValidateAssetsSettings()
        settings.set_editor_property('show_if_no_failures', True)
        ret = sub.validate_assets_with_settings([E.find_asset_data(p)], settings)
        results = ret[1] if isinstance(ret, tuple) else ret
        out[p] = {k: results.get_editor_property(k) for k in ('num_checked', 'num_valid', 'num_invalid', 'num_warnings', 'num_skipped')}
    rep['validation'] = out


def main():
    hud = unreal.load_asset(HUD)
    if hud is not None:
        rep['hud_layout'] = L.describe_widget_blueprint(hud)
    import_textures()
    widget_class = build_widget()
    catalog = build_catalogs()
    wire_controllers(widget_class, catalog)
    validate([WIDGET_DIR + '/' + WIDGET_NAME, CATALOG_DIR + '/' + CATALOG_NAME, DEV_DIR + '/' + DEV_NAME] + CONTROLLERS)


try:
    main()
    rep['ok'] = True
except Exception:
    rep['ok'] = False
    rep['error'] = traceback.format_exc()
finally:
    os.makedirs(os.path.join(ROOT, 'Logs'), exist_ok=True)
    with open(os.path.join(ROOT, 'Logs', 'ue_setup_tutorial.json'), 'w', encoding='utf-8') as f:
        json.dump(rep, f, ensure_ascii=False, indent=1)
    unreal.log_warning('COMPLETE ue_setup_tutorial ok=%s' % rep.get('ok'))
