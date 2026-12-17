"""CRT UI Phase C-4：設定画面の新画面を作成し、設定画面とステージ中Pauseの装備画面を新画面へ切り替えます。何度実行しても同じ結果になります。

  node SourceArt/CRTUI/build_textures.js
  bash Plugins/ActionCameraFramework/Scripts/RunEditorPython.sh SourceArt/CRTUI/Scripts/setup_crt_settings.py
  （エディタを閉じた状態で、setup_crt_facility.py の後に実行。装備画面のEquipGlow・展示カードの写真欄は setup_crt_facility.py が作ります）

作成・変更するもの（旧Widgetは変更しません。比較用に残し、Boar.UI.LegacyScreens 1 で開けます）
  WBP_Settings_CRT          研究端末のシステム設定画面（BGM・SE音量と戻るだけ。項目の意味・保存の仕様は旧画面と同じ）
  BP_PC_Title / BP_PC_Lobby / BP_BoarPlayerController  設定画面を新画面へ、ステージ中の装備画面を新画面へ
結果は Saved/Verification/CRTUI/setup_settings_result.json。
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
SIGNAL = unreal.BoarCRTSignal
WHITE = (0.94, 0.98, 1.0, 1.0)
LABEL = (0.62, 0.9, 1.0, 1.0)
SUB = (0.55, 0.8, 0.92, 1.0)
CYAN = (0.25, 0.85, 1.0, 1.0)
NEW_TEXTURES = ['T_CRT_SliderSegment', 'T_CRT_SliderThumb']
PANEL = (640, 620)


def tex(name):
    return unreal.load_asset(C.TEX_DST + '/' + name)


def cls(name):
    return unreal.load_class(None, W + name + '.' + name + '_C')


def overlay_child(wbp, widget_cls, name, parent, padding=(0, 0, 0, 0), halign=None, valign=None):
    w = C.widget(wbp, widget_cls, name, parent)
    slot = w.get_editor_property('slot')
    slot.set_editor_property('padding', unreal.Margin(*padding))
    slot.set_editor_property('horizontal_alignment', halign or unreal.HorizontalAlignment.H_ALIGN_FILL)
    slot.set_editor_property('vertical_alignment', valign or unreal.VerticalAlignment.V_ALIGN_FILL)
    return w


def brush(resource, size, tint=(1, 1, 1, 1), tiling=None, draw_as=None):
    b = unreal.SlateBrush()
    b.set_editor_property('resource_object', resource)
    b.set_editor_property('image_size', C.vec(*size))
    b.set_editor_property('tint_color', unreal.SlateColor(unreal.LinearColor(*tint)))
    b.set_editor_property('draw_as', draw_as or unreal.SlateBrushDrawType.IMAGE)
    if tiling is not None:
        b.set_editor_property('tiling', tiling)
    return b


def no_draw():
    b = unreal.SlateBrush()
    b.set_editor_property('draw_as', unreal.SlateBrushDrawType.NO_DRAW_TYPE)
    return b


# ---------------------------------------------------------------- 設定画面
def volume_row(wbp, key, frame_class, y):
    """音量1行：施設共通の枠に、目盛りのある量のバー（表示のみ）とつまみ（操作）を重ねる。"""
    frame, slider_name, track, fill = key + 'Frame', 'Slider_' + key, key + 'Track', key + 'Fill'
    if C.L.find_blueprint_widget(wbp, key + 'Entry') is None:
        if not C.L.replace_user_widget(wbp, frame, frame_class, key + 'Entry'):
            raise C.SetupError('row frame replace failed: ' + frame)
    C.layout(wbp, key + 'Entry', (72, y), (496, 104))
    # つまみと量のバーを同じOverlayに入れ、左右の端（つまみの半幅ぶんの内側）を揃える。
    if C.L.find_blueprint_widget(wbp, track) is None:
        if not C.L.wrap_widget(wbp, slider_name, unreal.Overlay, track, False):
            raise C.SetupError('wrap slider failed: ' + slider_name)
    bar = overlay_child(wbp, unreal.ProgressBar, fill, track, padding=(37, 58, 37, 24))
    C.L.set_child_order(wbp, fill, 0)
    style = bar.get_editor_property('widget_style')
    seg = tex('T_CRT_SliderSegment')
    style.set_editor_property('background_image', brush(seg, (12, 22), (0.16, 0.42, 0.55, 0.45), unreal.SlateBrushTileType.HORIZONTAL))
    style.set_editor_property('fill_image', brush(seg, (12, 22), (1, 1, 1, 1), unreal.SlateBrushTileType.HORIZONTAL))
    style.set_editor_property('marquee_image', no_draw())
    bar.set_editor_property('widget_style', style)
    bar.set_editor_property('fill_color_and_opacity', unreal.LinearColor(*CYAN))
    bar.set_editor_property('percent', 0.8)
    bar.set_visibility(unreal.SlateVisibility.HIT_TEST_INVISIBLE)
    slider = C.find(wbp, slider_name)
    slider_slot = slider.get_editor_property('slot')
    slider_slot.set_editor_property('padding', unreal.Margin(28, 50, 28, 16))
    slider_slot.set_editor_property('horizontal_alignment', unreal.HorizontalAlignment.H_ALIGN_FILL)
    slider_slot.set_editor_property('vertical_alignment', unreal.VerticalAlignment.V_ALIGN_FILL)
    sstyle = slider.get_editor_property('widget_style')
    for state in ('normal_bar_image', 'hovered_bar_image', 'disabled_bar_image'):
        sstyle.set_editor_property(state, no_draw())
    thumb = tex('T_CRT_SliderThumb')
    for state in ('normal_thumb_image', 'hovered_thumb_image', 'disabled_thumb_image'):
        sstyle.set_editor_property(state, brush(thumb, (18, 40)))
    slider.set_editor_property('widget_style', sstyle)
    slider.set_editor_property('slider_handle_color', unreal.LinearColor(0.35, 0.88, 1.0, 1.0))
    slider.set_editor_property('indent_handle', True)
    # 変えた行だけ光らせる（C++が「Change.BGM」「Change.SE」を送る）。
    g = overlay_child(wbp, unreal.BoarCRTImage, key + 'ChangeGlow', track, padding=(-12, -12, -12, -12))
    g.set_editor_property('use_level_overlay_material', False)
    g.set_editor_property('pulse_parameter_name', 'Pulse')
    g.set_editor_property('collapse_when_idle', True)
    g.set_editor_property('glow_duration_scale', 0.7)
    g.set_editor_property('mask_texture', tex('T_CRT_ListGlowMask'))
    g.set_editor_property('feedback_tags', ['Change.' + key])
    g.set_editor_property('feedback_signal', SIGNAL.FOCUS)
    C.set_brush(g, unreal.load_asset(C.DST + '/MI_UI_CRT_Glow_SSScan'), (96, 96), box_margin=0.4)
    g.set_visibility(unreal.SlateVisibility.COLLAPSED)
    return fill


def build_settings(frame_class):
    wbp = C.duplicate(W + 'WBP_Settings', W + 'WBP_Settings_CRT')
    if C.L.find_blueprint_widget(wbp, 'SettingsScreen') is None:  # 2回目以降はCRT Screenの中にあり、大きさはScreen側で決める
        C.layout(wbp, 'SettingsPanel', (0, 0), PANEL)
    img = C.find(wbp, 'HoloPanel')
    C.set_brush(img, tex('T_CRT_TerminalPanel'), (320, 320), box_margin=0.2)
    img.set_color_and_opacity(unreal.LinearColor(1, 1, 1, 0.97))
    C.layout(wbp, 'HoloPanel', (0, 0), PANEL)
    # Pauseと同じ並び：小さな英字の見出し → 大見出し → 項目 → 操作の案内。
    C.text(wbp, 'Caption', 'SYSTEM SETTINGS / AUDIO', 13, LABEL, 'ExtraBold', C.LEFT, shadow=False, pos=(72, 50), box=(496, 20))
    C.text(wbp, 'Heading', None, 34, WHITE, 'dela', C.LEFT, pos=(68, 70), box=(500, 50))
    fills = {}
    for key, y in (('BGM', 146), ('SE', 270)):
        fills[key] = volume_row(wbp, key, frame_class, y)
        C.text(wbp, key + 'Label', None, 20, WHITE, 'ExtraBold', C.LEFT, shadow=True, pos=(100, y + 14), box=(240, 30))
        C.text(wbp, 'Text_%sValue' % key, None, 26, WHITE, 'dela', C.RIGHT, pos=(400, y + 8), box=(140, 40))
        # 文字は枠の上に重ねる（枠のUser Widgetより後ろの順番にする）。
        C.L.set_child_order(wbp, key + 'Label', 99)
        C.L.set_child_order(wbp, 'Text_%sValue' % key, 99)
    # 戻る：施設共通の枠。図鑑ボタンは旧画面と同じくC++が非表示にするので、枠ごと畳んで空の枠を見せない。
    if C.L.find_blueprint_widget(wbp, 'BackEntry') is None:
        if not C.L.replace_user_widget(wbp, 'BackFrame', frame_class, 'BackEntry'):
            raise C.SetupError('back replace failed')
    C.layout(wbp, 'BackEntry', (72, 412), (496, 60))
    C.text(wbp, 'BackLabel', None, 21, WHITE, 'ExtraBold', C.CENTER, shadow=True)
    C.find(wbp, 'EncyclopediaFrame').set_visibility(unreal.SlateVisibility.COLLAPSED)
    C.text(wbp, 'Guide', None, 15, SUB, 'Medium', C.LEFT, shadow=False, pos=(72, 500), box=(496, 26))
    C.find(wbp, 'Guide').set_editor_property('auto_wrap_text', False)
    C.overlay(wbp, 'SettingsCRTOverlay', 'SettingsPanel', (0, 0), PANEL, mask=tex('T_CRT_TerminalPanel'), intensity=0.8)
    C.L.set_child_order(wbp, 'SettingsCRTOverlay', 99)  # 走査線は常に最前面
    # 表示時の受信の乱れは約0.2秒（Transition 0.45秒 × 0.45）。入力は止めない。
    C.screen(wbp, 'SettingsPanel', 'SettingsScreen', show=SIGNAL.TRANSITION, duration=0.45, distortion=0.5)
    C.layout(wbp, 'SettingsScreen', (0, 0), PANEL)
    C.anchors(wbp, 'SettingsScreen', (0.5, 0.5), (0.5, 0.5), (0.5, 0.5))
    C.compile_and_save(wbp)
    d = C.cdo(wbp)
    d.set_editor_property('bgm_fill_bar_name', fills['BGM'])
    d.set_editor_property('se_fill_bar_name', fills['SE'])
    C.compile_and_save(wbp)


# ---------------------------------------------------------------- PlayerController
def wire_controllers():
    settings = cls('WBP_Settings_CRT')
    for path in ('/Game/REBoarGetch/BP/Title/BP_PC_Title', '/Game/REBoarGetch/BP/Lobby/BP_PC_Lobby', '/Game/REBoarGetch/BP/Player/BP_BoarPlayerController'):
        bp = unreal.load_asset(path)
        d = C.cdo(bp)
        before = {p: str(d.get_editor_property(p).get_name() if d.get_editor_property(p) else None)
                  for p in ('settings_widget_class', 'loadout_widget_class')}
        d.set_editor_property('settings_widget_class', settings)
        if path.endswith('BP_BoarPlayerController'):
            # ステージ中のPauseの装備画面も施設と同じ端末にする（モードの制限はC++のPresenterが場面ごとに持つ）。
            d.set_editor_property('loadout_widget_class', cls('WBP_GadgetLoadout_CRT'))
        OUT.setdefault('pc', {})[path] = {'before': before, 'after': {
            p: str(d.get_editor_property(p).get_name() if d.get_editor_property(p) else None)
            for p in ('settings_widget_class', 'loadout_widget_class')}}
        if not C.E.save_loaded_asset(bp, False):
            raise C.SetupError('save failed: ' + path)


def main():
    OUT['textures'] = C.import_textures(NEW_TEXTURES)
    frame = cls('WBP_CRTListFrame')
    build_settings(frame)
    wire_controllers()
    for name in ('WBP_Settings_CRT',):
        OUT.setdefault('trees', {})[name] = C.L.describe_widget_blueprint(unreal.load_asset(W + name))


try:
    main()
except Exception:
    OUT['errors'].append(traceback.format_exc())
    unreal.log_error(OUT['errors'][-1])
finally:
    out = C.ROOT / 'Saved/Verification/CRTUI/setup_settings_result.json'
    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_text(json.dumps(OUT, ensure_ascii=False, indent=1), encoding='utf-8')
    unreal.log_warning('[CRTSettings] COMPLETE errors=%d' % len(OUT['errors']))
