"""Stage 1 初見チュートリアルの文言を、本番Catalogの定義どおりの表示（A・B・C）でPNGへ描画する確認用スクリプトです。

  sh Tools/Verification/run_ue_gui.sh C:/UnrealGames/REBoarGetch/SourceArt/Tutorial/Scripts/render_stage01.py

出力: Saved/Verification/Tutorial/Stage01/<name>.png（Stage 1のスクリーンショットを背景に重ねます）
文言・表示方式・停止の有無は DA_TutorialCatalog から読みます（ここに文言を持たない）。
入力表記は IMC_Default・IMC_Global の割り当て（アミ＝IA_Gadget、Pause＝IA_Pause）から、ゲームと同じ表記関数で組み立てます（割り当てが無ければ「未設定」）。
本文の {Input} は、ゲームと同じくその入力表記に置き換え、入力チップは出しません。
装備画面のアミの項目の強調は、項目が実行時のガジェット一覧から作られるためここでは描けません（PIEで確認）。
"""
import json
import os
import unreal

L = unreal.BoarUIAuthoringLibrary
DT = 1.0 / 60.0
ROOT = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())
OUT = os.path.join(ROOT, 'Saved', 'Verification', 'Tutorial', 'Stage01')
BACKGROUND = os.path.join(ROOT, 'SourceArt', 'StageIntroduction', 'Screenshots', 'L_Stage01', '3_landmark1_mid.png')
TUTORIAL = '/Game/REBoarGetch/BP/WBP/Tutorial/WBP_Tutorial_CRT.WBP_Tutorial_CRT_C'
PAUSE = '/Game/REBoarGetch/BP/WBP/Menu/WBP_PauseMenu_CRT.WBP_PauseMenu_CRT_C'
CATALOG = '/Game/REBoarGetch/Levels/Tutorial/DA_TutorialCatalog'
IMCS = ['/Game/REBoarGetch/Input/IMC_Default', '/Game/REBoarGetch/Input/IMC_Global']
PREFIX = 'Tutorial.Stage01.'
UNASSIGNED = '未設定'  # UBoarInputDisplayLibrary::GetUnassignedLabel と同じ文言（Pythonから呼べないため）

P = unreal.BoarTutorialPresentation
KIND = {P.CONTROL_GUIDE: 0, P.COMMUNICATION: 1, P.MENU_FOCUS: 2}

# name, TutorialId, 入力表記の種類（kbm/pad）
SHOTS = [
    ('0_OpenPause_kbm', 'OpenPause', 'kbm'),
    ('0_OpenPause_pad', 'OpenPause', 'pad'),
    ('1_EquipNet_kbm', 'EquipNet', 'kbm'),
    ('1_EquipNet_pad', 'EquipNet', 'pad'),
    ('2_LoadoutFocus_pause', 'LoadoutFocus', 'kbm'),
    ('3_UseNet_kbm', 'UseNet', 'kbm'),
    ('3_UseNet_pad', 'UseNet', 'pad'),
    ('4_Controls', 'Controls', 'kbm'),
    ('5_ApproachBoar_kbm', 'ApproachBoar', 'kbm'),
    ('6_FirstCapture_pad', 'FirstCapture', 'pad'),
    ('7_CageDamage_kbm', 'CageDamage', 'kbm'),
    ('8_HealPickup_pad', 'HealPickup', 'pad'),
    ('9_CoinReward', 'CoinReward', 'kbm'),
]

rep = {'shots': {}}
TARGET_COUNT = unreal.load_asset('/Game/REBoarGetch/DataAssets/StageConfig/DA_Stage01Config').get_editor_property('target_capture_count')


def is_gamepad(key):
    return 'gamepad' in str(key.get_editor_property('key_name')).lower()


def input_label(action, pad):
    """ゲームと同じ表記関数（GetKeyLabel）で、IMC_Default・IMC_Globalの割り当てを並べる。"""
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


def render(widget, name):
    path = os.path.join(OUT, name + '.png')
    ok = L.render_widget_to_png(widget, unreal.Vector2D(1920, 1080), path, DT, 60, BACKGROUND, 1.0)
    unreal.log_warning('[Stage01Render] %s (%s)' % (name, ok))


def main():
    os.makedirs(OUT, exist_ok=True)
    unreal.SystemLibrary.execute_console_command(None, 'Boar.UI.CRT 1')
    catalog = unreal.load_asset(CATALOG)
    defs = {str(d.get_editor_property('tutorial_id')): d for d in catalog.get_editor_property('definitions')}
    cls = unreal.load_class(None, TUTORIAL)
    tmp = os.path.join(OUT, 'tmp.png')

    # 起動直後の1枚目は枠のTextureが間に合わず抜けることがあるため、同じ背景で捨てる1枚を先に描く。
    warm = L.create_verification_widget(cls)
    L.render_widget_to_png(warm, unreal.Vector2D(1920, 1080), tmp, DT, 1, BACKGROUND, 1.0)
    L.show_verification_tutorial(warm, 1, 'warm', '', '○', False, True, True, None, 'None')
    L.render_widget_to_png(warm, unreal.Vector2D(1920, 1080), tmp, DT, 30, BACKGROUND, 1.0)
    warm.remove_from_parent()

    for name, short, device in SHOTS:
        d = defs.get(PREFIX + short)
        if d is None:
            unreal.log_error('[Stage01Render] definition missing: ' + short)
            continue
        pad = device == 'pad'
        kind = KIND[d.get_editor_property('presentation')]
        # 表示時と同じく、目標捕獲数はStage 1の設定から差し込む。
        msg = str(d.get_editor_property('message')).replace('{TargetCaptureCount}', str(TARGET_COUNT))
        key = input_label(d.get_editor_property('input_action'), pad)
        if '{Input}' in msg:
            # 入力表記を本文に埋め込む説明は、チップを出さない（ゲームの表示と同じ）。
            msg, key = msg.replace('{Input}', key), ''
        pauses = d.get_editor_property('pauses_gameplay')
        confirmable = pauses and d.get_editor_property('completion') == unreal.BoarTutorialCompletion.CONFIRM and kind != 2
        confirm = ('○' if pad else '左クリック') if confirmable else ''
        mouse = confirmable and not pad
        rep['shots'][name] = {'id': short, 'kind': kind, 'input': key, 'confirm': confirm, 'pauses': pauses}

        if kind == 2:
            # Pause Menuの［装備］Buttonを指す（本番のFocusTargetIdはPause.Loadout）。
            pause_cls = unreal.load_class(None, PAUSE)
            target = unreal.get_default_object(pause_cls).get_editor_property('loadout_button_name')
            pause = L.create_verification_widget(pause_cls)
            L.render_widget_to_png(pause, unreal.Vector2D(1920, 1080), tmp, DT, 1, BACKGROUND, 1.0)
            tut = L.create_verification_widget(cls)
            if not L.show_verification_tutorial(tut, 2, msg, '', '', False, False, False, pause, target):
                unreal.log_error('[Stage01Render] focus target not found')
                continue
            render(pause, name)
            pause.remove_from_parent()
            tut.remove_from_parent()
            continue

        w = L.create_verification_widget(cls)
        L.render_widget_to_png(w, unreal.Vector2D(1920, 1080), tmp, DT, 1, BACKGROUND, 1.0)
        # 見出し・アイコンを持つ通信（ギアチップの初回説明）は、定義をそのまま渡して描く。
        shown = L.show_verification_communication(w, d) if str(d.get_editor_property('header')) else \
            L.show_verification_tutorial(w, kind, msg, key, confirm, mouse, confirmable, pauses, None, 'None')
        if not shown:
            unreal.log_error('[Stage01Render] show failed: ' + name)
            continue
        render(w, name)
        w.remove_from_parent()

    if os.path.exists(tmp):
        os.remove(tmp)
    with open(os.path.join(OUT, 'render_stage01.json'), 'w', encoding='utf-8') as f:
        json.dump(rep, f, ensure_ascii=False, indent=1)
    unreal.SystemLibrary.execute_console_command(None, 'Boar.UI.CRT -1')
    unreal.log_warning('[Stage01Render] COMPLETE')


try:
    main()
finally:
    if '-RetroQuit' in unreal.SystemLibrary.get_command_line():
        unreal.SystemLibrary.quit_editor()
