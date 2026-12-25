"""操作表記を、使用中の入力機器（キーボード・マウス／ゲームパッド）で切り替わる形にするセットアップスクリプト。

  sh Tools/Verification/run_ue_py.sh SourceArt/CRTUI/Scripts/setup_input_guides.py

元の表記をBoarInputDeviceSwitcherで包み、ゲームパッド用の表記を2番目の子として足します。文章の修正はCSV（Tuning/UITexts.csv）で行えます。
再実行しても、既にある部品の文章と配置は変えません。
"""
import json
import pathlib
import sys
import traceback

import unreal

sys.path.insert(0, str(pathlib.Path(__file__).parent))
import crt_common as C

WBP = '/Game/REBoarGetch/BP/WBP/'
SS = '/Game/REBoarGetch/UI/StageSelect/'
V = unreal.VerticalAlignment
SWITCHER = 'InputGuideSwitcher'


def switcher(wbp, keyboard, pad_class, pad):
    """keyboardを切り替え部品で包み、ゲームパッド用の部品を足します。新しく足したときだけTrue。"""
    if not C.L.wrap_widget(wbp, keyboard, unreal.BoarInputDeviceSwitcher, SWITCHER, False):
        raise C.SetupError('wrap failed: ' + keyboard)
    C.find(wbp, SWITCHER).set_visibility(unreal.SlateVisibility.HIT_TEST_INVISIBLE)
    created = C.L.find_blueprint_widget(wbp, pad) is None
    C.widget(wbp, pad_class, pad, SWITCHER)
    return created


def text_guide(path, keyboard_text, pad_text):
    """1行の文章の表記。文字の見た目はキーボード用にそろえます。"""
    wbp = unreal.load_asset(WBP + path)
    if switcher(wbp, 'InputGuide', unreal.TextBlock, 'InputGuidePad'):
        source, pad = C.find(wbp, 'InputGuide'), C.find(wbp, 'InputGuidePad')
        for prop in ('font', 'color_and_opacity', 'justification', 'shadow_offset', 'shadow_color_and_opacity'):
            pad.set_editor_property(prop, source.get_editor_property(prop))
        source.set_text(keyboard_text)
        pad.set_text(pad_text)
    C.compile_and_save(wbp)


def stage_select():
    """ステージ選択：キーの絵の代わりに○×の絵を出す。"""
    wbp = unreal.load_asset(WBP + 'Lobby/WBP_LobbyStageSelect_CRT')
    if switcher(wbp, 'PCGuide', unreal.HorizontalBox, 'PadGuide'):
        for source, name, icon in (('GuideKeyEnter', 'PadGuideConfirm', 'T_SS_IconCircle'), ('GuideEnterText', 'PadGuideConfirmText', None),
                                   ('GuideKeyEsc', 'PadGuideBack', 'T_SS_IconCross'), ('GuideEscText', 'PadGuideBackText', None)):
            original = C.find(wbp, source)
            w = C.widget(wbp, unreal.Image if icon else unreal.TextBlock, name, 'PadGuide')
            w.set_visibility(unreal.SlateVisibility.HIT_TEST_INVISIBLE)
            if icon:
                C.set_brush(w, unreal.load_asset(SS + icon), (32, 32))
            else:
                w.set_text(original.get_editor_property('text'))
                for prop in ('font', 'color_and_opacity', 'shadow_offset', 'shadow_color_and_opacity'):
                    w.set_editor_property(prop, original.get_editor_property(prop))
            slot, source_slot = w.get_editor_property('slot'), original.get_editor_property('slot')
            slot.set_editor_property('padding', source_slot.get_editor_property('padding'))
            slot.set_editor_property('vertical_alignment', V.V_ALIGN_CENTER)
    # ［入る］［戻る］のボタンの絵：元の○×はゲームパッド用なので、キーの絵を1番目に足す。
    for icon, key, size in (('Button_StartIcon', 'T_SS_KeyEnter', (84, 36)), ('Button_CancelIcon', 'T_SS_KeyEsc', (60, 36))):
        host = icon + 'Switcher'
        if not C.L.wrap_widget(wbp, icon, unreal.BoarInputDeviceSwitcher, host, False):
            raise C.SetupError('wrap failed: ' + icon)
        C.find(wbp, host).set_visibility(unreal.SlateVisibility.HIT_TEST_INVISIBLE)
        C.set_brush(C.widget(wbp, unreal.Image, icon + 'Key', host), unreal.load_asset(SS + key), size)
        if not C.L.set_child_order(wbp, icon + 'Key', 0):
            raise C.SetupError('order failed: ' + icon)
        for name in (icon, icon + 'Key'):
            slot = C.find(wbp, name).get_editor_property('slot')
            slot.set_editor_property('horizontal_alignment', unreal.HorizontalAlignment.H_ALIGN_CENTER)
            slot.set_editor_property('vertical_alignment', V.V_ALIGN_CENTER)
    C.compile_and_save(wbp)


def main():
    errors = []
    try:
        text_guide('Archive/WBP_ArchiveDisplaySelection_CRT',
                   '1 / 2 / 3  枠切替      矢印 / WASD  選択      E  展示に設定      Delete  外す      Esc  戻る',
                   'L1 / R1  枠切替      方向キー  選択      ○  展示に設定      □  外す      ×  戻る')
        text_guide('Menu/WBP_PauseMenu_CRT', 'P / Esc で再開', 'OPTIONS / × で再開')
        stage_select()
    except Exception:
        errors.append(traceback.format_exc())
        unreal.log_error(errors[-1])
    unreal.log_warning('[InputGuides] COMPLETE errors=%d' % len(errors))


if __name__ == '__main__':
    main()
