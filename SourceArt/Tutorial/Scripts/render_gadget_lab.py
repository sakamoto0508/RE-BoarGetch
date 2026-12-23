"""Gadget Lab・ボアレーダー試用の初見チュートリアルを、本番Catalogの定義どおりの表示（A・B・C）でPNGへ描画する確認用スクリプトです。

  sh Tools/Verification/run_ue_gui.sh C:/UnrealGames/REBoarGetch/SourceArt/Tutorial/Scripts/render_gadget_lab.py

出力: Saved/Verification/Tutorial/GadgetLab/<name>.png
文言・表示方式・停止の有無は DA_TutorialCatalog から読みます（ここに文言を持たない）。
入力表記は IMC_Facility・IMC_Global・IMC_Default の割り当て（ゲームの表示と同じ順）から、ゲームと同じ表記関数で組み立てます（割り当てが無ければ「未設定」）。
装備画面の強調（C）は、進行データの無いEditor Worldで装備画面の一覧を仮の行で再現し、その行を指して描きます
（行の文言は実行時の表示と同じ書式の仮の値。Lab用の詰めた行の見た目は再現しないため、行と詳細欄が重なって見えます）。
"""
import json
import os
import unreal

L = unreal.BoarUIAuthoringLibrary
DT = 1.0 / 60.0
ROOT = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())
OUT = os.path.join(ROOT, 'Saved', 'Verification', 'Tutorial', 'GadgetLab')
LOBBY_BG = os.path.join(ROOT, 'Saved', 'Screenshots', 'Retro', '20261023_183456_plaza_mid_ps1.png')
LAB_BG = os.path.join(ROOT, 'Saved', 'Verification', 'Phase8A', 'portal', 'unselected_overview_guide.png')
LAB_OPEN_BG = os.path.join(ROOT, 'Saved', 'Verification', 'Phase8A', 'portal', 'selected_radar_overview_guide.png')
TEST_BG = os.path.join(ROOT, 'SourceArt', 'RadarTest', 'Screenshots', 'art', 'c3_start_tps.png')
TUTORIAL = '/Game/REBoarGetch/BP/WBP/Tutorial/WBP_Tutorial_CRT.WBP_Tutorial_CRT_C'
LOADOUT = '/Game/REBoarGetch/BP/WBP/Gameplay/WBP_GadgetLoadout_CRT.WBP_GadgetLoadout_CRT_C'
ENTRY = '/Game/REBoarGetch/BP/WBP/Common/WBP_CRTListEntry.WBP_CRTListEntry_C'
CATALOG = '/Game/REBoarGetch/Levels/Tutorial/DA_TutorialCatalog'
IMCS = ['/Game/REBoarGetch/Input/IMC_Facility', '/Game/REBoarGetch/Input/IMC_Global', '/Game/REBoarGetch/Input/IMC_Default']
UNASSIGNED = '未設定'  # UBoarInputDisplayLibrary::GetUnassignedLabel と同じ文言（Pythonから呼べないため）

P = unreal.BoarTutorialPresentation
KIND = {P.CONTROL_GUIDE: 0, P.COMMUNICATION: 1, P.MENU_FOCUS: 2}

MODES = ['装備を変更', 'ガジェットを解放', 'Test対象を選択']
SLOTS_NET = ['Slot 1 ↑  /  アミ', 'Slot 2 ←  /  空き', 'Slot 3 →  /  空き', 'Slot 4 ↓  /  空き']
DETAIL = {'Text_DetailName': 'ボアレーダー', 'Text_DetailRole': '探索',
          'Text_DetailDescription': '使用ボタンを押している間、近くのイノシシに反応する。正面に捉えるほど反応が強くなる。'}


def menu(mode, candidates, selected, status, role=None):
    """装備画面の仮の表示（Slot一覧の後ろにLabのモード3つ、候補一覧）。"""
    texts = dict(DETAIL, Text_Status=status)
    if role:
        texts['Text_DetailRole'] = role
    return {'texts': texts, 'lists': [
        {'panel': 'SlotsList', 'labels': SLOTS_NET + MODES, 'selected': len(SLOTS_NET) + mode},
        {'panel': 'CandidatesList', 'labels': candidates, 'selected': selected}]}


EQUIP_MENU = menu(0, ['スロットを空にする', 'アミ', 'ボアレーダー'], 2, 'スロットを決定し、装備候補を選んでください。')
# name, TutorialId, 入力表記（kbm/pad）, 背景, 装備画面（Cのとき）, 強調する対象（一覧の名前#番号）
SHOTS = [
    ('01_LabEnter', 'Tutorial.Lab.Enter', 'kbm', LAB_BG, None, None),
    ('02_Interact_kbm', 'Tutorial.Facility.Interact', 'kbm', LAB_BG, None, None),
    ('02_Interact_pad', 'Tutorial.Facility.Interact', 'pad', LAB_BG, None, None),
    ('03_UnlockMode', 'Tutorial.Lab.UnlockMode', 'kbm', LAB_BG,
     menu(0, ['スロットを空にする', 'アミ', '解放可能  ボアレーダー  1/1'], 1, 'スロットを決定し、装備候補を選んでください。',
          '探索  /  Coin 1 / 1'), 'SlotsList#5'),
    ('04_UnlockRadar', 'Tutorial.Lab.UnlockRadar', 'kbm', LAB_BG,
     menu(1, ['解放したいGadgetを選択', 'アミ', '解放可能  ボアレーダー  1/1'], 2,
          '累計Coin条件を満たすGadgetを選択すると解放します。Coinは消費しません。', '探索  /  Coin 1 / 1'), 'CandidatesList#2'),
    ('05_EquipMode', 'Tutorial.Lab.EquipMode', 'kbm', LAB_BG,
     menu(1, ['解放したいGadgetを選択', 'アミ', 'ボアレーダー'], 2, '解放・保存しました。Coinは消費しません。'), 'SlotsList#4'),
    ('06_EquipRadar', 'Tutorial.Lab.EquipRadar', 'kbm', LAB_BG, EQUIP_MENU, 'CandidatesList#2'),
    ('07_EquipRadarSlot', 'Tutorial.Lab.EquipRadarSlot', 'kbm', LAB_BG,
     menu(0, ['スロットを空にする', 'アミ', 'ボアレーダー'], 2, '装備するスロットを選んでください。'), 'SlotsList'),
    ('08_TestMode', 'Tutorial.Lab.TestMode', 'kbm', LAB_BG,
     {'texts': dict(DETAIL, Text_Status='装備を変更・保存しました。'), 'lists': [
         {'panel': 'SlotsList', 'labels': ['Slot 1 ↑  /  アミ', 'Slot 2 ←  /  ボアレーダー', 'Slot 3 →  /  空き',
                                          'Slot 4 ↓  /  空き'] + MODES, 'selected': 1},
         {'panel': 'CandidatesList', 'labels': ['スロットを空にする', 'アミ', 'ボアレーダー'], 'selected': 2}]}, 'SlotsList#6'),
    ('09_SelectRadarTest', 'Tutorial.Lab.SelectRadarTest', 'kbm', LAB_BG,
     menu(2, ['Test対象を解除', 'アミ', 'ボアレーダー'], 1, '試すGadgetを選択してください。'), 'CandidatesList#2'),
    ('10_TestPortal', 'Tutorial.Lab.TestPortal', 'kbm', LAB_OPEN_BG, None, None),
    ('11_UseRadar_kbm', 'Tutorial.Radar.UseRadar', 'kbm', TEST_BG, None, None),
    ('11_UseRadar_pad', 'Tutorial.Radar.UseRadar', 'pad', TEST_BG, None, None),
    ('12_Reaction', 'Tutorial.Radar.Reaction', 'kbm', TEST_BG, None, None),
    ('13_SwitchToNet_kbm', 'Tutorial.Radar.SwitchToNet', 'kbm', TEST_BG, None, None),
    ('13_SwitchToNet_pad', 'Tutorial.Radar.SwitchToNet', 'pad', TEST_BG, None, None),
]

rep = {'shots': {}}


def is_gamepad(key):
    return 'gamepad' in str(key.get_editor_property('key_name')).lower()


def input_label(action, pad):
    """ゲームと同じ表記関数（GetKeyLabel）で、IMCSの割り当てを並べる。"""
    if action is None:
        return ''
    labels = []
    for path in IMCS:
        for m in unreal.load_asset(path).get_editor_property('default_key_mappings').get_editor_property('mappings'):
            if m.get_editor_property('action') != action:
                continue
            key = m.get_editor_property('key')
            label = str(unreal.BoarInputDisplayLibrary.get_key_label(key))
            if is_gamepad(key) == pad and label not in labels:
                labels.append(label)
    return ' / '.join(labels) if labels else UNASSIGNED


def render(widget, name, background):
    path = os.path.join(OUT, name + '.png')
    ok = L.render_widget_to_png(widget, unreal.Vector2D(1920, 1080), path, DT, 60, background, 1.0)
    unreal.log_warning('[GadgetLabRender] %s (%s)' % (name, ok))
    return ok


def fill_menu(widget, fill):
    for name, value in fill.get('texts', {}).items():
        L.set_verification_text(widget, name, unreal.Text(value))
    entry = unreal.load_class(None, ENTRY)
    for lst in fill.get('lists', []):
        L.add_verification_entries(widget, lst['panel'], entry, [unreal.Text(t) for t in lst['labels']],
                                   int(lst.get('selected', -1)), [])


def main():
    os.makedirs(OUT, exist_ok=True)
    unreal.SystemLibrary.execute_console_command(None, 'Boar.UI.CRT 1')
    catalog = unreal.load_asset(CATALOG)
    defs = {str(d.get_editor_property('tutorial_id')): d for d in catalog.get_editor_property('definitions')}
    cls = unreal.load_class(None, TUTORIAL)
    loadout_cls = unreal.load_class(None, LOADOUT)
    tmp = os.path.join(OUT, 'tmp.png')

    # 起動直後の1枚目は枠のTextureが間に合わず抜けることがあるため、同じ背景で捨てる1枚を先に描く。
    warm = L.create_verification_widget(cls)
    L.render_widget_to_png(warm, unreal.Vector2D(1920, 1080), tmp, DT, 1, LAB_BG, 1.0)
    L.show_verification_tutorial(warm, 1, 'warm', '', '○', False, True, True, None, 'None')
    L.render_widget_to_png(warm, unreal.Vector2D(1920, 1080), tmp, DT, 30, LAB_BG, 1.0)
    warm.remove_from_parent()

    for name, tid, device, background, fill, target in SHOTS:
        d = defs.get(tid)
        if d is None:
            unreal.log_error('[GadgetLabRender] definition missing: ' + tid)
            rep['shots'][name] = {'id': tid, 'error': 'missing'}
            continue
        pad = device == 'pad'
        kind = KIND[d.get_editor_property('presentation')]
        msg = str(d.get_editor_property('message'))
        key = input_label(d.get_editor_property('input_action'), pad)
        if '{Input}' in msg:
            msg, key = msg.replace('{Input}', key), ''
        pauses = d.get_editor_property('pauses_gameplay')
        confirmable = pauses and d.get_editor_property('completion') == unreal.BoarTutorialCompletion.CONFIRM and kind != 2
        confirm = ('○' if pad else '左クリック') if confirmable else ''
        mouse = confirmable and not pad
        rep['shots'][name] = {'id': tid, 'kind': kind, 'input': key, 'confirm': confirm, 'pauses': pauses, 'target': target}

        if kind == 2:
            screen = L.create_verification_widget(loadout_cls)
            L.render_widget_to_png(screen, unreal.Vector2D(1920, 1080), tmp, DT, 1, background, 1.0)
            fill_menu(screen, fill)
            L.render_widget_to_png(screen, unreal.Vector2D(1920, 1080), tmp, DT, 2, background, 1.0)
            tut = L.create_verification_widget(cls)
            if not L.show_verification_tutorial(tut, 2, msg, '', '', False, False, False, screen, target):
                unreal.log_error('[GadgetLabRender] focus target not found: ' + str(target))
                rep['shots'][name]['error'] = 'focus target not found'
                continue
            rep['shots'][name]['ok'] = render(screen, name, background)
            screen.remove_from_parent()
            tut.remove_from_parent()
            continue

        w = L.create_verification_widget(cls)
        L.render_widget_to_png(w, unreal.Vector2D(1920, 1080), tmp, DT, 1, background, 1.0)
        if not L.show_verification_tutorial(w, kind, msg, key, confirm, mouse, confirmable, pauses, None, 'None'):
            unreal.log_error('[GadgetLabRender] show failed: ' + name)
            rep['shots'][name]['error'] = 'show failed'
            continue
        rep['shots'][name]['ok'] = render(w, name, background)
        w.remove_from_parent()

    if os.path.exists(tmp):
        os.remove(tmp)
    with open(os.path.join(OUT, 'render_gadget_lab.json'), 'w', encoding='utf-8') as f:
        json.dump(rep, f, ensure_ascii=False, indent=1)
    unreal.SystemLibrary.execute_console_command(None, 'Boar.UI.CRT -1')
    unreal.log_warning('[GadgetLabRender] COMPLETE')


try:
    main()
finally:
    if '-RetroQuit' in unreal.SystemLibrary.get_command_line():
        unreal.SystemLibrary.quit_editor()
