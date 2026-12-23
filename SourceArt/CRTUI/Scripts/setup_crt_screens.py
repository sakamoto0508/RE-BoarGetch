"""CRT UI Phase C-1：Pause・Lobby確認・Result・GameOverの新画面を作成・更新します。何度実行しても同じ結果になります。

  node SourceArt/CRTUI/build_textures.js
  bash Plugins/ActionCameraFramework/Scripts/RunEditorPython.sh SourceArt/CRTUI/Scripts/setup_crt_screens.py
  （エディタを閉じた状態で実行）

旧画面（WBP_PauseMenu / WBP_LobbyExitConfirmation / WBP_Result / WBP_ResultBoarCard / WBP_GameOver）は変更せず、
複製した *_CRT を作り直します。BP_BoarPlayerControllerは新画面を参照し、旧画面は DefaultGame.ini の
LegacyScreenClasses から Boar.UI.LegacyScreens 1 で開けます。結果は Saved/Verification/CRTUI/setup_screens_result.json。
"""
import json
import sys
import pathlib
import traceback
import unreal

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
from crt_common import *  # noqa: E402,F401,F403
import crt_common as C  # noqa: E402

W = '/Game/REBoarGetch/BP/Widget/'
OUT = {'errors': []}
SIGNAL = unreal.BoarCRTSignal
WHITE = (1.0, 1.0, 1.0, 1.0)
LABEL = (0.62, 0.93, 1.0, 1.0)
SUB = (0.55, 0.8, 0.92, 1.0)
CAUTION = (1.0, 0.68, 0.32, 1.0)
GLOW = C.DST + '/M_UI_CRT_Glow'
NEW_TEXTURES = ['T_CRT_TerminalPanel', 'T_CRT_MenuButton', 'T_CRT_MenuButtonSelected', 'T_CRT_MenuButtonGlowMask', 'T_CRT_RowGlowMask']


def build_materials():
    C.make_mi('MI_UI_CRT_Glow_MenuFocus', GLOW, vectors={'GlowColor': (1.0, 0.64, 0.10, 1.0)},
              scalars={'GlowIntensity': 1.2, 'BaseGlow': 0.3, 'SweepWidth': 0.10},
              textures={'Mask': C.TEX_DST + '/T_CRT_MenuButtonGlowMask'})
    C.make_mi('MI_UI_CRT_Glow_ResultRow', GLOW, vectors={'GlowColor': (1.0, 0.78, 0.30, 1.0)},
              scalars={'GlowIntensity': 0.55, 'BaseGlow': 0.15, 'SweepWidth': 0.14},
              textures={'Mask': C.TEX_DST + '/T_CRT_RowGlowMask'})
    C.make_mi('MI_UI_CRT_Glow_NewTag', GLOW, vectors={'GlowColor': (1.0, 0.80, 0.30, 1.0)},
              scalars={'GlowIntensity': 0.45, 'BaseGlow': 0.2, 'SweepWidth': 0.2},
              textures={'Mask': '/Game/REBoarGetch/UI/Result/T_Result_NewTag'})
    C.make_mi('MI_UI_CRT_Glow_GameOverTitle', GLOW, vectors={'GlowColor': (1.0, 0.22, 0.10, 1.0)},
              scalars={'GlowIntensity': 0.7, 'BaseGlow': 0.4, 'SweepWidth': 0.16},
              textures={'Mask': '/Game/REBoarGetch/UI/GameOver/T_GameOver_Title'})
    C.make_mi('MI_UI_CRT_Glow_GameOverChoice', GLOW, vectors={'GlowColor': (1.0, 0.62, 0.08, 1.0)},
              scalars={'GlowIntensity': 1.0, 'BaseGlow': 0.25, 'SweepWidth': 0.10},
              textures={'Mask': '/Game/REBoarGetch/UI/GameOver/T_GameOver_ButtonSelected'})


# ---------------------------------------------------------------- 共通部品：CRTメニュー項目
def build_menu_entry():
    path = W + 'WBP_CRTMenuEntry'
    if not C.E.does_asset_exist(path):
        factory = unreal.WidgetBlueprintFactory()
        factory.set_editor_property('parent_class', unreal.BoarCRTMenuEntry)
        C.TOOLS.create_asset('WBP_CRTMenuEntry', W[:-1], unreal.WidgetBlueprint, factory)
    wbp = unreal.load_asset(path)
    C.widget(wbp, unreal.CanvasPanel, 'EntryRoot', None)
    # 枠と発光は外側24pxの余白を含むTexture（468x136）。ボタンは420x88の領域に入れる。
    frame = C.widget(wbp, unreal.Image, 'Frame', 'EntryRoot', (-24, -24), (468, 136))
    C.set_brush(frame, unreal.load_asset(C.TEX_DST + '/T_CRT_MenuButton'), (468, 136))
    frame.set_visibility(unreal.SlateVisibility.HIT_TEST_INVISIBLE)
    C.widget(wbp, unreal.NamedSlot, 'ActionContent', 'EntryRoot', (0, 0), (420, 88))
    C.anchors(wbp, 'ActionContent', (0, 0), (1, 1))
    C.layout(wbp, 'ActionContent', (0, 0), (0, 0))
    C.glow(wbp, 'FocusGlow', 'EntryRoot', (-24, -24), (468, 136), C.DST + '/MI_UI_CRT_Glow_MenuFocus')
    C.compile_and_save(wbp)
    d = C.cdo(wbp)
    d.set_editor_property('normal_frame_texture', unreal.load_asset(C.TEX_DST + '/T_CRT_MenuButton'))
    d.set_editor_property('selected_frame_texture', unreal.load_asset(C.TEX_DST + '/T_CRT_MenuButtonSelected'))
    C.compile_and_save(wbp)
    return unreal.load_class(None, path + '.WBP_CRTMenuEntry_C')


def restyle_entries(wbp, frames, entry_class):
    for frame, entry, label in frames:
        if not C.L.replace_user_widget(wbp, frame, entry_class, entry):
            raise C.SetupError('replace failed: ' + frame)
        C.text(wbp, label, None, 24, WHITE, 'ExtraBold', C.CENTER, shadow=True)


def terminal_panel(wbp, image_name, size):
    img = C.find(wbp, image_name)
    C.set_brush(img, unreal.load_asset(C.TEX_DST + '/T_CRT_TerminalPanel'), (320, 320), box_margin=0.2)
    img.set_render_opacity(1.0)
    img.set_color_and_opacity(unreal.LinearColor(1, 1, 1, 0.97))


# ---------------------------------------------------------------- Pause
def build_pause(entry_class):
    wbp = C.duplicate(W + 'WBP_PauseMenu', W + 'WBP_PauseMenu_CRT')
    # プレイ画面を少し沈めて端末に視線を集める（Pause中だけ表示される画面全体の減光）。
    dim = C.widget(wbp, unreal.Image, 'BackdropDim', 'ScreenCanvas')
    C.anchors(wbp, 'BackdropDim', (0, 0), (1, 1))
    C.layout(wbp, 'BackdropDim', (0, 0), (0, 0))
    dim.set_color_and_opacity(unreal.LinearColor(0.004, 0.012, 0.03, 0.42))
    dim.set_visibility(unreal.SlateVisibility.HIT_TEST_INVISIBLE)
    C.L.set_child_order(wbp, 'BackdropDim', 0)

    terminal_panel(wbp, 'HoloPanel', (640, 770))
    C.text(wbp, 'Heading', 'PAUSE', 44, WHITE, 'dela', C.LEFT, pos=(64, 40), box=(400, 66))
    C.text(wbp, 'Caption', None, 17, SUB, 'Medium', C.LEFT, shadow=False, pos=(68, 118), box=(500, 28))
    div = C.widget(wbp, unreal.Image, 'HeaderDivider', 'PausePanel', (60, 164), (520, 2))
    div.set_color_and_opacity(unreal.LinearColor(0.25, 0.85, 0.97, 0.35))
    div.set_visibility(unreal.SlateVisibility.HIT_TEST_INVISIBLE)
    restyle_entries(wbp, [('ResumeFrame', 'ResumeEntry', 'ResumeLabel'), ('LoadoutFrame', 'LoadoutEntry', 'LoadoutLabel'),
                          ('SettingsFrame', 'SettingsEntry', 'SettingsLabel'), ('LobbyFrame', 'LobbyEntry', 'LobbyLabel')], entry_class)
    C.text(wbp, 'ExitNote', None, 16, CAUTION, 'Medium', C.CENTER, shadow=False, pos=(64, 624), box=(512, 30))
    C.text(wbp, 'InputGuide', None, 15, SUB, 'Medium', C.CENTER, shadow=False, pos=(64, 684), box=(512, 28))

    C.overlay(wbp, 'PauseCRTOverlay', 'PausePanel', (0, 0), (640, 770),
              mask=unreal.load_asset(C.TEX_DST + '/T_CRT_TerminalPanel'), intensity=0.8)
    # 何度も開く画面なので信号の乱れは短く（約0.25秒）。入力は最初から受け付ける。
    C.screen(wbp, 'PausePanel', 'PauseScreen', show=SIGNAL.TRANSITION, duration=0.55, distortion=0.8)
    C.compile_and_save(wbp)
    return wbp


def build_confirmation(entry_class):
    wbp = C.duplicate(W + 'WBP_LobbyExitConfirmation', W + 'WBP_LobbyExitConfirmation_CRT')
    terminal_panel(wbp, 'HoloPanel', (640, 560))
    C.text(wbp, 'Heading', None, 30, WHITE, 'dela', C.LEFT, pos=(64, 50), box=(512, 48))
    C.text(wbp, 'Warning', None, 20, (1.0, 0.32, 0.24, 1.0), 'ExtraBold', C.LEFT, shadow=False, pos=(64, 118), box=(512, 34))
    C.text(wbp, 'Question', None, 22, LABEL, 'Medium', C.LEFT, shadow=False, pos=(64, 168), box=(512, 40))
    restyle_entries(wbp, [('YesFrame', 'YesEntry', 'YesLabel'), ('NoFrame', 'NoEntry', 'NoLabel')], entry_class)
    C.text(wbp, 'Guide', None, 15, SUB, 'Medium', C.CENTER, shadow=False, pos=(64, 494), box=(512, 28))
    C.overlay(wbp, 'ConfirmCRTOverlay', 'ConfirmationPanel', (0, 0), (640, 560),
              mask=unreal.load_asset(C.TEX_DST + '/T_CRT_TerminalPanel'), intensity=0.9)
    C.screen(wbp, 'ConfirmationPanel', 'ConfirmScreen', show=SIGNAL.WARNING, duration=0.6, distortion=0.6)
    C.compile_and_save(wbp)
    return wbp


# ---------------------------------------------------------------- Result
def build_result_card():
    wbp = C.duplicate(W + 'WBP_ResultBoarCard', W + 'WBP_ResultBoarCard_CRT')
    # NEWタグの形だけを光らせる（BindWidgetOptional "NewGlow"）。
    C.glow(wbp, 'NewGlow', 'CardRoot', (114, 10), (80, 28), C.DST + '/MI_UI_CRT_Glow_NewTag', duration_scale=3.0)
    C.compile_and_save(wbp)
    return unreal.load_class(None, W + 'WBP_ResultBoarCard_CRT.WBP_ResultBoarCard_CRT_C')


def build_result(card_class):
    wbp = C.duplicate(W + 'WBP_Result', W + 'WBP_Result_CRT')
    for i in range(3):
        if not C.L.replace_user_widget(wbp, 'BoarCard%d' % i, card_class, 'BoarCardCRT%d' % i):
            raise C.SetupError('card replace failed')
    # 捕獲数・クリアタイムの行を、表示された瞬間にデータ受信の光が横切る（確定値には触れない）。
    C.glow(wbp, 'CaptureRowGlow', 'CaptureRow', (0, 0), (760, 144), C.DST + '/MI_UI_CRT_Glow_ResultRow', duration_scale=2.6)
    C.glow(wbp, 'ClearTimeRowGlow', 'ClearTimeRow', (0, 0), (760, 144), C.DST + '/MI_UI_CRT_Glow_ResultRow', duration_scale=2.6)
    C.overlay(wbp, 'ReportCRTOverlay', 'ReportPanel', (-24, -24), (1668, 928),
              mask=unreal.load_asset('/Game/REBoarGetch/UI/Result/T_Result_Panel'), intensity=0.8)
    # 成功画面なのでRGB分離は使わず、ノイズが一瞬強まってから安定する受信演出（Focus、Retainerを使わない）。
    C.screen(wbp, 'ReportPanel', 'ReportScreen', show=SIGNAL.FOCUS, duration=1.6, distortion=0.0)
    C.compile_and_save(wbp)
    d = C.cdo(wbp)
    d.set_editor_property('boar_card_widget_names', ['BoarCardCRT0', 'BoarCardCRT1', 'BoarCardCRT2'])
    d.set_editor_property('reveal_glow_widget_names', ['', 'CaptureRowGlow', 'ClearTimeRowGlow'])
    C.compile_and_save(wbp)
    return wbp


# ---------------------------------------------------------------- GameOver
def build_gameover():
    wbp = C.duplicate(W + 'WBP_GameOver', W + 'WBP_GameOver_CRT')
    # 旧画面のタイル状の走査線（T_GameOver_CRTTile）は使わず、画面の物理ピクセルに揃う共通Overlayに置き換える（二重に掛けない）。
    C.find(wbp, 'BackdropCRT').set_visibility(unreal.SlateVisibility.COLLAPSED)

    # 見出しは「通信が乱れてから安定する」：Warningの信号（短い横ずれ・色ずれ・赤い発光）。
    if C.L.find_blueprint_widget(wbp, 'HeadingGroup') is None:
        if not C.L.wrap_widget(wbp, 'Heading', unreal.CanvasPanel, 'HeadingGroup', False):
            raise C.SetupError('wrap heading failed')
        C.anchors(wbp, 'Heading', (0, 0), (0, 0), (0, 0))
        C.layout(wbp, 'Heading', (0, 0), (1240, 240))
    C.glow(wbp, 'HeadingGlow', 'HeadingGroup', (0, 0), (1240, 240), C.DST + '/MI_UI_CRT_Glow_GameOverTitle', with_screen=True)
    C.screen(wbp, 'HeadingGroup', 'HeadingScreen', show=SIGNAL.WARNING, delay=0.05, duration=1.4, distortion=1.3)

    for choice, pos in (('RetryFocusGlow', (328, 76)), ('LobbyFocusGlow', (328, 206))):
        C.glow(wbp, choice, 'ChoiceGroup', pos, (648, 144), C.DST + '/MI_UI_CRT_Glow_GameOverChoice')
        C.anchors(wbp, choice, (0, 0), (0, 0), (0.5, 0.5))

    overlay = C.overlay(wbp, 'BackdropCRTOverlay', 'GameOverPanel', (0, 0), (0, 0), intensity=1.1)
    C.anchors(wbp, 'BackdropCRTOverlay', (0, 0), (1, 1))
    C.layout(wbp, 'BackdropCRTOverlay', (0, 0), (0, 0))
    C.compile_and_save(wbp)
    d = C.cdo(wbp)
    # 拡大して落ち着く見出しの演出は、受信画面ごと動かす（Retain中に見出しだけ拡大すると枠で切れるため）。
    d.set_editor_property('heading_widget_name', 'HeadingScreen')
    C.compile_and_save(wbp)
    return wbp


def wire_controller():
    bp = unreal.load_asset('/Game/REBoarGetch/BP/Player/BP_BoarPlayerController')
    d = C.cdo(bp)
    for prop, name in (('pause_widget_class', 'WBP_PauseMenu_CRT'), ('lobby_exit_confirmation_class', 'WBP_LobbyExitConfirmation_CRT'),
                       ('result_widget_class', 'WBP_Result_CRT'), ('game_over_widget_class', 'WBP_GameOver_CRT')):
        OUT.setdefault('pc_before', {})[prop] = str(d.get_editor_property(prop).get_name() if d.get_editor_property(prop) else None)
        d.set_editor_property(prop, unreal.load_class(None, W + name + '.' + name + '_C'))
    if not C.E.save_loaded_asset(bp, False):
        raise C.SetupError('save failed: BP_BoarPlayerController')


def main():
    OUT['textures'] = C.import_textures(NEW_TEXTURES)
    build_materials()
    entry = build_menu_entry()
    build_pause(entry)
    build_confirmation(entry)
    build_result(build_result_card())
    build_gameover()
    wire_controller()
    for name in ('WBP_CRTMenuEntry', 'WBP_PauseMenu_CRT', 'WBP_LobbyExitConfirmation_CRT', 'WBP_Result_CRT', 'WBP_ResultBoarCard_CRT', 'WBP_GameOver_CRT'):
        OUT.setdefault('trees', {})[name] = C.L.describe_widget_blueprint(unreal.load_asset(W + name))


try:
    main()
except Exception:
    OUT['errors'].append(traceback.format_exc())
    unreal.log_error(OUT['errors'][-1])
finally:
    out = C.ROOT / 'Saved/Verification/CRTUI/setup_screens_result.json'
    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_text(json.dumps(OUT, ensure_ascii=False, indent=1), encoding='utf-8')
    unreal.log_warning('[CRTScreens] COMPLETE errors=%d' % len(OUT['errors']))
