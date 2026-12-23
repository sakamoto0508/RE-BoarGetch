"""タイトル画面のオプション（右上の三本線ボタン・パネル・セーブリセットのダイアログ）のWidgetを作り、BP_PC_Titleへ設定する。

    node SourceArt/CRTUI/build_textures.js T_CRT_OptionsButton T_CRT_OptionsButtonSelected T_CRT_IconMusic T_CRT_IconSpeaker T_CRT_IconTrash T_CRT_IconWarning T_CRT_IconCheck
    sh Tools/Verification/run_ue_py.sh "$PWD/SourceArt/TitleScreen/Scripts/setup_title_options.py"

- WBP_Title            : 右上に OptionsButton を足す（ロゴ・PRESS START・Animationは変えない）。
- WBP_TitleOptions     : 音量とセーブリセットのパネル（親は UBoarTitleOptionsWidget）。
- WBP_SaveResetConfirm / WBP_SaveResetSucceeded / WBP_SaveResetFailed : 確認と結果のダイアログ（WBP_LobbyExitConfirmation_CRT を元に作る）。
- BP_PC_Title          : 上の4つのWidgetを設定する。

何度実行しても同じ結果になる。エディタを閉じてから、setup_title_screen.py の後に実行する。
配置・文言・色はこのファイルの定数にある。エディタで直接調整した場合、再実行するとその変更は上書きされる。
"""
import os
import sys

import unreal

sys.path.insert(0, os.path.join(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir()), 'SourceArt/CRTUI/Scripts'))
import crt_common as C  # noqa: E402

L = unreal.BoarUIAuthoringLibrary
V = unreal.SlateVisibility
SIGNAL = unreal.BoarCRTSignal
H = unreal.HorizontalAlignment
VA = unreal.VerticalAlignment

W = '/Game/REBoarGetch/BP/Widget/'
PC_TITLE = '/Game/REBoarGetch/BP/Title/BP_PC_Title'
TEXTURES = ['T_CRT_OptionsButton', 'T_CRT_OptionsButtonSelected', 'T_CRT_IconMusic', 'T_CRT_IconSpeaker', 'T_CRT_IconTrash', 'T_CRT_IconWarning', 'T_CRT_IconCheck']

# ---- 色（リニア値）。通常はシアン、注意は赤を項目の中だけに使う。選択中のアンバーは共通の枠（WBP_CRTListFrame / WBP_CRTMenuEntry）が付ける。
WHITE = (0.94, 0.98, 1.0, 1.0)
LABEL = (0.62, 0.9, 1.0, 1.0)
CYAN = (0.25, 0.85, 1.0, 1.0)
DANGER = (1.0, 0.32, 0.24, 1.0)
DANGER_SELECTED = (1.0, 0.5, 0.38, 1.0)
BACKDROP = (0.004, 0.012, 0.03, 0.6)  # ダイアログの背景を沈める色

# ---- 配置（1920×1080基準）。CRTの湾曲で黒くなる画面端（右端で約50px、上端で約30px）より内側に置く。
BUTTON_SIZE = 72
EDGE_RIGHT = 92                 # 画面右端からボタン・パネルの右端まで
BUTTON_TOP = 62
PANEL_TOP = BUTTON_TOP + BUTTON_SIZE + 4
PANEL = (420, 296)
ROW_X, ROW_WIDTH = 22, 376      # 行の枠は外側12pxが発光の余白
VOLUME_ROWS = [                 # (キー, 見出し, アイコン, 行の上端)
    ('BGM', 'BGM', 'T_CRT_IconMusic', 20),
    ('SE', 'SE', 'T_CRT_IconSpeaker', 108),
]
VOLUME_ROW_HEIGHT = 100
RESET_TOP, RESET_HEIGHT = 196, 76
ICON_SIZE = 26

# ---- 開閉Animation（(秒, 値) のKey列）。閉じるときは逆再生する。ボタンのある右上を支点に広がる。
REVEAL_OPACITY = [(0.0, 0.0), (0.14, 1.0)]
REVEAL_SCALE = [(0.0, 0.88), (0.14, 1.0)]

# ---- CRT（共通のOverlay・信号演出・発光に掛ける倍率。強さそのものは Project Settings > Boar CRT UI）
PANEL_CRT_INTENSITY = 0.8
PANEL_SIGNAL_DURATION, PANEL_SIGNAL_DISTORTION = 0.45, 0.4  # 何度も開くので短く、文字が読めるよう弱く
NOTICE_SIGNAL_DURATION, NOTICE_SIGNAL_DISTORTION = 0.6, 0.6  # 確認・失敗のダイアログ
SUCCESS_SIGNAL_DURATION = 2.4   # 成功は信号を乱さず、金色の光の走査を見せる

# ---- ダイアログ
DIALOG = (760, 500)
DIALOG_BUTTON_SIZE = (420, 88)  # WBP_CRTMenuEntryの枠の大きさ


def tex(name):
    return unreal.load_asset(C.TEX_DST + '/' + name)


def cls(name):
    c = unreal.load_class(None, W + name + '.' + name + '_C')
    if c is None:
        raise C.SetupError('class not found: ' + name)
    return c


def brush(resource=None, size=(0, 0), tint=(1, 1, 1, 1), tiling=None):
    b = unreal.SlateBrush()
    if resource is None:
        b.set_editor_property('draw_as', unreal.SlateBrushDrawType.NO_DRAW_TYPE)
        return b
    b.set_editor_property('draw_as', unreal.SlateBrushDrawType.IMAGE)
    b.set_editor_property('resource_object', resource)
    b.set_editor_property('image_size', C.vec(*size))
    b.set_editor_property('tint_color', unreal.SlateColor(unreal.LinearColor(*tint)))
    if tiling is not None:
        b.set_editor_property('tiling', tiling)
    return b


def button_style(button, normal, selected):
    """通常とホバー・押下の絵だけを持つボタンにする。音はフォーカス移動・決定の処理が共通SEで鳴らすので、Slateの音は付けない。"""
    style = button.get_editor_property('widget_style')
    for state, b in (('normal', normal), ('hovered', selected), ('pressed', selected), ('disabled', normal)):
        style.set_editor_property(state, b)
    style.set_editor_property('normal_padding', unreal.Margin(0, 0, 0, 0))
    style.set_editor_property('pressed_padding', unreal.Margin(0, 0, 0, 0))
    button.set_editor_property('widget_style', style)


def slot_fill(w, padding=(0, 0, 0, 0), halign=H.H_ALIGN_FILL, valign=VA.V_ALIGN_FILL):
    slot = w.get_editor_property('slot')
    slot.set_editor_property('padding', unreal.Margin(*padding))
    slot.set_editor_property('horizontal_alignment', halign)
    slot.set_editor_property('vertical_alignment', valign)


def icon(wbp, name, parent, texture, size, color, pos=None):
    img = C.widget(wbp, unreal.Image, name, parent, pos, (size, size) if pos is not None else None)
    C.set_brush(img, tex(texture), (size, size))
    img.set_color_and_opacity(unreal.LinearColor(*color))
    img.set_visibility(V.HIT_TEST_INVISIBLE)
    return img


def label(wbp, name, parent, value, size, color, face, justify, pos=None, box=None):
    t = C.widget(wbp, unreal.TextBlock, name, parent, pos, box)
    C.text(wbp, name, value, size, color, face, justify, shadow=True)
    t.set_visibility(V.HIT_TEST_INVISIBLE)
    return t


def danger_entry(wbp, entry):
    """削除に関わる項目のラベルを、選択中かどうかによらず赤系にする（文字色は共通の枠が選択状態に合わせて付ける）。"""
    e = C.find(wbp, entry)
    e.set_editor_property('normal_label_color', unreal.LinearColor(*DANGER))
    e.set_editor_property('selected_label_color', unreal.LinearColor(*DANGER_SELECTED))
    e.set_editor_property('normal_label_opacity', 1.0)


def tagged_glow(wbp, name, parent, material, mask, tag, duration, padding=(0, 0, 0, 0), box_margin=None):
    """C++が送るタグに合わせて光る、共通の発光。"""
    g = C.glow(wbp, name, parent, None, None, C.DST + '/' + material, duration_scale=duration, mask=tex(mask))
    C.set_brush(g, unreal.load_asset(C.DST + '/' + material), (96, 96), box_margin=box_margin)
    g.set_editor_property('feedback_tags', [tag])
    g.set_editor_property('feedback_signal', SIGNAL.FOCUS)
    slot_fill(g, padding)
    return g


def frame_row(wbp, content, entry, y, height):
    """contentを施設共通の枠（選択中はアンバー）で包む。"""
    if L.find_blueprint_widget(wbp, entry) is None:
        C.layout(wbp, content, (ROW_X, y), (ROW_WIDTH, height))
        if not L.wrap_widget_in_user_widget(wbp, content, cls('WBP_CRTListFrame'), entry, 'ActionContent'):
            raise C.SetupError('frame failed: ' + entry)
    C.layout(wbp, entry, (ROW_X, y), (ROW_WIDTH, height))


# ---------------------------------------------------------------- 右上のボタン
def setup_title_button():
    wbp = unreal.load_asset(W + 'WBP_Title')
    button = C.widget(wbp, unreal.Button, 'OptionsButton', 'TitleCanvas', var=True)
    size = (BUTTON_SIZE, BUTTON_SIZE)
    button_style(button, brush(tex('T_CRT_OptionsButton'), size), brush(tex('T_CRT_OptionsButtonSelected'), size))
    # Focusを受けると、決定キーがPRESS STARTではなくこのボタンへ入ってしまう。
    button.set_editor_property('is_focusable', False)
    C.anchors(wbp, 'OptionsButton', (1, 0), (1, 0), (1, 0))
    C.layout(wbp, 'OptionsButton', (-EDGE_RIGHT, BUTTON_TOP), size)
    content = C.widget(wbp, unreal.Overlay, 'OptionsButtonCRT', 'OptionsButton')
    content.set_visibility(V.HIT_TEST_INVISIBLE)
    slot_fill(content)
    slot_fill(C.overlay(wbp, 'OptionsButtonCRTOverlay', 'OptionsButtonCRT', None, None, mask=tex('T_CRT_OptionsButton'), intensity=PANEL_CRT_INTENSITY))
    tagged_glow(wbp, 'OptionsButtonGlow', 'OptionsButtonCRT', 'MI_UI_CRT_Glow_MenuFocus', 'T_CRT_OptionsButtonSelected', 'Select', 1.0)
    L.set_child_order(wbp, 'OptionsButton', 99)
    # 開始入力はControllerが受けるので、ボタン以外はこれまでどおり入力を通す。
    C.find(wbp, 'TitleSafeZone').set_visibility(V.SELF_HIT_TEST_INVISIBLE)
    C.compile_and_save(wbp)


# ---------------------------------------------------------------- オプションパネル
def volume_row(wbp, key, caption, icon_texture, y):
    track = key + 'Track'
    # 2回目以降は枠の中へ移っているので、作り直さない。
    if L.find_blueprint_widget(wbp, track) is None:
        C.widget(wbp, unreal.Overlay, track, 'OptionsPanel')
    bar = C.widget(wbp, unreal.ProgressBar, key + 'Fill', track)
    slot_fill(bar, (33, 56, 33, 22))
    style = bar.get_editor_property('widget_style')
    segment = tex('T_CRT_SliderSegment')
    style.set_editor_property('background_image', brush(segment, (12, 22), (0.16, 0.42, 0.55, 0.45), unreal.SlateBrushTileType.HORIZONTAL))
    style.set_editor_property('fill_image', brush(segment, (12, 22), (1, 1, 1, 1), unreal.SlateBrushTileType.HORIZONTAL))
    style.set_editor_property('marquee_image', brush())
    bar.set_editor_property('widget_style', style)
    bar.set_editor_property('fill_color_and_opacity', unreal.LinearColor(*CYAN))
    bar.set_editor_property('percent', 1.0)
    bar.set_visibility(V.HIT_TEST_INVISIBLE)

    slider = C.widget(wbp, unreal.Slider, 'Slider_' + key, track, var=True)
    slot_fill(slider, (24, 48, 24, 12))
    sstyle = slider.get_editor_property('widget_style')
    for state in ('normal_bar_image', 'hovered_bar_image', 'disabled_bar_image'):
        sstyle.set_editor_property(state, brush())
    for state in ('normal_thumb_image', 'hovered_thumb_image', 'disabled_thumb_image'):
        sstyle.set_editor_property(state, brush(tex('T_CRT_SliderThumb'), (18, 40)))
    slider.set_editor_property('widget_style', sstyle)
    slider.set_editor_property('slider_handle_color', unreal.LinearColor(0.35, 0.88, 1.0, 1.0))
    slider.set_editor_property('indent_handle', True)
    slider.set_editor_property('value', 1.0)
    # 決定キーを押さなくても、選んだだけで左右キーから調整できるようにする。
    slider.set_editor_property('requires_controller_lock', False)
    slider.set_editor_property('is_focusable', True)

    # 動かした行だけを光らせる（共用の設定画面のC++が「Change.BGM」「Change.SE」を送る）。
    tagged_glow(wbp, key + 'ChangeGlow', track, 'MI_UI_CRT_Glow_SSScan', 'T_CRT_ListGlowMask', 'Change.' + key, 0.7, (-12, -12, -12, -12), 0.4)

    icon(wbp, key + 'Icon', 'OptionsPanel', icon_texture, ICON_SIZE, LABEL, (ROW_X + 30, y + 20))
    label(wbp, key + 'Label', 'OptionsPanel', caption, 18, WHITE, 'ExtraBold', C.LEFT, (ROW_X + 66, y + 19), (140, 30))
    label(wbp, 'Text_%sValue' % key, 'OptionsPanel', '100', 20, WHITE, 'dela', C.RIGHT, (ROW_X + 210, y + 17), (106, 34))
    label(wbp, key + 'Percent', 'OptionsPanel', '%', 14, LABEL, 'ExtraBold', C.LEFT, (ROW_X + 322, y + 24), (30, 26))


def reset_row(wbp):
    if L.find_blueprint_widget(wbp, 'ResetButton') is None:
        C.widget(wbp, unreal.Button, 'ResetButton', 'OptionsPanel', var=True)
    button_style(C.find(wbp, 'ResetButton'), brush(), brush())
    row = C.widget(wbp, unreal.HorizontalBox, 'ResetContent', 'ResetButton')
    slot_fill(row, (30, 0, 0, 0), H.H_ALIGN_LEFT, VA.V_ALIGN_CENTER)
    row.set_visibility(V.HIT_TEST_INVISIBLE)
    slot_fill(icon(wbp, 'ResetIcon', 'ResetContent', 'T_CRT_IconTrash', ICON_SIZE, DANGER), (0, 0, 10, 0), H.H_ALIGN_CENTER, VA.V_ALIGN_CENTER)
    slot_fill(label(wbp, 'ResetLabel', 'ResetContent', 'セーブリセット', 18, DANGER, 'ExtraBold', C.LEFT), (0, 0, 0, 0), H.H_ALIGN_LEFT, VA.V_ALIGN_CENTER)


def setup_options():
    name = 'WBP_TitleOptions'
    if not C.E.does_asset_exist(W + name):
        factory = unreal.WidgetBlueprintFactory()
        factory.set_editor_property('parent_class', unreal.BoarTitleOptionsWidget)
        C.TOOLS.create_asset(name, W[:-1], unreal.WidgetBlueprint, factory)
    wbp = unreal.load_asset(W + name)
    C.widget(wbp, unreal.SafeZone, 'SafeArea', None).set_visibility(V.SELF_HIT_TEST_INVISIBLE)
    C.widget(wbp, unreal.CanvasPanel, 'ScreenCanvas', 'SafeArea').set_visibility(V.SELF_HIT_TEST_INVISIBLE)
    panel = C.widget(wbp, unreal.CanvasPanel, 'OptionsPanel', 'ScreenCanvas')
    # 開くときの信号演出のため、パネルを共通のCRT Screenで包む。通常時は子を直接描くので、Render Targetは使わない。
    C.screen(wbp, 'OptionsPanel', 'PanelScreen', duration=PANEL_SIGNAL_DURATION, distortion=PANEL_SIGNAL_DISTORTION)
    C.anchors(wbp, 'PanelScreen', (1, 0), (1, 0), (1, 0))
    C.layout(wbp, 'PanelScreen', (-EDGE_RIGHT, PANEL_TOP), PANEL)
    panel.set_editor_property('render_transform_pivot', unreal.Vector2D(1.0, 0.0))
    # 背景はクリックを受け止め、パネルの隙間を押してもゲーム画面へFocusが移らないようにする。
    back = C.widget(wbp, unreal.Image, 'PanelBack', 'OptionsPanel', (0, 0), PANEL)
    C.set_brush(back, tex('T_CRT_TerminalPanel'), (240, 240), box_margin=0.2)
    back.set_color_and_opacity(unreal.LinearColor(1, 1, 1, 0.97))
    back.set_visibility(V.VISIBLE)
    for row in VOLUME_ROWS:
        volume_row(wbp, *row)
    reset_row(wbp)
    C.overlay(wbp, 'OptionsCRTOverlay', 'OptionsPanel', (0, 0), PANEL, mask=tex('T_CRT_TerminalPanel'), intensity=PANEL_CRT_INTENSITY)
    for key, _caption, _icon, y in VOLUME_ROWS:
        frame_row(wbp, key + 'Track', key + 'Entry', y, VOLUME_ROW_HEIGHT)
    frame_row(wbp, 'ResetButton', 'ResetEntry', RESET_TOP, RESET_HEIGHT)
    danger_entry(wbp, 'ResetEntry')
    L.set_child_order(wbp, 'OptionsCRTOverlay', 99)  # 走査線は常に最前面
    if not L.ensure_keyed_animation(wbp, 'PanelReveal', 'OptionsPanel',
                                    [unreal.Vector2D(*k) for k in REVEAL_OPACITY], [unreal.Vector2D(*k) for k in REVEAL_SCALE]):
        raise C.SetupError('animation failed: PanelReveal')
    C.compile_and_save(wbp)
    d = C.cdo(wbp)
    for prop, value in (('bgm_slider_name', 'Slider_BGM'), ('se_slider_name', 'Slider_SE'), ('bgm_value_text_name', 'Text_BGMValue'),
                        ('se_value_text_name', 'Text_SEValue'), ('bgm_fill_bar_name', 'BGMFill'), ('se_fill_bar_name', 'SEFill')):
        d.set_editor_property(prop, value)
    C.compile_and_save(wbp)
    unreal.log_warning('[TitleOptions] panel:\n' + L.describe_widget_blueprint(wbp))


# ---------------------------------------------------------------- 確認・結果のダイアログ
def setup_dialog(name, heading, detail, detail_color, icon_texture, icon_color, decline, confirm=None, success=False):
    """declineは初期フォーカスになる否定側のボタン。confirmが無ければ、そのボタンだけの通知にする。successは成功の演出にする。"""
    wbp = C.duplicate(W + 'WBP_LobbyExitConfirmation_CRT', W + name)
    backdrop = C.widget(wbp, unreal.Image, 'Backdrop', 'ScreenCanvas')
    C.anchors(wbp, 'Backdrop', (0, 0), (1, 1))
    C.layout(wbp, 'Backdrop', (0, 0), (0, 0))
    backdrop.set_color_and_opacity(unreal.LinearColor(*BACKDROP))
    backdrop.set_visibility(V.VISIBLE)  # 背後のボタン・スライダーへクリックを通さない
    L.set_child_order(wbp, 'Backdrop', 0)

    C.layout(wbp, 'ConfirmScreen', (0, 0), DIALOG)
    C.layout(wbp, 'HoloPanel', (0, 0), DIALOG)
    C.layout(wbp, 'ConfirmCRTOverlay', (0, 0), DIALOG)
    icon(wbp, 'WarningIcon', 'ConfirmationPanel', icon_texture, 52, icon_color, (62, 52))
    C.text(wbp, 'Heading', heading, 24, WHITE, 'dela', C.LEFT, pos=(130, 60), box=(580, 44))
    C.text(wbp, 'Warning', detail, 19, detail_color, 'ExtraBold', C.LEFT, shadow=False, pos=(130, 116), box=(580, 34))
    if L.find_blueprint_widget(wbp, 'Question') is not None and not L.remove_widget(wbp, 'Question'):
        raise C.SetupError('remove failed: Question')

    x = (DIALOG[0] - DIALOG_BUTTON_SIZE[0]) // 2
    C.text(wbp, 'NoLabel', decline, 22, WHITE, 'ExtraBold', C.CENTER)
    if confirm is not None:
        C.layout(wbp, 'NoEntry', (x, 186), DIALOG_BUTTON_SIZE)
        C.layout(wbp, 'YesEntry', (x, 284), DIALOG_BUTTON_SIZE)
        C.text(wbp, 'YesLabel', confirm, 22, DANGER, 'ExtraBold', C.CENTER)
        danger_entry(wbp, 'YesEntry')
    else:
        C.layout(wbp, 'NoEntry', (x, 236), DIALOG_BUTTON_SIZE)
        if L.find_blueprint_widget(wbp, 'YesEntry') is not None and not L.remove_widget(wbp, 'YesEntry'):
            raise C.SetupError('remove failed: YesEntry')
    C.text(wbp, 'Guide', '選択して決定 / 戻る操作で%s' % ('キャンセル' if confirm else '閉じる'), 15, LABEL, 'Medium', C.CENTER, shadow=False,
           pos=(64, 404), box=(DIALOG[0] - 128, 28))
    # 信号演出に合わせた発光。注意・失敗は印だけを赤く、成功はパネル全体に金色の光を通す。
    if success:
        C.glow(wbp, 'NoticeGlow', 'ConfirmationPanel', (0, 0), DIALOG, C.DST + '/MI_UI_CRT_Glow_Unlock', with_screen=True, mask=tex('T_CRT_TerminalPanel'))
        C.screen(wbp, 'ConfirmationPanel', 'ConfirmScreen', show=SIGNAL.FOCUS, duration=SUCCESS_SIGNAL_DURATION, distortion=0.0)
    else:
        C.glow(wbp, 'NoticeGlow', 'ConfirmationPanel', (62, 52), (52, 52), C.DST + '/MI_UI_CRT_Glow_Warning', with_screen=True, mask=tex(icon_texture))
        C.screen(wbp, 'ConfirmationPanel', 'ConfirmScreen', show=SIGNAL.WARNING, duration=NOTICE_SIGNAL_DURATION, distortion=NOTICE_SIGNAL_DISTORTION)
    L.set_child_order(wbp, 'ConfirmCRTOverlay', 99)
    C.compile_and_save(wbp)
    if confirm is None:
        C.cdo(wbp).set_editor_property('yes_button_name', 'None')
        C.compile_and_save(wbp)
    unreal.log_warning('[TitleOptions] %s:\n%s' % (name, L.describe_widget_blueprint(wbp)))


def setup_controller():
    pc = unreal.load_asset(PC_TITLE)
    d = C.cdo(pc)
    for prop, name in (('options_widget_class', 'WBP_TitleOptions'), ('reset_confirm_widget_class', 'WBP_SaveResetConfirm'),
                       ('reset_succeeded_widget_class', 'WBP_SaveResetSucceeded'), ('reset_failed_widget_class', 'WBP_SaveResetFailed')):
        d.set_editor_property(prop, cls(name))
    C.compile_and_save(pc)


def main():
    if not all(C.import_textures(TEXTURES).values()):
        raise C.SetupError('texture save failed')
    setup_title_button()
    setup_options()
    setup_dialog('WBP_SaveResetConfirm', '本当にセーブデータを削除しますか？', '削除したデータは元に戻せません。', DANGER, 'T_CRT_IconWarning', DANGER, 'キャンセル', '削除する')
    setup_dialog('WBP_SaveResetSucceeded', 'セーブデータを削除しました', '初めて遊ぶときの状態に戻りました。', LABEL, 'T_CRT_IconCheck', CYAN, 'OK', success=True)
    setup_dialog('WBP_SaveResetFailed', 'セーブデータを削除できませんでした', 'データは変更されていません。', DANGER, 'T_CRT_IconWarning', DANGER, 'OK')
    setup_controller()
    unreal.log_warning('[TitleOptions] COMPLETE setup')


main()
