"""研究所の試用タブの左列（試用プレビュー）をPNGへ描画する確認用スクリプトです。

  sh Tools/Verification/run_ue_gui.sh C:/UnrealGames/REBoarGetch/SourceArt/GadgetPreview/Scripts/render_gadget_preview.py

出力: Saved/Verification/GadgetPreview/<name>.png（アミの映像は時刻を変えて複数枚）。ディスクのセーブは読み書きしない。
"""
import os
import time
import unreal

L = unreal.BoarUIAuthoringLibrary
ROOT = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())
OUT = os.path.join(ROOT, 'Saved', 'Verification', 'GadgetPreview')
BG = os.path.join(ROOT, 'SourceArt', 'RadarTest', 'Screenshots', 'art', 'c3_start_tps.png')
LOADOUT = '/Game/REBoarGetch/BP/WBP/Gameplay/WBP_GadgetLoadout_CRT.WBP_GadgetLoadout_CRT_C'
GAME_INSTANCE = '/Game/REBoarGetch/BP/Core/BP_BoarGameInstance.BP_BoarGameInstance_C'
SIZE = (1920, 1080)
ALL = ['Net', 'BoarRadar']
# 名前, タブ, フォーカスする候補, 撮る枚数, 解放済みのガジェット, ギアチップの枚数
SHOTS = [('test_net', 2, 1, 2, ALL, 2), ('test_radar', 2, 2, 4, ALL, 2), ('test_clear', 2, 0, 1, ALL, 2),
         ('unlock_done', 1, 0, 1, ALL, 2), ('unlock_locked', 1, 1, 2, ['Net'], 0), ('unlock_ready', 1, 1, 1, ['Net'], 2)]


def draw(widget, name, frames):
    return L.render_widget_to_png(widget, unreal.Vector2D(*SIZE), os.path.join(OUT, name + '.png'), 1.0 / 60.0, frames, BG, 1.0)


def main():
    os.makedirs(OUT, exist_ok=True)
    unreal.SystemLibrary.execute_console_command(None, 'Boar.UI.CRT 1')
    cls, gi = unreal.load_class(None, LOADOUT), unreal.load_class(None, GAME_INSTANCE)
    for name, tab, index, count, unlocked, chips in [('_warmup', 2, 1, 1, ALL, 2)] + SHOTS:
        w = L.create_verification_loadout(cls, gi, True, tab, unlocked, chips, 'Net', ['Net', 'None', 'None', 'None'], False)
        draw(w, '_warmup', 2)
        focused = L.focus_verification_loadout_entry(w, 'Candidates', index)
        for i in range(count):
            time.sleep(0.65 if count > 1 else 0.0)   # 映像は実時間で進むため、間を空けて別のコマを撮る
            label = name if count == 1 else '%s_%d' % (name, i)
            ok = draw(w, label, 90)
            unreal.log_warning('[GadgetPreviewRender] %s ok=%s focus=%s t=%.2f' % (label, ok, focused, time.monotonic()))
        w.remove_from_parent()
        L.end_verification_loadout()
    os.remove(os.path.join(OUT, '_warmup.png'))
    unreal.SystemLibrary.execute_console_command(None, 'Boar.UI.CRT -1')
    unreal.log_warning('[GadgetPreviewRender] COMPLETE')


try:
    main()
finally:
    L.end_verification_loadout()
    if '-RetroQuit' in unreal.SystemLibrary.get_command_line():
        unreal.SystemLibrary.quit_editor()
