"""ガジェットギアの装備画面（WBP_GadgetLoadout_CRT）を、タブ（装備・解放・試用）のある構成へ組み替えます。何度実行しても同じ結果になります。

  sh Tools/Verification/run_ue_py.sh <このファイルの絶対パス>   （エディタを閉じた状態で実行）

変えるもの
  WBP_GadgetLoadout_CRT  上部にタブの欄（TabBar：前・次のタブの入力表記＋タブの一覧）、左列を「装備枠（SlotsArea）」と
                         「解放・試用の情報（InfoArea）」に分け、詳細欄に状態行（Text_DetailState）を足す。
                         説明は折り返し＋スクロールで欄の中に収める（はみ出しを文字の縮小で直さない）。操作ガイドは最下段。
  UI表記                 ガチャメカ → ガジェットギア、特別コイン → ギアチップ（Pause・操作一覧・Stage選択・Result・Tutorialの文言）。
                         クラス名・変数名・SaveDataのIDは変えない。
結果は Saved/Verification/CRTUI/setup_gadget_loadout_tabs.json。
"""
import json
import pathlib
import sys
import traceback
import unreal

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
import crt_common as C  # noqa: E402

LOADOUT = '/Game/REBoarGetch/BP/WBP/Gameplay/WBP_GadgetLoadout_CRT'
RENAMES = [('ガチャメカ', 'ガジェットギア'), ('スペシャルコイン', 'ギアチップ'), ('特別コイン', 'ギアチップ'), ('集めたコイン', '集めたギアチップ')]
TEXT_ASSETS = {
    '/Game/REBoarGetch/BP/WBP/Menu/WBP_PauseMenu_CRT': ['LoadoutLabel'],
    '/Game/REBoarGetch/BP/WBP/Menu/WBP_Controls_CRT': ['GadgetSub'],
    '/Game/REBoarGetch/BP/WBP/Lobby/WBP_LobbyStageSelect_CRT': ['CoinLabel'],
    '/Game/REBoarGetch/BP/WBP/StageFlow/WBP_Result_CRT': ['CoinRowLabel'],
}
TUTORIAL_CATALOG = '/Game/REBoarGetch/Levels/Tutorial/DA_TutorialCatalog'
# タブの名前が変わったので、タブを指す案内の文言も合わせる（指す対象の名前 Loadout.Mode.* は変えない）。
TUTORIAL_MESSAGES = {
    'Tutorial.Lab.UnlockMode': '「解放」タブを選ぼう',
    'Tutorial.Lab.EquipMode': '「装備」タブでボアレーダーを装備しよう',
    'Tutorial.Lab.TestMode': '「試用」タブで試すガジェットを選ぼう',
}
OUT = {'errors': [], 'renamed': [], 'tutorial': []}
WHITE = (0.94, 0.98, 1.0, 1.0)
LABEL = (0.62, 0.9, 1.0, 1.0)
SUB = (0.55, 0.8, 0.92, 1.0)
AMBER = (1.0, 0.62, 0.08, 1.0)
KEY = (1.0, 0.78, 0.2, 1.0)
PANEL = 'LoadoutPanel'
ENTRY = '/Game/REBoarGetch/BP/WBP/Common/WBP_CRTListEntry'
# この画面の一覧行（タブ・スロット・候補）の高さ。4つのスロットが左列に収まる高さにそろえる（他の画面の行の高さは変えない）。
ROW = 72


def tex(name):
    return unreal.load_asset(C.TEX_DST + '/' + name)


def data_panel(wbp, name, parent, pos, size):
    img = C.widget(wbp, unreal.Image, name, parent, pos, size)
    C.set_brush(img, tex('T_CRT_DataPanel'), (96, 96), box_margin=0.3)
    img.set_visibility(unreal.SlateVisibility.HIT_TEST_INVISIBLE)
    return img


def wrap(t):
    t.set_editor_property('auto_wrap_text', True)
    t.set_editor_property('text_overflow_policy', unreal.TextOverflowPolicy.CLIP)


def move(wbp, name, parent):
    if not C.L.move_widget(wbp, name, parent):
        raise C.SetupError('move failed: %s -> %s' % (name, parent))


def hbox_child(w, fill=False, padding=(0, 0, 0, 0)):
    slot = w.get_editor_property('slot')
    slot.set_editor_property('size', unreal.SlateChildSize(1.0, unreal.SlateSizeRule.FILL if fill else unreal.SlateSizeRule.AUTOMATIC))
    slot.set_editor_property('padding', unreal.Margin(*padding))
    slot.set_editor_property('vertical_alignment', unreal.VerticalAlignment.V_ALIGN_CENTER)


def build_loadout():
    wbp = unreal.load_asset(LOADOUT)
    OUT['before'] = C.L.describe_widget_blueprint(wbp)
    entry = unreal.load_asset(ENTRY)
    if C.cdo(entry).get_editor_property('compact_lab_row_height') != ROW:
        C.cdo(entry).set_editor_property('compact_lab_row_height', ROW)
        C.compile_and_save(entry)

    # 見出し：Labでは「ガジェットギア研究所」、Pauseでは「ガジェットギア装備」（文言はC++が開いた場所で決める）。
    C.text(wbp, 'Heading', 'ガジェットギア研究所', 30, WHITE, 'dela', C.LEFT, pos=(58, 64), box=(760, 40))

    # タブの欄：［前のタブの入力］［装備｜解放｜試用］［次のタブの入力］。Pauseでは欄ごと非表示（C++）。
    C.widget(wbp, unreal.HorizontalBox, 'TabBar', PANEL, (48, 108), (1024, ROW))
    prev = C.widget(wbp, unreal.TextBlock, 'Text_TabPrevKey', 'TabBar')
    hbox_child(prev, padding=(10, 0, 10, 0))
    tabs = C.widget(wbp, unreal.HorizontalBox, 'TabsList', 'TabBar')
    hbox_child(tabs, fill=True)
    nxt = C.widget(wbp, unreal.TextBlock, 'Text_TabNextKey', 'TabBar')
    hbox_child(nxt, padding=(10, 0, 10, 0))
    for name, value in (('Text_TabPrevKey', 'L1'), ('Text_TabNextKey', 'R1')):
        C.text(wbp, name, value, 17, KEY, 'ExtraBold', C.CENTER, shadow=False)
        C.find(wbp, name).set_editor_property('min_desired_width', 64.0)

    # 左列（装備枠）：見出しと一覧をまとめ、解放・試用タブでは情報の列と入れ替える。
    C.widget(wbp, unreal.CanvasPanel, 'SlotsArea', PANEL, (48, 188), (440, 344))
    move(wbp, 'SlotsCaption', 'SlotsArea')
    C.text(wbp, 'SlotsCaption', 'SLOT 1–4', 16, LABEL, 'ExtraBold', C.LEFT, shadow=False, pos=(14, 0), box=(420, 26))
    move(wbp, 'SlotsList', 'SlotsArea')
    C.layout(wbp, 'SlotsList', (0, 30), (440, 314))

    # 左列（解放・試用）：累計ギアチップ／現在のTest対象と短い説明。長い文は折り返す。
    C.widget(wbp, unreal.CanvasPanel, 'InfoArea', PANEL, (48, 188), (440, 344))
    data_panel(wbp, 'InfoPanelBg', 'InfoArea', (0, 30), (440, 314))
    C.widget(wbp, unreal.TextBlock, 'Text_InfoTitle', 'InfoArea')
    C.text(wbp, 'Text_InfoTitle', '累計ギアチップ', 16, LABEL, 'ExtraBold', C.LEFT, shadow=False, pos=(14, 0), box=(420, 26))
    C.widget(wbp, unreal.TextBlock, 'Text_InfoBody', 'InfoArea')
    body = C.text(wbp, 'Text_InfoBody', '0 枚', 19, WHITE, 'ExtraBold', C.LEFT, shadow=True, pos=(26, 50), box=(388, 280))
    wrap(body)
    C.find(wbp, 'InfoArea').set_visibility(unreal.SlateVisibility.COLLAPSED)

    # 右列：候補（タブごとに見出しが変わる）。
    C.text(wbp, 'CandidatesCaption', '装備候補', 16, LABEL, 'ExtraBold', C.LEFT, shadow=False, pos=(542, 188), box=(520, 26))
    C.layout(wbp, 'CandidatesList', (528, 218), (544, 314))

    # 詳細：アイコン・名前・役割・状態（解放条件など）・説明。説明は折り返し、収まらない分はスクロールで読む。
    C.layout(wbp, 'DetailPanel', (48, 540), (1024, 162))
    for glow in ('DetailScanGlow', 'UnlockGlow', 'EquipGlow'):
        C.layout(wbp, glow, (48, 540), (1024, 162))
    # 紹介画像（解放状態でシルエット・ホログラム・カラー。部品はSourceArt/GadgetPortrait/Scripts/setup_gadget_portraits.pyが作る）。
    C.layout(wbp, 'Image_DetailIcon', (58, 546), (150, 150))
    C.text(wbp, 'Text_DetailName', None, 24, WHITE, 'dela', C.LEFT, pos=(222, 550), box=(530, 36))
    C.text(wbp, 'Text_DetailRole', None, 15, AMBER, 'ExtraBold', C.RIGHT, shadow=False, pos=(760, 558), box=(292, 24))
    # 状態行と説明は同じスクロール欄に縦に並べる。状態が2行に折り返しても説明が下へずれるだけで重ならない。
    C.widget(wbp, unreal.ScrollBox, 'DetailDescriptionScroll', PANEL, (222, 588), (830, 104))
    C.widget(wbp, unreal.TextBlock, 'Text_DetailState', 'DetailDescriptionScroll')
    move(wbp, 'Text_DetailState', 'DetailDescriptionScroll')
    move(wbp, 'Text_DetailDescription', 'DetailDescriptionScroll')
    C.L.set_child_order(wbp, 'Text_DetailState', 0)
    state = C.text(wbp, 'Text_DetailState', '', 15, LABEL, 'ExtraBold', C.LEFT, shadow=False)
    wrap(state)
    state.get_editor_property('slot').set_editor_property('padding', unreal.Margin(0, 0, 12, 8))
    desc = C.text(wbp, 'Text_DetailDescription', None, 15, LABEL, 'Medium', C.LEFT, shadow=False)
    wrap(desc)
    desc.get_editor_property('slot').set_editor_property('padding', unreal.Margin(0, 0, 12, 0))
    scroll = C.find(wbp, 'DetailDescriptionScroll')
    scroll.set_editor_property('scroll_bar_visibility', unreal.SlateVisibility.VISIBLE)
    scroll.set_editor_property('always_show_scrollbar', False)
    scroll.set_editor_property('scrollbar_thickness', unreal.Vector2D(6, 6))
    scroll.set_visibility(unreal.SlateVisibility.SELF_HIT_TEST_INVISIBLE)

    # 結果・戻る・操作ガイド（最下段）。結果も折り返す。
    status = C.text(wbp, 'Text_Status', None, 15, LABEL, 'ExtraBold', C.LEFT, shadow=False, pos=(58, 708), box=(586, 48))
    wrap(status)
    C.layout(wbp, 'BackEntry', (660, 708), (400, 52))
    guide = C.text(wbp, 'Guide', 'L1 / R1  タブ切替      ○  決定      ×  戻る', 14, SUB, 'Medium', C.LEFT, shadow=False,
                   pos=(60, 764), box=(1000, 22))
    guide.set_editor_property('text_overflow_policy', unreal.TextOverflowPolicy.ELLIPSIS)

    # 描画順：背景の上に列・詳細、その上に光と走査線。
    for name in ('DetailScanGlow', 'UnlockGlow', 'EquipGlow', 'LabCRTOverlay'):
        C.L.set_child_order(wbp, name, 999)
    C.compile_and_save(wbp)
    OUT['after'] = C.L.describe_widget_blueprint(wbp)


def rename_text(value):
    for a, b in RENAMES:
        value = value.replace(a, b)
    return value


def rename_widget_texts():
    for path, names in TEXT_ASSETS.items():
        wbp = unreal.load_asset(path)
        changed = False
        for name in names:
            t = C.find(wbp, name)
            old = str(t.get_editor_property('text'))
            new = rename_text(old)
            if new != old:
                t.set_text(new)
                changed = True
                OUT['renamed'].append('%s.%s: %s -> %s' % (path.rsplit('/', 1)[-1], name, old, new))
        if changed:
            C.compile_and_save(wbp)


def rename_controls_entries():
    """操作一覧の項目（Class DefaultsのEntries）の操作名・補足。"""
    wbp = unreal.load_asset('/Game/REBoarGetch/BP/WBP/Menu/WBP_Controls_CRT')
    d = C.cdo(wbp)
    entries = list(d.get_editor_property('entries'))
    changed = False
    for e in entries:
        for prop in ('label', 'note'):
            old = str(e.get_editor_property(prop))
            new = rename_text(old)
            if new != old:
                e.set_editor_property(prop, unreal.Text(new))
                changed = True
                OUT['renamed'].append('WBP_Controls_CRT.entries.%s: %s -> %s' % (prop, old, new))
    if changed:
        d.set_editor_property('entries', entries)
        C.compile_and_save(wbp)


def rename_tutorials():
    catalog = unreal.load_asset(TUTORIAL_CATALOG)
    defs = list(catalog.get_editor_property('definitions'))
    changed = False
    for d in defs:
        tid = str(d.get_editor_property('tutorial_id'))
        old = str(d.get_editor_property('message'))
        new = TUTORIAL_MESSAGES.get(tid, rename_text(old))
        if new != old:
            d.set_editor_property('message', unreal.Text(new))
            changed = True
            OUT['tutorial'].append('%s: %s -> %s' % (tid, old, new))
    if changed:
        catalog.set_editor_property('definitions', defs)
        if not C.E.save_loaded_asset(catalog, False):
            raise C.SetupError('save failed: DA_TutorialCatalog')


def main():
    build_loadout()
    rename_widget_texts()
    rename_controls_entries()
    rename_tutorials()


try:
    main()
except Exception:
    OUT['errors'].append(traceback.format_exc())
    unreal.log_error(OUT['errors'][-1])
finally:
    out = C.ROOT / 'Saved/Verification/CRTUI/setup_gadget_loadout_tabs.json'
    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_text(json.dumps(OUT, ensure_ascii=False, indent=1), encoding='utf-8')
    unreal.log_warning('[LoadoutTabs] COMPLETE errors=%d' % len(OUT['errors']))
