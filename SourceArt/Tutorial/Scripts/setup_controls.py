"""操作一覧（研究所の操作マニュアル）とTutorial ON/OFFのWidgetを作り、設定画面・タイトルのオプション・Controllerへ接続する。

    node SourceArt/Tutorial/Scripts/make_tutorial_textures.js
    sh Tools/Verification/run_ue_py.sh "$PWD/SourceArt/Tutorial/Scripts/setup_controls.py"

- WBP_ControlsRow    : 操作一覧の1行（操作名・補足・入力表記のチップ）。親はUserWidget。C++が名前で部品を探す。
- WBP_Controls_CRT   : 操作一覧の画面（親は UBoarControlsWidget）。掲載する操作（Actionの参照だけ）をClass Defaultsへ書く。
- WBP_Settings_CRT   : Pauseの設定に「チュートリアル ON/OFF」「操作一覧」の行を足す（音量・戻るの動作は変えない）。
- WBP_TitleOptions   : タイトル右上の小型パネルに同じ2行を足す（BGM・SE・チュートリアル・操作一覧・セーブリセットの順）。
- BP_BoarPlayerController（子のBP_PC_Lobbyも引き継ぐ）/ BP_PC_Title : ControlsWidgetClass を設定する。

ue_setup_tutorial.py（Tutorialの枠のTexture）と setup_title_options.py・setup_crt_settings.py の後に実行する。何度実行しても同じ結果になる。
キーの割り当てはここに書かない（Enhanced InputのMapping Contextが正本で、C++がUBoarInputDisplayLibraryで求める）。
"""
import json
import os
import traceback

import unreal

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))

MENU_DIR = '/Game/REBoarGetch/BP/WBP/Menu'
ROW_NAME, CONTROLS_NAME = 'WBP_ControlsRow', 'WBP_Controls_CRT'
SETTINGS = MENU_DIR + '/WBP_Settings_CRT'
TITLE_OPTIONS = '/Game/REBoarGetch/BP/WBP/Title/WBP_TitleOptions'
LIST_FRAME = '/Game/REBoarGetch/BP/WBP/Common/WBP_CRTListFrame'
GAMEPLAY_PC = '/Game/REBoarGetch/BP/Player/BP_BoarPlayerController'
CONTROLLERS = [GAMEPLAY_PC]  # BP_PC_LobbyはBP_BoarPlayerControllerの子で、値を引き継ぐ
TITLE_PC = '/Game/REBoarGetch/BP/Title/BP_PC_Title'
TEX_DIR = '/Game/REBoarGetch/UI/Tutorial/Textures'
CRT_TEX = '/Game/REBoarGetch/UI/CRT/Textures'
DATA_PANEL = CRT_TEX + '/T_CRT_DataPanel'
DELA = '/Game/REBoarGetch/UI/Fonts/DelaGothicOne_Font'
MPLUS = '/Game/REBoarGetch/UI/Fonts/MPLUS1p_Font'
ACTIONS = '/Game/REBoarGetch/Input/Actions/'

E = unreal.EditorAssetLibrary
TOOLS = unreal.AssetToolsHelpers.get_asset_tools()
L = unreal.BoarUIAuthoringLibrary
V = unreal.SlateVisibility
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


# ---- 色（世界観・UIデザインの配色。Phase 3のTutorial UIと同じ）
BG = '#0C2033'
CYAN = '#62DCE9'
BODY = '#EAF6FF'
AMBER = '#FFCC60'
CHIP_BG = '#14324C'
MUTED = '#8FB8C9'      # 補足・閲覧専用の注記（本文より弱く）
ROW_BAND = '#123049'   # 行の帯（発光させず、行の区切りだけを示す）

# ---- 操作一覧の配置（1920×1080基準。720pはDPI Scalingで縮む）
PANEL = (1260, 900)
COLUMN_GAP = 56
KEY_WRAP = 280  # 入力表記の折り返し幅。操作名・補足はチップの残りの幅で自動で折り返す

# ---- 掲載する操作（表示順）。キーはここに書かず、Actionの参照だけを持つ。
#   (カテゴリ, 操作名, 補足, [Action], 押しながら使うAction)
ENTRIES = [
    ('MOVEMENT', '移動', '', ['IA_Move'], None),
    ('MOVEMENT', 'カメラ', '', ['IA_Look'], None),
    ('MOVEMENT', 'ジャンプ／二段ジャンプ', '空中でもう一度押すと二段ジャンプ', ['IA_Jump'], None),
    ('MOVEMENT', 'ダッシュ', '押している間', ['/Game/ThirdParty/Variant_Platforming/Input/Actions/IA_Dash'], None),
    ('GADGET', 'ガジェットギアを使う', '装備中のガジェットギア', ['IA_Gadget'], None),
    ('GADGET', '装備スロットの切り替え', '押しながらスロット1〜4を選ぶ',
     ['GamePad/IA_North', 'GamePad/IA_West', 'GamePad/IA_East', 'GamePad/IA_South'], 'IA_GadgetModifier'),
    ('SYSTEM', 'ポーズ', '', ['IA_Pause'], None),
    ('SYSTEM', 'インタラクト', 'ロビー・研究所などの施設内のみ', ['IA_FacilityInteract'], None),
]
CATEGORIES = [  # (カテゴリ, 見出し, 小見出し, リストのWidget名)
    ('MOVEMENT', 'MOVEMENT', '移動', 'MovementList'),
    ('GADGET', 'GADGET', 'ガジェットギア', 'GadgetList'),
    ('SYSTEM', 'SYSTEM', 'システム', 'SystemList'),
]

# ---- Tutorial ON/OFFの補足文（仕様の初期案）
TUTORIAL_NOTE = '操作やゲーム進行に関する案内を表示します。'

FILL, FILL_V = unreal.HorizontalAlignment.H_ALIGN_FILL, unreal.VerticalAlignment.V_ALIGN_FILL
LEFT, RIGHT, HCENTER = unreal.HorizontalAlignment.H_ALIGN_LEFT, unreal.HorizontalAlignment.H_ALIGN_RIGHT, unreal.HorizontalAlignment.H_ALIGN_CENTER
TOP, BOTTOM, VCENTER = unreal.VerticalAlignment.V_ALIGN_TOP, unreal.VerticalAlignment.V_ALIGN_BOTTOM, unreal.VerticalAlignment.V_ALIGN_CENTER
INSET, CUT = 10, 14  # make_tutorial_textures.js の枠の内側への余白と、角の切り落とし（px）


# ---------------------------------------------------------------- 共通の小さな関数
def save(asset):
    if not E.save_loaded_asset(asset, False):
        raise SetupError('save failed: ' + asset.get_path_name())


def compile_and_save(bp):
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    save(bp)


def cdo(bp):
    return unreal.get_default_object(bp.generated_class())


def widget(wbp, cls, name, parent, var=False):
    w = L.ensure_widget(wbp, cls, name, parent if parent else 'None', var)
    if w is None:
        raise SetupError('ensure_widget failed: ' + name)
    return w


def find(wbp, name):
    w = L.find_blueprint_widget(wbp, name)
    if w is None:
        raise SetupError('widget not found: ' + name)
    return w


def canvas(wbp, name, anchor, align, pos, size=None):
    if not L.set_canvas_slot_anchors(wbp, name, unreal.Vector2D(*anchor[0]), unreal.Vector2D(*anchor[1]), unreal.Vector2D(*align)):
        raise SetupError('anchors failed: ' + name)
    if not L.set_canvas_slot_layout(wbp, name, unreal.Vector2D(*pos), unreal.Vector2D(*(size or (0, 0))), size is None):
        raise SetupError('layout failed: ' + name)


def layout(wbp, name, pos, size):
    if not L.set_canvas_slot_layout(wbp, name, unreal.Vector2D(*pos), unreal.Vector2D(*size), False):
        raise SetupError('layout failed: ' + name)


def border(w, padding, color=None):
    w.set_editor_property('brush_color', color or unreal.LinearColor(0, 0, 0, 0))
    w.set_editor_property('padding', unreal.Margin(*padding))
    w.set_visibility(V.SELF_HIT_TEST_INVISIBLE)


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


def fill(w, value=1.0):
    s = w.get_editor_property('slot')
    if s is not None and hasattr(s, 'set_size'):
        size = unreal.SlateChildSize()
        size.set_editor_property('size_rule', unreal.SlateSizeRule.FILL)
        size.set_editor_property('value', value)
        s.set_size(size)


def text(t, value, size, color, face, justify=unreal.TextJustify.LEFT, wrap=0, shadow=True):
    """face: 'dela'（英字の見出し・入力表記）、'ExtraBold' / 'Medium'（M PLUS 1p）。wrapで折り返し、文を切らない。"""
    f = t.get_editor_property('font')
    f.set_editor_property('font_object', unreal.load_asset(DELA if face == 'dela' else MPLUS))
    f.set_editor_property('typeface_font_name', 'None' if face == 'dela' else face)
    f.set_editor_property('size', size)
    t.set_editor_property('font', f)
    t.set_text(value)
    t.set_color_and_opacity(unreal.SlateColor(color))
    t.set_editor_property('justification', justify)
    t.set_shadow_offset(unreal.Vector2D(0, 2) if shadow else unreal.Vector2D(0, 0))
    t.set_shadow_color_and_opacity(unreal.LinearColor(0.0, 0.01, 0.03, 0.85 if shadow else 0.0))
    if wrap > 0:
        t.set_editor_property('wrap_text_at', float(wrap))
    t.set_visibility(V.HIT_TEST_INVISIBLE)
    return t


def label(wbp, name, parent, value, size, color, face, justify=unreal.TextJustify.LEFT, wrap=0, var=False, shadow=True):
    return text(widget(wbp, unreal.TextBlock, name, parent, var), value, size, color, face, justify, wrap, shadow)


def vec2(x, y):
    v = unreal.DeprecateSlateVector2D()
    v.set_editor_property('x', float(x))
    v.set_editor_property('y', float(y))
    return v


def load_tex(tex):
    path = tex if tex.startswith('/') else TEX_DIR + '/' + tex
    t = unreal.load_asset(path)
    if t is None:
        raise SetupError('texture missing: ' + path)
    return t


def picture(wbp, name, parent, tex, color, size=None, box_margin=None, var=False):
    """Texture（白＋透明度）を色付きで置く。box_marginで9-slice（角の形を保って伸ばす）。texがNoneなら単色。"""
    img = widget(wbp, unreal.Image, name, parent, var)
    b = img.get_editor_property('brush')
    t = load_tex(tex) if tex else None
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
        img.set_desired_size_override(unreal.Vector2D(1, 1))
    img.set_color_and_opacity(color)
    img.set_visibility(V.HIT_TEST_INVISIBLE)
    return img


def overlay_scan(wbp, name, parent, intensity):
    """常時の控えめな走査線・ノイズ（CRTの強さの設定に合わせて切り替わる既存Material）。"""
    img = widget(wbp, unreal.BoarCRTImage, name, parent)
    img.set_editor_property('use_level_overlay_material', True)
    img.set_editor_property('intensity_scale', intensity)
    img.set_editor_property('pulse_parameter_name', 'Signal')
    img.set_editor_property('mask_texture', unreal.load_asset(DATA_PANEL))
    img.set_visibility(V.HIT_TEST_INVISIBLE)
    return img


def frame_panel(wbp, prefix, root, padding, scan=0.5):
    """Phase 3のTutorialと同じ角を切り落とした枠。<prefix>Body（開閉する本体）・<prefix>Content・<prefix>ScanLine を作る。"""
    body = widget(wbp, unreal.Overlay, prefix + 'Body', root)
    body.set_visibility(V.SELF_HIT_TEST_INVISIBLE)
    body.set_editor_property('render_transform_pivot', unreal.Vector2D(0.5, 0.5))
    slot_pad(body, (0, 0, 0, 0), FILL, FILL_V)
    slot_pad(picture(wbp, prefix + 'Fill', prefix + 'Body', 'T_Tutorial_FrameFill', srgb(BG, 0.95), box_margin=0.25), (0, 0, 0, 0), FILL, FILL_V)
    slot_pad(overlay_scan(wbp, prefix + 'CRTOverlay', prefix + 'Body', scan), (INSET + 2,) * 4, FILL, FILL_V)
    slot_pad(picture(wbp, prefix + 'Line', prefix + 'Body', 'T_Tutorial_FrameLine', srgb(CYAN), box_margin=0.25), (0, 0, 0, 0), FILL, FILL_V)
    slot_pad(picture(wbp, prefix + 'Accent', prefix + 'Body', 'T_Tutorial_FrameAccent', srgb(AMBER), box_margin=0.25), (0, 0, 0, 0), FILL, FILL_V)
    # 四辺を均一に光らせない：上辺に短いシアン、下辺に短いアンバーだけを足す。
    slot_pad(picture(wbp, prefix + 'TopMark', prefix + 'Body', None, srgb(CYAN), size=(72, 3)), (INSET + CUT + 20, INSET - 1, 0, 0), LEFT, TOP)
    slot_pad(picture(wbp, prefix + 'BottomMark', prefix + 'Body', None, srgb(AMBER, 0.9), size=(44, 3)), (0, 0, INSET + CUT + 18, INSET - 1), RIGHT, BOTTOM)
    content = widget(wbp, unreal.Border, prefix + 'Content', prefix + 'Body')
    border(content, tuple(INSET + p for p in padding))
    slot_pad(content, (0, 0, 0, 0), FILL, FILL_V)
    sl = picture(wbp, prefix + 'ScanLine', root, 'T_Tutorial_ScanLine', srgb(CYAN), size=(128, 8))
    sl.set_render_opacity(0.0)
    slot_pad(sl, (INSET, 0, INSET, 0), FILL, VCENTER)
    return prefix + 'Content'


def chip(wbp, name, parent, pad, line=AMBER, back=CHIP_BG, corner=40, var=False):
    """入力表記などの小さな枠（角を切り落とす）。中身は <name>Pad（Border）へ入れる。"""
    ov = widget(wbp, unreal.Overlay, name, parent, var)
    ov.set_visibility(V.SELF_HIT_TEST_INVISIBLE)
    slot_pad(picture(wbp, name + 'Fill', name, 'T_Tutorial_ChipFill', srgb(back, 0.95), size=(corner, corner), box_margin=0.3334), (0, 0, 0, 0), FILL, FILL_V)
    slot_pad(picture(wbp, name + 'Line', name, 'T_Tutorial_ChipLine', srgb(line), size=(corner, corner), box_margin=0.3334), (0, 0, 0, 0), FILL, FILL_V)
    p = widget(wbp, unreal.Border, name + 'Pad', name)
    border(p, pad)
    p.set_editor_property('horizontal_alignment', HCENTER)
    p.set_editor_property('vertical_alignment', VCENTER)
    slot_pad(p, (0, 0, 0, 0), FILL, FILL_V)
    return name + 'Pad'


def no_draw():
    b = unreal.SlateBrush()
    b.set_editor_property('draw_as', unreal.SlateBrushDrawType.NO_DRAW_TYPE)
    return b


def plain_button(button, focusable=True):
    """見た目を持たないボタン（枠や選択の表示は中身と共通の枠が持つ）。音は共通の処理が鳴らす。"""
    style = button.get_editor_property('widget_style')
    for state in ('normal', 'hovered', 'pressed', 'disabled'):
        style.set_editor_property(state, no_draw())
    style.set_editor_property('normal_padding', unreal.Margin(0, 0, 0, 0))
    style.set_editor_property('pressed_padding', unreal.Margin(0, 0, 0, 0))
    button.set_editor_property('widget_style', style)
    button.set_editor_property('is_focusable', focusable)


ICONS = ['T_Tutorial_IconGuide', 'T_Tutorial_IconManual']  # この画面で足した絵だけ（枠などはue_setup_tutorial.pyがImportする）


def import_textures():
    """設定の行アイコンだけをImportする。既存の枠のTextureは読み込み直さない（同じ絵でもAssetが変更扱いになるため）。"""
    names = ICONS
    for n in names:
        if not os.path.isfile(os.path.join(ROOT, 'Textures', n + '.png')):
            raise SetupError('run make_tutorial_textures.js first: ' + n)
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
        tex = load_tex(n)
        tex.set_editor_property('compression_settings', unreal.TextureCompressionSettings.TC_EDITOR_ICON)
        tex.set_editor_property('lod_group', unreal.TextureGroup.TEXTUREGROUP_UI)
        tex.set_editor_property('mip_gen_settings', unreal.TextureMipGenSettings.TMGS_NO_MIPMAPS)
        tex.set_editor_property('never_stream', True)
        tex.set_editor_property('srgb', True)
        save(tex)
    rep['textures'] = names


def ensure_wbp(name, parent_class):
    path = MENU_DIR + '/' + name
    if not E.does_asset_exist(path):
        factory = unreal.WidgetBlueprintFactory()
        factory.set_editor_property('parent_class', parent_class)
        TOOLS.create_asset(name, MENU_DIR, unreal.WidgetBlueprint, factory)
    wbp = unreal.load_asset(path)
    if wbp is None:
        raise SetupError('create failed: ' + path)
    return wbp


# ---------------------------------------------------------------- 操作一覧の1行
def build_row():
    """[操作名／補足]……[入力表記のチップ]。行は弱い帯だけで区切り、入力表記だけをアンバーにする（全部を光らせない）。"""
    wbp = ensure_wbp(ROW_NAME, unreal.UserWidget)
    root = widget(wbp, unreal.Overlay, 'RowRoot', None)
    root.set_visibility(V.SELF_HIT_TEST_INVISIBLE)
    slot_pad(picture(wbp, 'RowBand', 'RowRoot', 'T_Tutorial_ChipFill', srgb(ROW_BAND, 0.55), size=(40, 40), box_margin=0.3334), (0, 0, 0, 0), FILL, FILL_V)
    slot_pad(picture(wbp, 'RowTick', 'RowRoot', None, srgb(CYAN, 0.8), size=(3, 22)), (0, 0, 0, 0), LEFT, VCENTER)
    pad = widget(wbp, unreal.Border, 'RowPad', 'RowRoot')
    border(pad, (18, 7, 10, 7))
    slot_pad(pad, (0, 0, 0, 0), FILL, FILL_V)
    hb = widget(wbp, unreal.HorizontalBox, 'RowBox', 'RowPad')
    hb.set_visibility(V.SELF_HIT_TEST_INVISIBLE)
    names = widget(wbp, unreal.VerticalBox, 'RowNames', 'RowBox')
    names.set_visibility(V.SELF_HIT_TEST_INVISIBLE)
    fill(names)
    slot_pad(names, (0, 0, 16, 0), FILL, VCENTER)
    name = label(wbp, 'NameText', 'RowNames', '操作名', 19, srgb(BODY), 'ExtraBold')
    note = label(wbp, 'NoteText', 'RowNames', '補足', 13, srgb(MUTED), 'Medium', shadow=False)
    for t in (name, note):
        t.set_editor_property('wrap_text_at', 0.0)  # 以前の固定幅を残さない
        t.set_editor_property('auto_wrap_text', True)
    slot_pad(note, (0, 1, 0, 0))
    chip(wbp, 'KeyChip', 'RowBox', (14, 5, 14, 6), corner=40)
    slot_pad(find(wbp, 'KeyChip'), (0, 0, 0, 0), RIGHT, VCENTER)
    label(wbp, 'KeyText', 'KeyChipPad', 'KEY', 17, srgb(AMBER), 'dela', unreal.TextJustify.CENTER, wrap=KEY_WRAP)
    compile_and_save(wbp)
    rep['row'] = L.describe_widget_blueprint(wbp)
    return wbp


# ---------------------------------------------------------------- 操作一覧の画面
def tab(wbp, key, caption):
    """タブ：選択中は塗り（形）と下の三角で示し、色だけに頼らない。ボタンはマウス用でFocusを奪わない。"""
    col = widget(wbp, unreal.VerticalBox, key + 'TabColumn', 'ManualTabs')
    col.set_visibility(V.SELF_HIT_TEST_INVISIBLE)
    slot_pad(col, (10, 0, 10, 0), None, TOP)
    b = widget(wbp, unreal.Button, key + 'Tab', key + 'TabColumn', True)
    plain_button(b, focusable=False)
    slot_pad(b, (0, 0, 0, 0), HCENTER)
    ov = widget(wbp, unreal.Overlay, key + 'TabFace', key + 'Tab')
    ov.set_visibility(V.SELF_HIT_TEST_INVISIBLE)
    slot_pad(ov, (0, 0, 0, 0), FILL, FILL_V)
    slot_pad(picture(wbp, key + 'TabSelected', key + 'TabFace', 'T_Tutorial_ChipFill', srgb(CYAN), size=(40, 40), box_margin=0.3334, var=True),
             (0, 0, 0, 0), FILL, FILL_V)
    slot_pad(picture(wbp, key + 'TabLine', key + 'TabFace', 'T_Tutorial_ChipLine', srgb(CYAN, 0.75), size=(40, 40), box_margin=0.3334),
             (0, 0, 0, 0), FILL, FILL_V)
    pad = widget(wbp, unreal.Border, key + 'TabPad', key + 'TabFace')
    border(pad, (30, 9, 30, 10))
    slot_pad(pad, (0, 0, 0, 0), FILL, FILL_V)
    label(wbp, key + 'TabLabel', key + 'TabPad', caption, 17, srgb(CYAN), 'dela', unreal.TextJustify.CENTER, var=True, shadow=False)
    marker = picture(wbp, key + 'TabMarker', key + 'TabColumn', 'T_Tutorial_Marker', srgb(AMBER), size=(16, 16), var=True)
    marker.set_editor_property('render_transform_pivot', unreal.Vector2D(0.5, 0.5))
    t = marker.get_editor_property('render_transform')
    t.set_editor_property('angle', 90.0)
    marker.set_editor_property('render_transform', t)
    slot_pad(marker, (0, 4, 0, 0), HCENTER)


def category(wbp, parent, key, heading, sub, list_name, top):
    box = widget(wbp, unreal.VerticalBox, key + 'Section', parent)
    box.set_visibility(V.SELF_HIT_TEST_INVISIBLE)
    slot_pad(box, (0, top, 0, 0))
    head = widget(wbp, unreal.HorizontalBox, key + 'Head', key + 'Section')
    head.set_visibility(V.SELF_HIT_TEST_INVISIBLE)
    slot_pad(head, (0, 0, 0, 6))
    slot_pad(picture(wbp, key + 'Mark', key + 'Head', None, srgb(AMBER), size=(8, 8)), (0, 0, 10, 0), None, VCENTER)
    slot_pad(label(wbp, key + 'Heading', key + 'Head', heading, 18, srgb(CYAN), 'dela', shadow=False), (0, 0, 12, 0), None, VCENTER)
    slot_pad(label(wbp, key + 'Sub', key + 'Head', sub, 14, srgb(MUTED), 'Medium', shadow=False), (0, 2, 0, 0), None, VCENTER)
    slot_pad(picture(wbp, key + 'Rule', key + 'Section', None, srgb(CYAN, 0.28), size=(8, 1)), (0, 0, 0, 8), FILL)
    lst = widget(wbp, unreal.VerticalBox, list_name, key + 'Section', True)
    lst.set_visibility(V.SELF_HIT_TEST_INVISIBLE)


def build_controls(row_wbp):
    wbp = ensure_wbp(CONTROLS_NAME, unreal.BoarControlsWidget)
    first = L.find_blueprint_widget(wbp, 'ManualScreen') is None
    widget(wbp, unreal.CanvasPanel, 'Root', None)

    # 背後（設定・タイトル）を沈め、クリックを受け止める幕。
    back = widget(wbp, unreal.Image, 'ManualBackdrop', 'Root', True)
    canvas(wbp, 'ManualBackdrop', ((0, 0), (1, 1)), (0, 0), (0, 0), (0, 0))
    back.set_color_and_opacity(srgb('#02070C', 0.72))
    back.set_visibility(V.VISIBLE)

    sz = widget(wbp, unreal.SafeZone, 'ManualSafe', 'Root')
    sz.set_visibility(V.SELF_HIT_TEST_INVISIBLE)
    canvas(wbp, 'ManualSafe', ((0, 0), (1, 1)), (0, 0), (0, 0), (0, 0))
    widget(wbp, unreal.CanvasPanel, 'ManualCanvas', 'ManualSafe').set_visibility(V.SELF_HIT_TEST_INVISIBLE)
    panel = widget(wbp, unreal.Overlay, 'ManualPanel', 'ManualCanvas')
    panel.set_visibility(V.SELF_HIT_TEST_INVISIBLE)
    if first:
        canvas(wbp, 'ManualPanel', ((0.5, 0.5), (0.5, 0.5)), (0.5, 0.5), (0, 0), PANEL)
        # 出現時の信号演出（RGB分離・水平ノイズ）だけに使うCRT Screen。閲覧中は何もしない。
        if not L.wrap_widget(wbp, 'ManualPanel', unreal.BoarCRTScreen, 'ManualScreen', False):
            raise SetupError('wrap failed: ManualPanel')
    s = find(wbp, 'ManualScreen')
    s.set_visibility(V.SELF_HIT_TEST_INVISIBLE)
    s.set_editor_property('distortion_scale', 0.5)
    s.set_editor_property('duration_scale', 0.45)
    s.set_editor_property('play_signal_on_show', False)
    canvas(wbp, 'ManualScreen', ((0.5, 0.5), (0.5, 0.5)), (0.5, 0.5), (0, 0), PANEL)

    content = frame_panel(wbp, 'Manual', 'ManualPanel', (40, 22, 40, 18), scan=0.45)
    box = widget(wbp, unreal.VerticalBox, 'ManualBox', content)
    box.set_visibility(V.SELF_HIT_TEST_INVISIBLE)

    # 上部：LAB SUPPORT / OPERATION MANUAL、通信波形、タイトル
    head = widget(wbp, unreal.HorizontalBox, 'ManualHeader', 'ManualBox')
    head.set_visibility(V.SELF_HIT_TEST_INVISIBLE)
    slot_pad(picture(wbp, 'ManualSignalIcon', 'ManualHeader', 'T_Tutorial_Signal', srgb(CYAN), size=(20, 20)), (0, 0, 8, 0), None, VCENTER)
    slot_pad(label(wbp, 'ManualLab', 'ManualHeader', 'LAB SUPPORT', 13, srgb(CYAN), 'dela', shadow=False), (0, 0, 12, 0), None, VCENTER)
    slot_pad(picture(wbp, 'ManualHeaderRule', 'ManualHeader', None, srgb(CYAN, 0.6), size=(36, 2)), (0, 0, 12, 0), None, VCENTER)
    slot_pad(label(wbp, 'ManualKind', 'ManualHeader', 'OPERATION MANUAL', 13, srgb(AMBER, 0.85), 'dela', shadow=False), (0, 0, 0, 0), None, VCENTER)
    spacer = widget(wbp, unreal.Spacer, 'ManualHeaderSpace', 'ManualHeader')
    fill(spacer)
    for i, h in enumerate((6, 12, 8, 16, 10, 5)):
        slot_pad(picture(wbp, 'ManualWave%d' % i, 'ManualHeader', None, srgb(AMBER, 0.8), size=(3, h)), (0, 0, 3, 0), None, BOTTOM)
    slot_pad(picture(wbp, 'ManualHatch', 'ManualHeader', 'T_Tutorial_Hatch', srgb(CYAN, 0.35), size=(64, 12)), (14, 0, 0, 0), None, VCENTER)

    title = label(wbp, 'ManualTitle', 'ManualBox', '操作マニュアル', 34, srgb(BODY), 'dela')
    slot_pad(title, (0, 6, 0, 2))
    slot_pad(picture(wbp, 'ManualTitleRule', 'ManualBox', None, srgb(CYAN, 0.35), size=(8, 2)), (0, 4, 0, 12), FILL)

    # 上部中央：デバイスタブ
    tabs = widget(wbp, unreal.HorizontalBox, 'ManualTabs', 'ManualBox')
    tabs.set_visibility(V.SELF_HIT_TEST_INVISIBLE)
    slot_pad(tabs, (0, 0, 0, 6), HCENTER)
    tab(wbp, 'Gamepad', 'GAMEPAD')
    tab(wbp, 'Keyboard', 'KEYBOARD / MOUSE')

    # 本文：左にMOVEMENT、右にGADGET・SYSTEM。収まらない解像度ではスクロールする。
    scroll = widget(wbp, unreal.ScrollBox, 'ContentScroll', 'ManualBox', True)
    scroll.set_visibility(V.SELF_HIT_TEST_INVISIBLE)
    scroll.set_editor_property('is_focusable', False)
    fill(scroll)
    slot_pad(scroll, (0, 4, 0, 8), FILL, FILL_V)
    cols = widget(wbp, unreal.HorizontalBox, 'ManualColumns', 'ContentScroll')
    cols.set_visibility(V.SELF_HIT_TEST_INVISIBLE)
    slot_pad(cols, (0, 0, 8, 0))
    left = widget(wbp, unreal.VerticalBox, 'ManualLeft', 'ManualColumns')
    left.set_visibility(V.SELF_HIT_TEST_INVISIBLE)
    fill(left)
    slot_pad(left, (0, 0, COLUMN_GAP // 2, 0), FILL, TOP)
    right = widget(wbp, unreal.VerticalBox, 'ManualRight', 'ManualColumns')
    right.set_visibility(V.SELF_HIT_TEST_INVISIBLE)
    fill(right)
    slot_pad(right, (COLUMN_GAP // 2, 0, 0, 0), FILL, TOP)
    (key, heading, sub, lst) = CATEGORIES[0]
    category(wbp, 'ManualLeft', key.title(), heading, sub, lst, 0)
    for i, (key, heading, sub, lst) in enumerate(CATEGORIES[1:]):
        category(wbp, 'ManualRight', key.title(), heading, sub, lst, 0 if i == 0 else 20)

    # 下部：閲覧専用の補足と戻る操作
    slot_pad(picture(wbp, 'ManualFootRule', 'ManualBox', None, srgb(CYAN, 0.3), size=(8, 1)), (0, 6, 0, 12), FILL)
    foot = widget(wbp, unreal.HorizontalBox, 'ManualFooter', 'ManualBox')
    foot.set_visibility(V.SELF_HIT_TEST_INVISIBLE)
    slot_pad(picture(wbp, 'ManualInfoMark', 'ManualFooter', None, srgb(MUTED), size=(6, 6)), (0, 0, 8, 0), None, VCENTER)
    slot_pad(label(wbp, 'ManualReadOnly', 'ManualFooter', '閲覧専用：キーの割り当ては変更できません', 14, srgb(MUTED), 'Medium', shadow=False),
             (0, 0, 0, 0), None, VCENTER)
    fill(widget(wbp, unreal.Spacer, 'ManualFooterSpace', 'ManualFooter'))
    bb = widget(wbp, unreal.Button, 'BackButton', 'ManualFooter', True)
    plain_button(bb, focusable=False)
    slot_pad(bb, (0, 0, 0, 0), None, VCENTER)
    bh = widget(wbp, unreal.HorizontalBox, 'BackContent', 'BackButton')
    bh.set_visibility(V.HIT_TEST_INVISIBLE)
    chip(wbp, 'BackChip', 'BackContent', (10, 2, 10, 3), corner=30)
    slot_pad(find(wbp, 'BackChip'), (0, 0, 8, 0), None, VCENTER)
    label(wbp, 'BackKeyText', 'BackChipPad', 'Esc', 14, srgb(AMBER), 'dela', unreal.TextJustify.CENTER, var=True, shadow=False)
    slot_pad(label(wbp, 'BackLabel', 'BackContent', '戻る', 16, srgb(BODY), 'ExtraBold'), (0, 0, 0, 0), None, VCENTER)

    compile_and_save(wbp)

    # 掲載する操作（Actionの参照だけ）と、Title用のMapping参照元。
    d = cdo(wbp)
    entries = []
    for cat, name, note, actions, hold in ENTRIES:
        e = unreal.BoarControlsEntry()
        e.set_editor_property('category', getattr(unreal.BoarControlsCategory, cat))
        e.set_editor_property('label', name)
        e.set_editor_property('note', note)
        loaded = []
        for a in actions:
            ia = unreal.load_asset(a if a.startswith('/') else ACTIONS + a)
            if ia is None:
                raise SetupError('action missing: ' + a)
            loaded.append(ia)
        e.set_editor_property('actions', loaded)
        if hold:
            e.set_editor_property('hold_action', unreal.load_asset(ACTIONS + hold))
        entries.append(e)
    d.set_editor_property('entries', entries)
    d.set_editor_property('row_class', row_wbp.generated_class())
    d.set_editor_property('mapping_source', unreal.load_asset(GAMEPLAY_PC).generated_class())
    compile_and_save(wbp)
    rep['controls'] = L.describe_widget_blueprint(wbp)
    return wbp


# ---------------------------------------------------------------- 設定画面・タイトルのオプションの行
def frame_row(wbp, content, entry, pos, size, frame_cls):
    """contentを共通の行の枠（選択中はアンバー）で包む。2回目以降は枠の位置だけを揃える。"""
    if L.find_blueprint_widget(wbp, entry) is None:
        layout(wbp, content, pos, size)
        if not L.wrap_widget_in_user_widget(wbp, content, frame_cls, entry, 'ActionContent'):
            raise SetupError('frame failed: ' + entry)
    layout(wbp, entry, pos, size)


def segment(wbp, parent, key, caption, width):
    """ON/OFFの片側。選択中は塗りつぶし（形）、選択していない側は輪郭だけ。"""
    ov = widget(wbp, unreal.Overlay, 'Tutorial' + key, parent)
    ov.set_visibility(V.SELF_HIT_TEST_INVISIBLE)
    slot_pad(ov, (4, 0, 0, 0), None, VCENTER)
    slot_pad(picture(wbp, 'Tutorial%sSelected' % key, 'Tutorial' + key, 'T_Tutorial_ChipFill', srgb(CYAN), size=(30, 30), box_margin=0.3334, var=True),
             (0, 0, 0, 0), FILL, FILL_V)
    slot_pad(picture(wbp, 'Tutorial%sLine' % key, 'Tutorial' + key, 'T_Tutorial_ChipLine', srgb(CYAN, 0.6), size=(30, 30), box_margin=0.3334),
             (0, 0, 0, 0), FILL, FILL_V)
    sz = widget(wbp, unreal.SizeBox, 'Tutorial%sBox' % key, 'Tutorial' + key)
    sz.set_editor_property('width_override', width)
    sz.set_editor_property('override_width_override', True)
    sz.set_visibility(V.SELF_HIT_TEST_INVISIBLE)
    t = label(wbp, 'Tutorial%sText' % key, 'Tutorial%sBox' % key, caption, 15, srgb(CYAN), 'dela', unreal.TextJustify.CENTER, var=True, shadow=False)
    slot_pad(t, (0, 4, 0, 5), FILL, VCENTER)


def tutorial_row(wbp, panel, compact):
    """チュートリアル ON/OFF：押すたびに切り替わる1つのボタン。現在値はGameInstanceの設定をC++が表示する。"""
    b = widget(wbp, unreal.Button, 'TutorialButton', panel, True)
    plain_button(b)
    vb = widget(wbp, unreal.VerticalBox, 'TutorialContent', 'TutorialButton')
    vb.set_visibility(V.HIT_TEST_INVISIBLE)
    slot_pad(vb, (30 if compact else 28, 0, 22, 0), FILL, VCENTER)
    top = widget(wbp, unreal.HorizontalBox, 'TutorialTop', 'TutorialContent')
    top.set_visibility(V.SELF_HIT_TEST_INVISIBLE)
    slot_pad(picture(wbp, 'TutorialIcon', 'TutorialTop', 'T_Tutorial_IconGuide', srgb(CYAN), size=(26, 26)), (0, 0, 10, 0), None, VCENTER)
    nm = label(wbp, 'TutorialLabel', 'TutorialTop', 'チュートリアル', 18 if compact else 20, srgb(BODY), 'ExtraBold')
    fill(nm)
    slot_pad(nm, (0, 0, 8, 0), FILL, VCENTER)
    segment(wbp, 'TutorialTop', 'On', 'ON', 52 if compact else 60)
    segment(wbp, 'TutorialTop', 'Off', 'OFF', 52 if compact else 60)
    note = label(wbp, 'TutorialNote', 'TutorialContent', TUTORIAL_NOTE, 11 if compact else 14, srgb(MUTED), 'Medium', shadow=False)
    note.set_editor_property('wrap_text_at', 0.0)
    note.set_editor_property('auto_wrap_text', True)  # 解像度や言語で長くなっても枠の中で折り返す
    slot_pad(note, (36, 3, 0, 0))


def controls_row(wbp, panel, compact):
    b = widget(wbp, unreal.Button, 'ControlsButton', panel, True)
    plain_button(b)
    hb = widget(wbp, unreal.HorizontalBox, 'ControlsContent', 'ControlsButton')
    hb.set_visibility(V.HIT_TEST_INVISIBLE)
    slot_pad(hb, (30 if compact else 28, 0, 24, 0), FILL, VCENTER)
    slot_pad(picture(wbp, 'ControlsIcon', 'ControlsContent', 'T_Tutorial_IconManual', srgb(CYAN), size=(26, 26)), (0, 0, 10, 0), None, VCENTER)
    nm = label(wbp, 'ControlsLabel', 'ControlsContent', '操作一覧', 18 if compact else 20, srgb(BODY), 'ExtraBold')
    fill(nm)
    slot_pad(nm, (0, 0, 0, 0), FILL, VCENTER)
    slot_pad(label(wbp, 'ControlsHint', 'ControlsContent', 'MANUAL ▸', 12, srgb(CYAN, 0.8), 'dela', shadow=False), (0, 0, 0, 0), None, VCENTER)


def build_settings(frame_cls):
    """Pauseの設定：BGM・SE・チュートリアル・操作一覧・戻る。パネルを縦に伸ばし、各行の位置をずらす。"""
    wbp = unreal.load_asset(SETTINGS)
    w, h = 640, 760
    for name in ('SettingsScreen', 'HoloPanel', 'SettingsCRTOverlay'):
        layout(wbp, name, (0, 0), (w, h))
    canvas(wbp, 'SettingsScreen', ((0.5, 0.5), (0.5, 0.5)), (0.5, 0.5), (0, 0), (w, h))
    rows = {'BGM': 136, 'SE': 240}
    for key, y in rows.items():
        layout(wbp, key + 'Entry', (72, y), (496, 104))
        layout(wbp, key + 'Label', (100, y + 14), (240, 30))
        layout(wbp, 'Text_%sValue' % key, (400, y + 8), (140, 40))
    tutorial_row(wbp, 'SettingsPanel', False)
    controls_row(wbp, 'SettingsPanel', False)
    frame_row(wbp, 'TutorialButton', 'TutorialEntry', (72, 354), (496, 100), frame_cls)
    frame_row(wbp, 'ControlsButton', 'ControlsEntry', (72, 458), (496, 70), frame_cls)
    layout(wbp, 'BackEntry', (72, 544), (496, 60))
    layout(wbp, 'EncyclopediaFrame', (110, 610), (420, 80))
    t = find(wbp, 'Guide')
    t.set_text('上下で選択 / 左右で音量 / 決定で切り替え')
    layout(wbp, 'Guide', (72, 640), (496, 26))
    L.set_child_order(wbp, 'SettingsCRTOverlay', 99)
    compile_and_save(wbp)
    rep['settings'] = L.describe_widget_blueprint(wbp)


def build_title_options(frame_cls):
    """タイトル右上の小型パネル：BGM・SE・チュートリアル・操作一覧・セーブリセット。幅・音量の行・リセットの警告色は変えない。"""
    wbp = unreal.load_asset(TITLE_OPTIONS)
    w, h = 420, 440
    screen = find(wbp, 'PanelScreen')
    slot = screen.get_editor_property('slot')
    pos = slot.get_position()
    layout(wbp, 'PanelScreen', (pos.x, pos.y), (w, h))
    for name in ('PanelBack', 'OptionsCRTOverlay'):
        layout(wbp, name, (0, 0), (w, h))
    tutorial_row(wbp, 'OptionsPanel', True)
    controls_row(wbp, 'OptionsPanel', True)
    frame_row(wbp, 'TutorialButton', 'TutorialEntry', (22, 196), (376, 100), frame_cls)  # 音量の行と同じ高さ
    frame_row(wbp, 'ControlsButton', 'ControlsEntry', (22, 284), (376, 72), frame_cls)
    layout(wbp, 'ResetEntry', (22, 344), (376, 76))
    L.set_child_order(wbp, 'OptionsCRTOverlay', 99)
    compile_and_save(wbp)
    rep['title_options'] = L.describe_widget_blueprint(wbp)


def wire_controllers(controls_wbp):
    cls = controls_wbp.generated_class()
    out = {}
    for path in CONTROLLERS + [TITLE_PC]:
        bp = unreal.load_asset(path)
        if bp is None:
            raise SetupError('controller not found: ' + path)
        d = cdo(bp)
        d.set_editor_property('controls_widget_class', cls)
        compile_and_save(bp)
        out[path] = str(d.get_editor_property('controls_widget_class'))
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
    import_textures()
    frame_cls = unreal.load_class(None, LIST_FRAME + '.WBP_CRTListFrame_C')
    if frame_cls is None:
        raise SetupError('WBP_CRTListFrame not found')
    row = build_row()
    controls = build_controls(row)
    build_settings(frame_cls)
    build_title_options(frame_cls)
    wire_controllers(controls)
    validate([MENU_DIR + '/' + ROW_NAME, MENU_DIR + '/' + CONTROLS_NAME, SETTINGS, TITLE_OPTIONS] + CONTROLLERS + [TITLE_PC])


try:
    main()
    rep['ok'] = True
except Exception:
    rep['ok'] = False
    rep['error'] = traceback.format_exc()
finally:
    os.makedirs(os.path.join(ROOT, 'Logs'), exist_ok=True)
    with open(os.path.join(ROOT, 'Logs', 'setup_controls.json'), 'w', encoding='utf-8') as f:
        json.dump(rep, f, ensure_ascii=False, indent=1)
    unreal.log_warning('COMPLETE setup_controls ok=%s' % rep.get('ok'))
