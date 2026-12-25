"""CRT UI Phase C-3：施設系の画面（Lobby・Gadget Lab・Archive）の新画面を作成・更新します。何度実行しても同じ結果になります。

  node SourceArt/CRTUI/build_textures.js
  bash Plugins/ActionCameraFramework/Scripts/RunEditorPython.sh SourceArt/CRTUI/Scripts/setup_crt_facility.py
  （エディタを閉じた状態で実行）

作成するもの（旧Widgetは変更しません。比較用に残し、Boar.UI.LegacyScreens 1 で開けます）
  WBP_CRTListFrame       一覧行・ボタンの枠（UBoarCRTMenuEntry。伸縮するBox描画、選択でアンバー、未解放でLock）
  WBP_CRTListEntry       施設系の一覧行（UBoarLoadoutEntry。WBP_LoadoutEntryの複製にWBP_CRTListFrameを入れたもの）
  WBP_LobbyHUD_CRT       Lobbyの目的表示
  WBP_GadgetLoadout_CRT  Gadget Labの研究端末（装備・解放・Test対象選択。Lobby系のPlayerControllerだけが使う）
  WBP_BoarEncyclopedia_CRT          Archiveの図鑑（研究データベース）
  WBP_ArchiveDisplaySelection_CRT / WBP_ArchiveBoarCard_CRT  Archiveの展示選択
結果は Saved/Verification/CRTUI/setup_facility_result.json。
"""
import json
import pathlib
import sys
import traceback
import unreal

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
import crt_common as C  # noqa: E402

W = '/Game/REBoarGetch/BP/Widget/'
OUT = {'errors': []}
GLOW = C.DST + '/M_UI_CRT_Glow'
SIGNAL = unreal.BoarCRTSignal
WHITE = (0.94, 0.98, 1.0, 1.0)
LABEL = (0.62, 0.9, 1.0, 1.0)
SUB = (0.55, 0.8, 0.92, 1.0)
AMBER = (1.0, 0.62, 0.08, 1.0)
GOLD_TEXT = (1.0, 0.82, 0.36, 1.0)
NEW_TEXTURES = ['T_CRT_ListFrame', 'T_CRT_ListFrameSelected', 'T_CRT_ListGlowMask', 'T_CRT_DataPanel', 'T_CRT_CardFrame', 'T_CRT_IconLock']


def tex(name):
    return unreal.load_asset(C.TEX_DST + '/' + name)


def build_materials():
    C.make_mi('MI_UI_CRT_Glow_ListFocus', GLOW, vectors={'GlowColor': (1.0, 0.64, 0.10, 1.0)},
              scalars={'GlowIntensity': 1.1, 'BaseGlow': 0.3, 'SweepWidth': 0.12},
              textures={'Mask': C.TEX_DST + '/T_CRT_ListGlowMask'})
    # 解放・展示の成功：ゴールド。どの形（Mask）に使うかは各Imageで指定する。
    C.make_mi('MI_UI_CRT_Glow_Unlock', GLOW, vectors={'GlowColor': (1.0, 0.80, 0.26, 1.0)},
              scalars={'GlowIntensity': 0.6, 'BaseGlow': 0.22, 'SweepWidth': 0.18},
              textures={'Mask': C.TEX_DST + '/T_CRT_DataPanel'})
    # 装備の決定：アンバー。詳細パネル全体に重なるので、文字が読めるよう面の明るさ（BaseGlow）は控えめにする。
    C.make_mi('MI_UI_CRT_Glow_Equip', GLOW, vectors={'GlowColor': (1.0, 0.62, 0.10, 1.0)},
              scalars={'GlowIntensity': 0.75, 'BaseGlow': 0.08, 'SweepWidth': 0.16},
              textures={'Mask': C.TEX_DST + '/T_CRT_DataPanel'})


# ---------------------------------------------------------------- 共通部品
def overlay_child(wbp, cls, name, parent, padding=None, halign=None, valign=None):
    w = C.widget(wbp, cls, name, parent)
    slot = w.get_editor_property('slot')
    if padding is not None:
        slot.set_editor_property('padding', unreal.Margin(*padding))
    slot.set_editor_property('horizontal_alignment', halign or unreal.HorizontalAlignment.H_ALIGN_FILL)
    slot.set_editor_property('vertical_alignment', valign or unreal.VerticalAlignment.V_ALIGN_FILL)
    return w


def box_brush(img, texture, image_size, margin):
    b = img.get_editor_property('brush')
    b.set_editor_property('resource_object', texture)
    b.set_editor_property('draw_as', unreal.SlateBrushDrawType.BOX)
    b.set_editor_property('margin', unreal.Margin(margin, margin, margin, margin))
    b.set_editor_property('image_size', C.vec(*image_size))
    img.set_editor_property('brush', b)


def build_list_frame():
    """一覧行・ボタンの枠。Overlayを根にして中身の大きさに合わせて伸び縮みする（Pause用のWBP_CRTMenuEntryは固定サイズ）。"""
    path = W + 'WBP_CRTListFrame'
    if not C.E.does_asset_exist(path):
        factory = unreal.WidgetBlueprintFactory()
        factory.set_editor_property('parent_class', unreal.BoarCRTMenuEntry)
        C.TOOLS.create_asset('WBP_CRTListFrame', W[:-1], unreal.WidgetBlueprint, factory)
    wbp = unreal.load_asset(path)
    C.widget(wbp, unreal.Overlay, 'FrameRoot', None)
    frame = overlay_child(wbp, unreal.Image, 'Frame', 'FrameRoot', padding=(-12, -12, -12, -12))
    box_brush(frame, tex('T_CRT_ListFrame'), (96, 96), 0.4)
    frame.set_visibility(unreal.SlateVisibility.HIT_TEST_INVISIBLE)
    overlay_child(wbp, unreal.NamedSlot, 'ActionContent', 'FrameRoot')
    lock = overlay_child(wbp, unreal.Image, 'LockMarker', 'FrameRoot', padding=(0, 0, 18, 0),
                         halign=unreal.HorizontalAlignment.H_ALIGN_RIGHT, valign=unreal.VerticalAlignment.V_ALIGN_CENTER)
    C.set_brush(lock, tex('T_CRT_IconLock'), (22, 22))
    lock.set_color_and_opacity(unreal.LinearColor(0.55, 0.75, 0.88, 0.9))
    lock.set_visibility(unreal.SlateVisibility.COLLAPSED)
    glow = overlay_child(wbp, unreal.BoarCRTImage, 'FocusGlow', 'FrameRoot', padding=(-12, -12, -12, -12))
    glow.set_editor_property('use_level_overlay_material', False)
    glow.set_editor_property('pulse_parameter_name', 'Pulse')
    glow.set_editor_property('collapse_when_idle', True)
    C.set_brush(glow, unreal.load_asset(C.DST + '/MI_UI_CRT_Glow_ListFocus'), (96, 96))
    glow.set_visibility(unreal.SlateVisibility.COLLAPSED)
    C.compile_and_save(wbp)
    d = C.cdo(wbp)
    d.set_editor_property('normal_frame_texture', tex('T_CRT_ListFrame'))
    d.set_editor_property('selected_frame_texture', tex('T_CRT_ListFrameSelected'))
    d.set_editor_property('marker_widget_name', 'None')
    C.compile_and_save(wbp)
    return unreal.load_class(None, path + '.WBP_CRTListFrame_C')


def build_list_entry(frame_class):
    wbp = C.duplicate(W + 'WBP_LoadoutEntry', W + 'WBP_CRTListEntry')
    if not C.L.replace_user_widget(wbp, 'ActionFrame', frame_class, 'EntryFrame'):
        raise C.SetupError('list entry frame replace failed')
    C.text(wbp, 'EntryLabel', None, 16, WHITE, 'ExtraBold', C.LEFT, shadow=True)
    C.find(wbp, 'EntryLabel').set_editor_property('auto_wrap_text', False)
    # 行に収まらない長い名前は末尾を「…」にして、右端のLockの印へ重ねない（全文は詳細パネルに出る）。
    C.find(wbp, 'EntryLabel').set_editor_property('text_overflow_policy', unreal.TextOverflowPolicy.ELLIPSIS)
    # 「…」は文字の範囲で切り抜くときだけ付く（切り抜かないと行の外まで描かれる）。
    C.find(wbp, 'EntryLabel').set_editor_property('clipping', unreal.WidgetClipping.CLIP_TO_BOUNDS)
    label_slot = C.find(wbp, 'EntryLabel').get_editor_property('slot')
    label_slot.set_editor_property('padding', unreal.Margin(26, 0, 40, 0))
    # 行の幅いっぱいを文字の範囲にする（左寄せのままだと長い名前が行の外へはみ出し、「…」での省略も効かない）。
    label_slot.set_editor_property('horizontal_alignment', unreal.HorizontalAlignment.H_ALIGN_FILL)
    label_slot.set_editor_property('vertical_alignment', unreal.VerticalAlignment.V_ALIGN_CENTER)
    # 親画面で「決定済み」を示す印：左端の小さなアンバーの縦線（フォーカスの枠とは別の意味）。
    # 一覧のScroll Boxで切れないよう、行の内側（枠の左の縦線に重なる位置）に置く。
    marker = C.find(wbp, 'SelectionMarker')
    C.set_brush(marker, unreal.load_asset('/Engine/EngineResources/WhiteSquareTexture'), (6, 34))
    marker.set_color_and_opacity(unreal.LinearColor(1.0, 0.72, 0.15, 1.0))
    mslot = marker.get_editor_property('slot')
    mslot.set_editor_property('horizontal_alignment', unreal.HorizontalAlignment.H_ALIGN_LEFT)
    mslot.set_editor_property('vertical_alignment', unreal.VerticalAlignment.V_ALIGN_CENTER)
    mslot.set_editor_property('padding', unreal.Margin(3, 0, 0, 0))
    C.compile_and_save(wbp)
    return unreal.load_class(None, W + 'WBP_CRTListEntry.WBP_CRTListEntry_C')


def terminal_panel(wbp, image_name, bezel=320):
    """bezel：Box描画の基準サイズ。小さいパネルでは小さくして、外枠の厚みと文字の余白を釣り合わせる。"""
    img = C.find(wbp, image_name)
    C.set_brush(img, tex('T_CRT_TerminalPanel'), (bezel, bezel), box_margin=0.2)
    img.set_color_and_opacity(unreal.LinearColor(1, 1, 1, 0.97))


def data_panel(wbp, name, parent, pos, size, order=None):
    img = C.widget(wbp, unreal.Image, name, parent, pos, size)
    C.set_brush(img, tex('T_CRT_DataPanel'), (96, 96), box_margin=0.3)
    img.set_visibility(unreal.SlateVisibility.HIT_TEST_INVISIBLE)
    if order is not None:
        C.L.set_child_order(wbp, name, order)
    return img


def caption(wbp, name, parent, value, pos, size, color=LABEL):
    t = C.widget(wbp, unreal.TextBlock, name, parent, pos, size)
    t.set_text(value)
    C.text(wbp, name, None, 13, color, 'ExtraBold', C.LEFT, shadow=False)
    t.set_visibility(unreal.SlateVisibility.HIT_TEST_INVISIBLE)
    return t


def tagged_glow(wbp, name, parent, pos, size, material, mask, tags, signal=SIGNAL.FOCUS, duration=1.0):
    g = C.glow(wbp, name, parent, pos, size, material, duration_scale=duration, mask=mask)
    g.set_editor_property('feedback_tags', tags)
    g.set_editor_property('feedback_signal', signal)
    return g


def back_button(wbp, frame_class, frame_name, new_name, label):
    """戻るボタン：旧WBP_HoloActionFrameを施設共通の枠へ差し替える（端末の画面の内側に収める）。"""
    if not C.L.replace_user_widget(wbp, frame_name, frame_class, new_name):
        raise C.SetupError('back replace failed: ' + frame_name)
    C.layout(wbp, new_name, (660, 706), (400, 52))
    C.text(wbp, label, None, 21, WHITE, 'ExtraBold', C.CENTER, shadow=True)


# ---------------------------------------------------------------- Lobby
OBJECTIVE_SIZE = (650, 164)


def build_lobby_hud():
    wbp = C.duplicate(W + 'WBP_LobbyHUD', W + 'WBP_LobbyHUD_CRT')
    # 小さなパネルなので外枠を細めにし、文字はすべて内側の暗い画面（外周の線から10px以上内側）に収める。
    terminal_panel(wbp, 'ObjectiveHologram', bezel=240)
    # 目的の文は進行に合わせて実行時に替わる（文言はDA_TutorialCatalogのObjectiveGuides）。最も長い文が1行に収まる幅にする。
    C.layout(wbp, 'ObjectiveHologram', (0, 0), OBJECTIVE_SIZE)
    C.text(wbp, 'LobbyLabel', None, 12, LABEL, 'ExtraBold', C.LEFT, shadow=False, pos=(42, 32), box=(566, 20))
    C.text(wbp, 'ObjectiveText', None, 23, WHITE, 'ExtraBold', C.LEFT, shadow=True, pos=(42, 54), box=(566, 38))
    C.text(wbp, 'ObjectiveHint', None, 15, SUB, 'Medium', C.LEFT, shadow=False, pos=(42, 100), box=(566, 26))
    C.overlay(wbp, 'ObjectiveCRTOverlay', 'ObjectivePanel', (0, 0), OBJECTIVE_SIZE, mask=tex('T_CRT_TerminalPanel'), intensity=0.8)
    # 施設内を歩く間ずっと出る表示なので、受信の乱れは表示した瞬間だけ・弱めに。
    C.screen(wbp, 'ObjectivePanel', 'ObjectiveScreen', show=SIGNAL.TRANSITION, duration=0.5, distortion=0.6)
    C.layout(wbp, 'ObjectiveScreen', (40, 40), OBJECTIVE_SIZE)
    C.compile_and_save(wbp)


# ---------------------------------------------------------------- Gadget Lab
def build_lab(frame_class, entry_class):
    wbp = C.duplicate(W + 'WBP_GadgetLoadout', W + 'WBP_GadgetLoadout_CRT')
    terminal_panel(wbp, 'HoloPanel')
    C.text(wbp, 'Heading', None, 34, WHITE, 'dela', C.LEFT, pos=(58, 66), box=(700, 50))
    # ステージ中のPauseからも開くので、研究室に限らない見出しにする。
    caption(wbp, 'LabCaption', 'LoadoutPanel', 'GADGET LOADOUT TERMINAL', (62, 46), (400, 20))
    C.text(wbp, 'Guide', None, 16, SUB, 'Medium', C.LEFT, shadow=False, pos=(62, 122), box=(1000, 26))
    for name, pos in (('SlotsCaption', (62, 156)), ('CandidatesCaption', (624, 156))):
        C.text(wbp, name, None, 16, LABEL, 'ExtraBold', C.LEFT, shadow=False, pos=pos, box=(420, 26))
    # 詳細：一段沈んだ解析画面に、アイコン・名前（見出し）・役割・説明をまとめる。
    data_panel(wbp, 'DetailPanel', 'LoadoutPanel', (48, 578), (1024, 114), order=1)
    C.layout(wbp, 'Image_DetailIcon', (66, 591), (88, 88))
    C.text(wbp, 'Text_DetailName', None, 26, WHITE, 'dela', C.LEFT, pos=(176, 586), box=(870, 38))
    C.text(wbp, 'Text_DetailRole', None, 15, AMBER, 'ExtraBold', C.LEFT, shadow=False, pos=(180, 626), box=(866, 22))
    C.text(wbp, 'Text_DetailDescription', None, 16, LABEL, 'Medium', C.LEFT, shadow=False, pos=(180, 650), box=(866, 40))
    C.text(wbp, 'Text_Status', None, 16, LABEL, 'ExtraBold', C.LEFT, shadow=False, pos=(56, 718), box=(560, 60))
    back_button(wbp, frame_class, 'BackFrame', 'BackEntry', 'BackLabel')
    # 詳細の切り替えでシアンの光、解放成功でゴールドの光（どちらも詳細パネルの形）。
    tagged_glow(wbp, 'DetailScanGlow', 'LoadoutPanel', (48, 578), (1024, 114), C.DST + '/MI_UI_CRT_Glow_SSScan',
                tex('T_CRT_DataPanel'), ['Select'], duration=1.1)
    tagged_glow(wbp, 'UnlockGlow', 'LoadoutPanel', (48, 578), (1024, 114), C.DST + '/MI_UI_CRT_Glow_Unlock',
                tex('T_CRT_DataPanel'), ['Unlock'], duration=2.2)
    # 装備を決定した瞬間（保存成功、またはTest用の一時装備）にアンバーの光。
    tagged_glow(wbp, 'EquipGlow', 'LoadoutPanel', (48, 578), (1024, 114), C.DST + '/MI_UI_CRT_Glow_Equip',
                tex('T_CRT_DataPanel'), ['Equip'], duration=1.4)
    C.overlay(wbp, 'LabCRTOverlay', 'LoadoutPanel', (0, 0), (1120, 800), mask=tex('T_CRT_TerminalPanel'), intensity=0.8)
    C.screen(wbp, 'LoadoutPanel', 'LabScreen', show=SIGNAL.TRANSITION, duration=0.6, distortion=0.7)
    find_screen = C.find(wbp, 'LabScreen')
    find_screen.set_editor_property('feedback_tags', ['Unlock'])
    find_screen.set_editor_property('feedback_signal', SIGNAL.FOCUS)
    C.compile_and_save(wbp)
    C.cdo(wbp).set_editor_property('entry_class', entry_class)
    C.compile_and_save(wbp)


# ---------------------------------------------------------------- Archive：図鑑
def build_encyclopedia(frame_class, entry_class):
    wbp = C.duplicate(W + 'WBP_BoarEncyclopedia', W + 'WBP_BoarEncyclopedia_CRT')
    terminal_panel(wbp, 'HoloPanel')
    C.text(wbp, 'Heading', None, 34, WHITE, 'dela', C.LEFT, pos=(58, 66), box=(700, 50))
    caption(wbp, 'ArchiveCaption', 'EncyclopediaPanel', 'BOAR ARCHIVE DATABASE', (62, 46), (400, 20), color=GOLD_TEXT)
    C.text(wbp, 'Text_Progress', None, 19, GOLD_TEXT, 'ExtraBold', C.LEFT, shadow=False, pos=(62, 114), box=(970, 28))
    for name, pos in (('ListCaption', (60, 146)), ('PhotoCaption', (580, 146)), ('TypeCaption', (60, 606))):
        C.text(wbp, name, None, 16, LABEL, 'ExtraBold', C.LEFT, shadow=False, pos=pos, box=(440, 26))
    # 記録：写真と記録文を、一段沈んだ閲覧画面にまとめる。
    data_panel(wbp, 'PhotoPanel', 'EncyclopediaPanel', (568, 180), (500, 184), order=1)
    data_panel(wbp, 'RecordPanel', 'EncyclopediaPanel', (568, 370), (500, 280), order=2)
    C.text(wbp, 'Text_PhotoStatus', None, 22, WHITE, 'dela', C.LEFT, pos=(588, 194), box=(460, 40))
    C.text(wbp, 'Text_Details', None, 18, LABEL, 'Medium', C.LEFT, shadow=False)
    C.layout(wbp, 'DetailScroll', (600, 392), (440, 240))
    C.text(wbp, 'Text_TypeProgress', None, 17, LABEL, 'Medium', C.LEFT, shadow=False, pos=(60, 640), box=(440, 112))
    C.text(wbp, 'Guide', None, 15, SUB, 'Medium', C.LEFT, shadow=False, pos=(580, 664), box=(480, 26))
    back_button(wbp, frame_class, 'BackFrame', 'BackEntry', 'BackLabel')
    tagged_glow(wbp, 'RecordScanGlow', 'EncyclopediaPanel', (568, 180), (500, 470), C.DST + '/MI_UI_CRT_Glow_SSScan',
                tex('T_CRT_DataPanel'), ['Select'], duration=1.1)
    C.overlay(wbp, 'BookCRTOverlay', 'EncyclopediaPanel', (0, 0), (1120, 800), mask=tex('T_CRT_TerminalPanel'), intensity=0.8)
    C.screen(wbp, 'EncyclopediaPanel', 'BookScreen', show=SIGNAL.TRANSITION, duration=0.6, distortion=0.6)
    C.compile_and_save(wbp)
    C.cdo(wbp).set_editor_property('entry_class', entry_class)
    C.compile_and_save(wbp)


# ---------------------------------------------------------------- Archive：展示選択
def border_box(wbp, name, texture, margin, tint=(1, 1, 1, 1), image_size=(96, 96)):
    b = C.find(wbp, name)
    brush = b.get_editor_property('background')
    brush.set_editor_property('resource_object', texture)
    brush.set_editor_property('draw_as', unreal.SlateBrushDrawType.BOX)
    brush.set_editor_property('margin', unreal.Margin(margin, margin, margin, margin))
    brush.set_editor_property('image_size', C.vec(*image_size))
    brush.set_editor_property('tint_color', unreal.SlateColor(unreal.LinearColor(1, 1, 1, 1)))
    b.set_editor_property('background', brush)
    b.set_brush_color(unreal.LinearColor(*tint))
    return b


def transparent_button(wbp, name):
    btn = C.find(wbp, name)
    style = btn.get_editor_property('widget_style')
    for state in ('normal', 'hovered', 'pressed', 'disabled'):
        brush = style.get_editor_property(state)
        brush.set_editor_property('draw_as', unreal.SlateBrushDrawType.NO_DRAW_TYPE)
        style.set_editor_property(state, brush)
    style.set_editor_property('normal_padding', unreal.Margin(24, 10, 24, 10))
    style.set_editor_property('pressed_padding', unreal.Margin(24, 11, 24, 9))
    btn.set_editor_property('widget_style', style)


def build_archive_card():
    wbp = C.duplicate(W + 'WBP_ArchiveBoarCard', W + 'WBP_ArchiveBoarCard_CRT')
    border_box(wbp, 'Frame', tex('T_CRT_CardFrame'), 0.3)
    # 枠の線（Textureの外周）が見えるよう、内側の面は透明にして枠の内側へ余白を取る。
    C.find(wbp, 'Frame').set_editor_property('padding', unreal.Margin(10, 10, 10, 10))
    C.find(wbp, 'Inner').set_brush_color(unreal.LinearColor(0, 0, 0, 0))
    for name, size, color, face in (('CardLabel', 14, WHITE, 'ExtraBold'), ('Placeholder', 13, SUB, 'Medium'), ('BadgeText', 13, AMBER, 'ExtraBold')):
        C.text(wbp, name, None, size, color, face, C.CENTER, shadow=False)
    # 名前はカードの幅に収め、収まらない分は「…」で省略する（全文は詳細パネルに出る）。
    label = C.find(wbp, 'CardLabel')
    label.set_editor_property('auto_wrap_text', False)
    label.set_editor_property('text_overflow_policy', unreal.TextOverflowPolicy.ELLIPSIS)
    label.set_editor_property('clipping', unreal.WidgetClipping.CLIP_TO_BOUNDS)
    # 中央揃えのまま省略すると両端が欠けるので、名前は左揃え（「…」は右端に付く）。
    label.set_editor_property('justification', C.LEFT)
    label.get_editor_property('slot').set_editor_property('horizontal_alignment', unreal.HorizontalAlignment.H_ALIGN_FILL)
    # 写真欄：写真の下に一段沈んだ面を敷き、写真が無いときの「写真未登録」を写真欄の中央に出す（名前欄と二重に見せない）。
    if C.L.find_blueprint_widget(wbp, 'PhotoLayers') is None:
        if not C.L.wrap_widget(wbp, 'Portrait', unreal.Overlay, 'PhotoLayers', False):
            raise C.SetupError('wrap portrait failed')
    back = overlay_child(wbp, unreal.Image, 'PhotoBackdrop', 'PhotoLayers')
    C.set_brush(back, tex('T_CRT_DataPanel'), (96, 96), box_margin=0.3)
    back.set_visibility(unreal.SlateVisibility.HIT_TEST_INVISIBLE)
    C.L.set_child_order(wbp, 'PhotoBackdrop', 0)
    for name, padding, align in (('Portrait', (4, 4, 4, 4), 'fill'), ('Placeholder', (6, 0, 6, 0), 'center')):
        if name == 'Placeholder' and not C.L.move_widget(wbp, 'Placeholder', 'PhotoLayers'):
            raise C.SetupError('move placeholder failed')
        slot = C.find(wbp, name).get_editor_property('slot')
        slot.set_editor_property('padding', unreal.Margin(*padding))
        slot.set_editor_property('horizontal_alignment', unreal.HorizontalAlignment.H_ALIGN_FILL if align == 'fill' else unreal.HorizontalAlignment.H_ALIGN_CENTER)
        slot.set_editor_property('vertical_alignment', unreal.VerticalAlignment.V_ALIGN_FILL if align == 'fill' else unreal.VerticalAlignment.V_ALIGN_CENTER)
    transparent_button(wbp, 'CardButton')
    # 旧画面のFlowGlow用の重ね画像は使わない（Materialが無いと白い四角になる）。選択は枠の色で示す。
    C.find(wbp, 'FocusFrame').set_visibility(unreal.SlateVisibility.COLLAPSED)
    C.compile_and_save(wbp)
    d = C.cdo(wbp)
    # 枠の色で選択を示す（白い線のTextureを染める）。旧画面のFlowGlowは使わない。
    d.set_editor_property('flow_glow_material', None)
    d.set_editor_property('active_color', unreal.LinearColor(1.0, 0.70, 0.12, 1.0))
    d.set_editor_property('idle_color', unreal.LinearColor(0.25, 0.80, 0.97, 0.85))
    C.compile_and_save(wbp)
    return unreal.load_class(None, W + 'WBP_ArchiveBoarCard_CRT.WBP_ArchiveBoarCard_CRT_C')


def build_archive_selection(frame_class, card_class):
    wbp = C.duplicate(W + 'WBP_ArchiveDisplaySelection', W + 'WBP_ArchiveDisplaySelection_CRT')
    border_box(wbp, 'Rim', tex('T_CRT_TerminalPanel'), 0.2, image_size=(320, 320))
    C.find(wbp, 'Panel').set_brush_color(unreal.LinearColor(0, 0, 0, 0))
    border_box(wbp, 'Detail', tex('T_CRT_DataPanel'), 0.3)
    C.text(wbp, 'Title', None, 36, WHITE, 'dela', None)
    C.text(wbp, 'Subtitle', None, 17, SUB, 'Medium', None, shadow=False)
    for name in ('SlotsHeader', 'CandidatesHeader'):
        C.text(wbp, name, None, 18, GOLD_TEXT, 'ExtraBold', None, shadow=False)
    C.text(wbp, 'Steps', None, 18, LABEL, 'ExtraBold', None, shadow=False)
    C.text(wbp, 'Notice', None, 15, SUB, 'Medium', None, shadow=False)
    C.text(wbp, 'DetailText', None, 18, WHITE, 'ExtraBold', None, shadow=False)
    C.text(wbp, 'Status', None, 16, LABEL, 'ExtraBold', None, shadow=False)
    C.text(wbp, 'InputGuide', None, 15, SUB, 'Medium', None, shadow=False)
    # 操作ボタン：施設共通の枠に入れる（ボタンは親画面の木に残るので、C++の参照はそのまま）。
    for button, label in (('SetButton', 'SetButtonLabel'), ('RemoveButton', 'RemoveButtonLabel'), ('BackButton', 'BackButtonLabel')):
        transparent_button(wbp, button)
        if not C.L.wrap_widget_in_user_widget(wbp, button, frame_class, button + 'Frame', 'ActionContent'):
            raise C.SetupError('wrap failed: ' + button)
        C.text(wbp, label, None, 18, WHITE, 'ExtraBold', None, shadow=True)
    # Panelの内側全体に走査線を重ねる（Columnを包んで、端末の画面と同じ範囲にする）。
    if C.L.find_blueprint_widget(wbp, 'ColumnHost') is None:
        if not C.L.wrap_widget(wbp, 'Column', unreal.Overlay, 'ColumnHost', False):
            raise C.SetupError('wrap column failed')
    col_slot = C.find(wbp, 'Column').get_editor_property('slot')
    col_slot.set_editor_property('horizontal_alignment', unreal.HorizontalAlignment.H_ALIGN_FILL)
    col_slot.set_editor_property('vertical_alignment', unreal.VerticalAlignment.V_ALIGN_FILL)
    old = C.L.find_blueprint_widget(wbp, 'ArchiveCRTOverlay')
    if old is not None and old.get_parent().get_name() != 'ColumnHost':
        C.L.remove_widget(wbp, 'ArchiveCRTOverlay')  # 以前の配置（画面全体のCanvas）から付け替える
    C.overlay(wbp, 'ArchiveCRTOverlay', 'ColumnHost', None, None, intensity=0.75)
    # OverlaySlotの既定は左上寄せで、画像の元の大きさ（32px）でしか描かれないため、全体へ広げる。
    o_slot = C.find(wbp, 'ArchiveCRTOverlay').get_editor_property('slot')
    o_slot.set_editor_property('horizontal_alignment', unreal.HorizontalAlignment.H_ALIGN_FILL)
    o_slot.set_editor_property('vertical_alignment', unreal.VerticalAlignment.V_ALIGN_FILL)
    # 展示の設定に成功したら、詳細パネルにゴールドの光。
    if C.L.find_blueprint_widget(wbp, 'DetailGlowHost') is None:
        if not C.L.wrap_widget(wbp, 'Detail', unreal.Overlay, 'DetailGlowHost', False):
            raise C.SetupError('wrap detail failed')
    d_slot = C.find(wbp, 'Detail').get_editor_property('slot')
    d_slot.set_editor_property('horizontal_alignment', unreal.HorizontalAlignment.H_ALIGN_FILL)
    d_slot.set_editor_property('vertical_alignment', unreal.VerticalAlignment.V_ALIGN_FILL)
    for name, mat, tags, dur in (('DetailScanGlow', 'MI_UI_CRT_Glow_SSScan', ['Select'], 1.1), ('AssignGlow', 'MI_UI_CRT_Glow_Unlock', ['Assign'], 2.0)):
        g = overlay_child(wbp, unreal.BoarCRTImage, name, 'DetailGlowHost')
        g.set_editor_property('use_level_overlay_material', False)
        g.set_editor_property('pulse_parameter_name', 'Pulse')
        g.set_editor_property('collapse_when_idle', True)
        g.set_editor_property('glow_duration_scale', dur)
        g.set_editor_property('mask_texture', tex('T_CRT_DataPanel'))
        g.set_editor_property('feedback_tags', tags)
        C.set_brush(g, unreal.load_asset(C.DST + '/' + mat), (96, 96))
        g.set_visibility(unreal.SlateVisibility.COLLAPSED)
    # 表示時の受信演出。
    C.screen(wbp, 'View', 'ArchiveScreen', show=SIGNAL.TRANSITION, duration=0.6, distortion=0.5)
    C.compile_and_save(wbp)
    C.cdo(wbp).set_editor_property('entry_class', card_class)
    C.compile_and_save(wbp)


def wire_controllers():
    lobby = unreal.load_asset('/Game/REBoarGetch/BP/Lobby/BP_PC_Lobby')
    d = C.cdo(lobby)
    OUT['pc_lobby_before'] = {p: str(d.get_editor_property(p).get_name() if d.get_editor_property(p) else None)
                              for p in ('player_hud_widget_class', 'loadout_widget_class', 'encyclopedia_widget_class', 'archive_selection_widget_class')}
    cls = lambda n: unreal.load_class(None, W + n + '.' + n + '_C')
    d.set_editor_property('player_hud_widget_class', cls('WBP_LobbyHUD_CRT'))
    d.set_editor_property('legacy_player_hud_widget_class', cls('WBP_LobbyHUD'))
    d.set_editor_property('loadout_widget_class', cls('WBP_GadgetLoadout_CRT'))
    d.set_editor_property('encyclopedia_widget_class', cls('WBP_BoarEncyclopedia_CRT'))
    d.set_editor_property('archive_selection_widget_class', cls('WBP_ArchiveDisplaySelection_CRT'))
    if not C.E.save_loaded_asset(lobby, False):
        raise C.SetupError('save failed: BP_PC_Lobby')


def main():
    OUT['textures'] = C.import_textures(NEW_TEXTURES)
    build_materials()
    frame = build_list_frame()
    entry = build_list_entry(frame)
    build_lobby_hud()
    build_lab(frame, entry)
    build_encyclopedia(frame, entry)
    build_archive_selection(frame, build_archive_card())
    wire_controllers()
    for name in ('WBP_CRTListFrame', 'WBP_CRTListEntry', 'WBP_GadgetLoadout_CRT', 'WBP_ArchiveDisplaySelection_CRT'):
        OUT.setdefault('trees', {})[name] = C.L.describe_widget_blueprint(unreal.load_asset(W + name))


try:
    main()
except Exception:
    OUT['errors'].append(traceback.format_exc())
    unreal.log_error(OUT['errors'][-1])
finally:
    out = C.ROOT / 'Saved/Verification/CRTUI/setup_facility_result.json'
    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_text(json.dumps(OUT, ensure_ascii=False, indent=1), encoding='utf-8')
    unreal.log_warning('[CRTFacility] COMPLETE errors=%d' % len(OUT['errors']))
