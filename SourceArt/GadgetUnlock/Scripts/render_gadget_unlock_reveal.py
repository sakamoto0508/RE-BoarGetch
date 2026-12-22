"""ガジェットギア解放演出の確認画像（各段階）をPNGへ描画します（オフスクリーン、PIE不要）。

  sh Tools/Verification/run_ue_gui.sh C:/UnrealGames/REBoarGetch/SourceArt/GadgetUnlock/Scripts/render_gadget_unlock_reveal.py

出力: Saved/Verification/GadgetUnlock/<name>.png
背景は研究所の装備画面（解放タブ、ボアレーダーを選んだ状態）。演出の内容は装備画面の実際の表示データ（ガジェット定義）から作り、
解放・保存はしません（メモリ上だけの仮の進行）。各画像は、指定の時刻の少し前から数フレーム進めて撮ります。
"""
import json
import os
import unreal

L = unreal.BoarUIAuthoringLibrary
DT = 1.0 / 60.0
PREROLL = 12
ROOT = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())
OUT = os.path.join(ROOT, 'Saved', 'Verification', 'GadgetUnlock')
LAB_BG = os.path.join(ROOT, 'Saved', 'Verification', 'Phase8A', 'portal', 'unselected_overview_guide.png')
LOADOUT = '/Game/REBoarGetch/BP/WBP/Gameplay/WBP_GadgetLoadout_CRT.WBP_GadgetLoadout_CRT_C'
REVEAL = '/Game/REBoarGetch/BP/WBP/Gameplay/WBP_GadgetUnlockReveal_CRT.WBP_GadgetUnlockReveal_CRT_C'
GAME_INSTANCE = '/Game/REBoarGetch/BP/Core/BP_BoarGameInstance.BP_BoarGameInstance_C'
RADAR_DA = '/Game/REBoarGetch/DataAssets/Gadget/DA_Gadget_BoarRadar'
NET, RADAR = 'Net', 'BoarRadar'
LONG_DESC = ('使用ボタンを押している間、近くのイノシシに反応する。正面に捉えるほど反応が強くなる。'
             '反応の強さは画面下の波形と音の間隔で分かり、離れるほど弱くなる。障害物の向こうにいるイノシシにも反応するが、'
             '高さの違いは分からないので、反応が強い方向へ少しずつ進んで確かめよう。長い説明でも枠の中で折り返す。')

# name, 時刻（秒）, ゲームパッド表記, 画面サイズ, 倍率, 紹介画像を外す, 説明の差し替え
SHOTS = [
    ('01_authenticating', 0.45, False, (1920, 1080), 1.0, False, None),
    ('02_hologram_building', 1.05, False, (1920, 1080), 1.0, False, None),
    ('03_hologram_complete', 1.58, False, (1920, 1080), 1.0, False, None),
    ('04_materializing', 1.90, False, (1920, 1080), 1.0, False, None),
    ('05_unlock_success', 2.32, False, (1920, 1080), 1.0, False, None),
    ('06_introduce_kbm', 3.4, False, (1920, 1080), 1.0, False, None),
    ('07_introduce_pad', 3.4, True, (1920, 1080), 1.0, False, None),
    ('08_fallback_placeholder', 3.4, False, (1920, 1080), 1.0, True, None),
    ('09_long_description_720p', 3.4, False, (1280, 720), 720.0 / 1080.0, False, LONG_DESC),
]
rep = {'shots': {}}


def render_case(cls, reveal_cls, gi, name, t, pad, size, scale, strip, desc, bg_path):
    radar = unreal.load_asset(RADAR_DA)
    saved = (radar.get_editor_property('portrait_image'), radar.get_editor_property('display_icon'))
    if strip:
        radar.set_editor_property('portrait_image', None)
        radar.set_editor_property('display_icon', None)
    try:
        lo = L.create_verification_loadout(cls, gi, True, 1, [NET, RADAR], 1, 'None', [NET, 'None', 'None', 'None'], pad)
        if lo is None:
            return {'error': 'loadout'}
        L.render_widget_to_png(lo, unreal.Vector2D(*size), bg_path, DT, 2, LAB_BG, scale)
        # 演出の表示データは、装備画面が表示されている間（Presenterがある間）に受け取る。
        rv = L.create_verification_unlock_reveal(lo, reveal_cls)
        if rv is None or not L.seek_verification_unlock_reveal(rv, lo, RADAR, 0.0, pad):
            return {'error': 'reveal'}
        L.focus_verification_loadout_entry(lo, 'Candidates', 1)
        L.render_widget_to_png(lo, unreal.Vector2D(*size), bg_path, DT, 60, LAB_BG, scale)
        # 1枚目は部品の作成（NativeConstruct）とTextureの読込のために捨てる。
        L.render_widget_to_png(rv, unreal.Vector2D(*size), os.path.join(OUT, 'tmp.png'), DT, 2, bg_path, scale)
        ok_seek = L.seek_verification_unlock_reveal(rv, lo, RADAR, max(0.0, t - PREROLL * DT), pad)
        if desc:
            L.set_verification_text(rv, 'Text_GadgetDescription', unreal.Text(desc))
        ok = L.render_widget_to_png(rv, unreal.Vector2D(*size), os.path.join(OUT, name + '.png'), DT, PREROLL, bg_path, scale)
        lo.remove_from_parent()
        return {'ok': ok, 'seek': ok_seek, 'time': t}
    finally:
        L.end_verification_loadout()
        radar.set_editor_property('portrait_image', saved[0])
        radar.set_editor_property('display_icon', saved[1])


def main():
    os.makedirs(OUT, exist_ok=True)
    unreal.SystemLibrary.execute_console_command(None, 'Boar.UI.CRT 1')
    cls = unreal.load_class(None, LOADOUT)
    reveal_cls = unreal.load_class(None, REVEAL)
    gi = unreal.load_class(None, GAME_INSTANCE)
    bg_path = os.path.join(OUT, 'background.png')
    # 最初の撮影はTextureの読込が間に合わず抜けるため、同じ条件で捨てる1回を先に行う。
    render_case(cls, reveal_cls, gi, '_warmup', SHOTS[-4][1], False, (1920, 1080), 1.0, False, None, bg_path)
    for name, t, pad, size, scale, strip, desc in SHOTS:
        rep['shots'][name] = render_case(cls, reveal_cls, gi, name, t, pad, size, scale, strip, desc, bg_path)
        unreal.log_warning('[UnlockRender] %s %s' % (name, rep['shots'][name]))
    for p in ('tmp.png', '_warmup.png'):
        if os.path.exists(os.path.join(OUT, p)):
            os.remove(os.path.join(OUT, p))
    with open(os.path.join(OUT, 'render_gadget_unlock_reveal.json'), 'w', encoding='utf-8') as f:
        json.dump(rep, f, ensure_ascii=False, indent=1)
    unreal.SystemLibrary.execute_console_command(None, 'Boar.UI.CRT -1')
    unreal.log_warning('[UnlockRender] COMPLETE')


try:
    main()
finally:
    L.end_verification_loadout()
    if '-RetroQuit' in unreal.SystemLibrary.get_command_line():
        unreal.SystemLibrary.quit_editor()
