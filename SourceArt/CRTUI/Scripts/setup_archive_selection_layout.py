"""展示ボア選択（WBP_ArchiveDisplaySelection_CRT）を、ガジェットギア研究所と同じ端末の見た目にそろえます。何度実行しても同じ結果になります。

  sh Tools/Verification/run_ue_py.sh <このファイルの絶対パス>   （エディタを閉じた状態で実行）

変えるもの
  走査線     ArchiveCRTOverlay を画面の内側全体へ広げる（OverlaySlotの既定は左上寄せで、小さくしか描かれない）。
  見出し     端末名の小見出し（TerminalCaption）を足し、列の見出しを研究所と同じ水色・日本語だけにする。
  カード     幅いっぱいに枠を描き、間隔を詰める（WBP_ArchiveBoarCard_CRT）。バッジの文章は左右で同じ「展示{0}」。
  詳細欄     右列から画面下部の横いっぱいへ移す。
  操作       結果の文章とボタンを1行に並べ、キー表記は最下段の操作ガイドだけに出す。手順の文章（Steps・Notice）は外す。
実行後は BoarUIText.Export で Tuning/UITexts.csv へ反映します。
結果は Saved/Verification/CRTUI/setup_archive_selection_layout.json。
"""
import json
import pathlib
import sys
import traceback
import unreal

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
import crt_common as C  # noqa: E402

SCREEN = '/Game/REBoarGetch/BP/WBP/Archive/WBP_ArchiveDisplaySelection_CRT'
CARD = '/Game/REBoarGetch/BP/WBP/Archive/WBP_ArchiveBoarCard_CRT'
WHITE = (0.94, 0.98, 1.0, 1.0)
LABEL = (0.62, 0.9, 1.0, 1.0)
SUB = (0.55, 0.8, 0.92, 1.0)
VIEW = (1360, 900)
CARD_SIZE = (198, 268)
PHOTO_HEIGHT = 164
INSET = 10  # 文字の左端。枠線の太さの分だけ、カードや詳細欄の端より内側に置く。
H, V = unreal.HorizontalAlignment, unreal.VerticalAlignment
FILL, AUTO = unreal.SlateSizeRule.FILL, unreal.SlateSizeRule.AUTOMATIC


def slot(wbp, name, padding=None, h=None, v=None, fill=None):
    s = C.find(wbp, name).get_editor_property('slot')
    if padding is not None:
        s.set_editor_property('padding', unreal.Margin(*padding))
    if h is not None:
        s.set_editor_property('horizontal_alignment', h)
    if v is not None:
        s.set_editor_property('vertical_alignment', v)
    if fill is not None:
        s.set_editor_property('size', unreal.SlateChildSize(fill or 1.0, FILL if fill else AUTO))


def move(wbp, name, parent, order):
    if C.find(wbp, name).get_parent().get_name() != parent and not C.L.move_widget(wbp, name, parent):
        raise C.SetupError('move failed: %s -> %s' % (name, parent))
    C.L.set_child_order(wbp, name, order)


def build_card():
    wbp = unreal.load_asset(CARD)
    box = C.find(wbp, 'CardSize')
    box.set_editor_property('width_override', CARD_SIZE[0])
    box.set_editor_property('height_override', CARD_SIZE[1])
    C.find(wbp, 'PhotoSize').set_editor_property('height_override', PHOTO_HEIGHT)
    # 枠を中身の大きさに縮めず、カードの大きさいっぱいに描く（名前を表示できる幅も広がる）。
    button = C.find(wbp, 'CardButton')
    style = button.get_editor_property('widget_style')
    for prop in ('normal_padding', 'pressed_padding'):
        style.set_editor_property(prop, unreal.Margin(0, 0, 0, 0))
    button.set_editor_property('widget_style', style)
    slot(wbp, 'Layers', (0, 0, 0, 0), H.H_ALIGN_FILL, V.V_ALIGN_FILL)
    C.find(wbp, 'Inner').set_editor_property('padding', unreal.Margin(4, 8, 4, 4))
    C.text(wbp, 'CardLabel', None, 13, WHITE, 'ExtraBold', C.LEFT, shadow=False)
    C.compile_and_save(wbp)
    C.cdo(wbp).set_editor_property('card_size', unreal.Vector2D(*CARD_SIZE))
    C.compile_and_save(wbp)


def build_screen():
    wbp = unreal.load_asset(SCREEN)
    size = C.find(wbp, 'ViewSize')
    size.set_editor_property('width_override', VIEW[0])
    size.set_editor_property('height_override', VIEW[1])

    # 走査線：文字や写真の上から、画面の内側全体に重ねる。
    slot(wbp, 'ArchiveCRTOverlay', h=H.H_ALIGN_FILL, v=V.V_ALIGN_FILL)
    C.find(wbp, 'ArchiveCRTOverlay').set_editor_property('intensity_scale', 0.8)

    # 見出し
    C.widget(wbp, unreal.TextBlock, 'TerminalCaption', 'Column')
    C.L.set_child_order(wbp, 'TerminalCaption', 0)
    C.text(wbp, 'TerminalCaption', 'ARCHIVE DISPLAY TERMINAL', 13, LABEL, 'ExtraBold', C.LEFT, shadow=False)
    C.text(wbp, 'Title', None, 30, WHITE, 'dela', C.LEFT)
    C.text(wbp, 'Subtitle', None, 15, SUB, 'Medium', C.LEFT, shadow=False)
    slot(wbp, 'TerminalCaption', (INSET, 10, 0, 0))
    slot(wbp, 'Title', (INSET, 0, 0, 0))
    slot(wbp, 'Subtitle', (INSET, 2, 0, 16))

    # 展示枠と捕獲済み：カードの大きさで幅が決まるので、左は内容の幅、右は残り全部にする。
    for name, value in (('SlotsHeader', '展示枠'), ('CandidatesHeader', '捕獲済みボア')):
        C.text(wbp, name, value, 16, LABEL, 'ExtraBold', C.LEFT, shadow=False)
        slot(wbp, name, (INSET, 0, 0, 4))
    slot(wbp, 'Left', (0, 0, 24, 0), fill=0)
    slot(wbp, 'Right', (0, 0, 0, 0), fill=1.0)
    slot(wbp, 'SlotsPanel', (4, 4, 0, 0))
    slot(wbp, 'Grid', h=H.H_ALIGN_LEFT)
    C.find(wbp, 'Grid').set_editor_property('slot_padding', unreal.Margin(4, 4, 4, 4))
    for name in ('Steps', 'Notice'):
        if C.L.find_blueprint_widget(wbp, name) is not None and not C.L.remove_widget(wbp, name):
            raise C.SetupError('remove failed: ' + name)

    # 詳細欄：下部の横いっぱい。
    move(wbp, 'DetailGlowHost', 'Column', 4)
    slot(wbp, 'DetailGlowHost', (0, 8, 0, 10), H.H_ALIGN_FILL, V.V_ALIGN_FILL, fill=0)
    slot(wbp, 'DetailText', v=V.V_ALIGN_CENTER)

    # 結果の文章とボタンを1行に並べる。
    move(wbp, 'Status', 'Footer', 0)
    C.text(wbp, 'Status', None, 15, LABEL, 'ExtraBold', C.LEFT, shadow=False)
    slot(wbp, 'Status', (INSET, 0, 16, 0), H.H_ALIGN_FILL, V.V_ALIGN_CENTER, fill=1.0)
    for name, value in (('SetButton', '展示に設定'), ('RemoveButton', '外す'), ('BackButton', '戻る')):
        C.text(wbp, name + 'Label', value, 18, WHITE, 'ExtraBold', C.CENTER)
        C.find(wbp, name + 'Label').set_editor_property('min_desired_width', 130.0)
        slot(wbp, name + 'Frame', (16, 0, 12, 0), v=V.V_ALIGN_CENTER, fill=0)
    # 操作表記の文章と入力機器ごとの切り替えは setup_input_guides.py が作る。
    C.text(wbp, 'InputGuide', None, 14, SUB, 'Medium', C.LEFT, shadow=False)
    guide = 'InputGuideSwitcher' if C.L.find_blueprint_widget(wbp, 'InputGuideSwitcher') else 'InputGuide'
    slot(wbp, guide, (INSET, 10, 0, 12))
    C.compile_and_save(wbp)
    # 左右のカードで、同じ展示番号を同じ書き方にする。
    d = C.cdo(wbp)
    d.set_editor_property('display_badge_format', d.get_editor_property('slot_badge_format'))
    C.compile_and_save(wbp)
    return C.L.describe_widget_blueprint(wbp)


def main():
    result = {'errors': []}
    try:
        build_card()
        result['tree'] = build_screen()
    except Exception:
        result['errors'].append(traceback.format_exc())
        unreal.log_error(result['errors'][-1])
    out = C.ROOT / 'Saved/Verification/CRTUI/setup_archive_selection_layout.json'
    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_text(json.dumps(result, ensure_ascii=False, indent=1), encoding='utf-8')
    unreal.log_warning('[ArchiveLayout] COMPLETE errors=%d' % len(result['errors']))


if __name__ == '__main__':
    main()
