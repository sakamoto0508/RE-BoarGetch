"""ガジェットギアの装備画面（研究所のタブ3つ・Pauseの装備画面）をPNGへ描画する確認用スクリプトです。

  sh Tools/Verification/run_ue_gui.sh C:/UnrealGames/REBoarGetch/SourceArt/CRTUI/Scripts/render_gadget_loadout.py

出力: Saved/Verification/LoadoutTabs/<name>.png
画面の文言・状態はPresenterとSubsystemの実際の表示データ（メモリ上だけの仮の進行。ディスクのセーブは読み書きしない）から作ります。
フォーカスの黄色い枠は、Slateのフォーカスが無いオフスクリーン撮影のため FocusVerificationLoadoutEntry で再現します。
"""
import json
import os
import unreal

L = unreal.BoarUIAuthoringLibrary
DT = 1.0 / 60.0
ROOT = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())
OUT = os.path.join(ROOT, 'Saved', 'Verification', 'LoadoutTabs')
LAB_BG = os.path.join(ROOT, 'Saved', 'Verification', 'Phase8A', 'portal', 'unselected_overview_guide.png')
STAGE_BG = os.path.join(ROOT, 'SourceArt', 'RadarTest', 'Screenshots', 'art', 'c3_start_tps.png')
LOADOUT = '/Game/REBoarGetch/BP/WBP/Gameplay/WBP_GadgetLoadout_CRT.WBP_GadgetLoadout_CRT_C'
GAME_INSTANCE = '/Game/REBoarGetch/BP/Core/BP_BoarGameInstance.BP_BoarGameInstance_C'
NET, RADAR = 'Net', 'BoarRadar'
LONG_STATE = 'ギアチップが足りません（必要 12枚 ／ 累計 3枚・あと 9枚）。ステージでギアチップを集めよう。長い説明が入っても枠の中で折り返して表示されることを確かめるための文です。'
LONG_DESC = ('使用ボタンを押している間、近くのイノシシに反応する。正面に捉えるほど反応が強くなる。'
             '反応の強さは画面下の波形と音の間隔で分かり、離れるほど弱くなる。障害物の向こうにいるイノシシにも反応するが、'
             '高さの違いは分からないので、反応が強い方向へ少しずつ進んで確かめよう。説明が長いときはスクロールして読める。')

# name, Lab?, 最初のタブ, 解放済み, ギアチップ, Test対象, 装備, ゲームパッド表記, 操作（関数名, 引数）, フォーカス（一覧, 番号）, 画面サイズ, 倍率, 背景, 文字の差し替え
SHOTS = [
    ('01_lab_equip_kbm', True, 0, [NET, RADAR], 1, None, [NET, RADAR, None, None], False, [('ChooseSlot', 1)], ('Candidates', 2), (1920, 1080), 1.0, LAB_BG, {}),
    ('02_lab_equip_pad', True, 0, [NET, RADAR], 1, None, [NET, None, None, None], True, [], ('Slots', 1), (1920, 1080), 1.0, LAB_BG, {}),
    ('03_lab_unlock_locked', True, 1, [NET], 0, None, [NET, None, None, None], False, [], ('Candidates', 1), (1920, 1080), 1.0, LAB_BG, {}),
    ('04_lab_unlock_unlockable', True, 1, [NET], 1, None, [NET, None, None, None], True, [], ('Candidates', 1), (1920, 1080), 1.0, LAB_BG, {}),
    ('05_lab_unlock_unlocked', True, 1, [NET, RADAR], 1, None, [NET, None, None, None], False, [], ('Candidates', 1), (1920, 1080), 1.0, LAB_BG, {}),
    ('06_lab_test', True, 2, [NET, RADAR], 1, RADAR, [NET, None, None, None], True, [], ('Candidates', 1), (1920, 1080), 1.0, LAB_BG, {}),
    ('07_pause_equip_kbm', False, 0, [NET], 0, None, [NET, None, None, None], False, [], ('Slots', 0), (1920, 1080), 1.0, STAGE_BG, {}),
    ('08_pause_equip_pad', False, 0, [NET, RADAR], 1, None, [NET, RADAR, None, None], True, [('ChooseSlot', 2)], ('Candidates', 2), (1920, 1080), 1.0, STAGE_BG, {}),
    ('09_lab_unlock_long_720p', True, 1, [NET], 0, None, [NET, None, None, None], False, [], ('Candidates', 1), (1280, 720), 720.0 / 1080.0, LAB_BG,
     {'Text_DetailState': LONG_STATE, 'Text_DetailDescription': LONG_DESC}),
    ('10_lab_unlock_long_1440p', True, 1, [NET], 0, None, [NET, None, None, None], True, [], ('Candidates', 1), (2560, 1440), 1440.0 / 1080.0, LAB_BG,
     {'Text_DetailState': LONG_STATE, 'Text_DetailDescription': LONG_DESC}),
    # 紹介画像が未設定のとき：ボアレーダーは画像もアイコンも無し（共通のPlaceholder）、アミは画像だけ無し（HUD用アイコン）。
    ('11_fallback_placeholder', True, 1, [NET], 0, None, [NET, None, None, None], False, [], ('Candidates', 1), (1920, 1080), 1.0, LAB_BG, {}),
    ('12_fallback_icon', True, 0, [NET, RADAR], 1, None, [NET, None, None, None], False, [], ('Slots', 0), (1920, 1080), 1.0, LAB_BG, {}),
]
# 撮影の間だけ（保存しない）定義から外す表示用の画像：GadgetId -> 外すProperty。
STRIP = {
    '11_fallback_placeholder': {RADAR: ('portrait_image', 'display_icon')},
    '12_fallback_icon': {NET: ('portrait_image',)},
}
GADGETS = {NET: '/Game/REBoarGetch/DataAssets/Gadget/DA_Gadget', RADAR: '/Game/REBoarGetch/DataAssets/Gadget/DA_Gadget_BoarRadar'}

rep = {'shots': {}}


def strip(name):
    """STRIPの画像を外し、元へ戻す関数を返します（Assetは保存しません）。"""
    saved = []
    for gid, props in STRIP.get(name, {}).items():
        d = unreal.load_asset(GADGETS[gid])
        for prop in props:
            saved.append((d, prop, d.get_editor_property(prop)))
            d.set_editor_property(prop, None)

    def restore():
        for d, prop, value in saved:
            d.set_editor_property(prop, value)
    return restore


def main():
    os.makedirs(OUT, exist_ok=True)
    unreal.SystemLibrary.execute_console_command(None, 'Boar.UI.CRT 1')
    cls = unreal.load_class(None, LOADOUT)
    gi = unreal.load_class(None, GAME_INSTANCE)
    tmp = os.path.join(OUT, 'tmp.png')
    # 最初の画面は枠のTextureの読込が間に合わず抜けるため、同じ条件で捨てる1枚を先に撮る。
    warmup = ('_warmup',) + SHOTS[0][1:]
    for name, lab, tab, unlocked, chips, test, loadout, pad, calls, focus, size, scale, bg, texts in [warmup] + SHOTS:
        restore = strip(name)
        w = L.create_verification_loadout(cls, gi, lab, tab, unlocked, chips, test or 'None',
                                          [x or 'None' for x in loadout], pad)
        if w is None:
            restore()
            rep['shots'][name] = {'error': 'create failed'}
            unreal.log_error('[LoadoutRender] create failed: ' + name)
            continue
        # 1枚目は枠のTextureが間に合わず抜けることがあるため、捨てる1枚を先に描く。
        L.render_widget_to_png(w, unreal.Vector2D(*size), tmp, DT, 2, bg, scale)
        for func, arg in calls:
            L.call_verification_function_with_int(w, func, arg)
        ok_focus = L.focus_verification_loadout_entry(w, focus[0], focus[1])
        for text_name, value in texts.items():
            L.set_verification_text(w, text_name, unreal.Text(value))
        path = tmp if name == '_warmup' else os.path.join(OUT, name + '.png')
        ok = L.render_widget_to_png(w, unreal.Vector2D(*size), path, DT, 120, bg, scale)
        rep['shots'][name] = {'ok': ok, 'focus': ok_focus}
        unreal.log_warning('[LoadoutRender] %s (%s)' % (name, ok))
        w.remove_from_parent()
        L.end_verification_loadout()
        restore()
    if os.path.exists(tmp):
        os.remove(tmp)
    with open(os.path.join(OUT, 'render_gadget_loadout.json'), 'w', encoding='utf-8') as f:
        json.dump(rep, f, ensure_ascii=False, indent=1)
    unreal.SystemLibrary.execute_console_command(None, 'Boar.UI.CRT -1')
    unreal.log_warning('[LoadoutRender] COMPLETE')


try:
    main()
finally:
    L.end_verification_loadout()
    if '-RetroQuit' in unreal.SystemLibrary.get_command_line():
        unreal.SystemLibrary.quit_editor()
