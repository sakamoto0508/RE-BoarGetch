"""ギアチップの初回説明と、左上の「今の目的」を本番の文言（DA_TutorialCatalog）でPNGへ描画する確認用スクリプト。

  sh Tools/Verification/run_ue_gui.sh C:/UnrealGames/REBoarGetch/SourceArt/Tutorial/Scripts/render_objective_guide.py

出力: Saved/Verification/ObjectiveGuide/<name>.png。{Current}・{Required} は、必要数をガジェットの定義から、所持数を同じ数として埋める。
"""
import os
import unreal

L = unreal.BoarUIAuthoringLibrary
DT = 1.0 / 60.0
ROOT = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())
OUT = os.path.join(ROOT, 'Saved', 'Verification', 'ObjectiveGuide')
STAGE_BG = os.path.join(ROOT, 'SourceArt', 'StageIntroduction', 'Screenshots', 'L_Stage01', '3_landmark1_mid.png')
LOBBY_BG = os.path.join(ROOT, 'Saved', 'Screenshots', 'Retro', '20261023_183456_plaza_mid_ps1.png')
SIZE = unreal.Vector2D(1920, 1080)


def draw(cls, show, path, background):
    # 1回目の描画でWidgetの参照と枠のTextureが揃う。
    w = L.create_verification_widget(cls)
    L.render_widget_to_png(w, SIZE, path, DT, 30, background, 1.0)
    show(w)
    ok = L.render_widget_to_png(w, SIZE, path, DT, 90, background, 1.0)
    w.remove_from_parent()
    unreal.log_warning('[ObjectiveRender] %s (%s)' % (path, ok))


def main():
    os.makedirs(OUT, exist_ok=True)
    unreal.SystemLibrary.execute_console_command(None, 'Boar.UI.CRT 1')
    lobby = LOBBY_BG if os.path.exists(LOBBY_BG) else STAGE_BG
    catalog = unreal.load_asset('/Game/REBoarGetch/Levels/Tutorial/DA_TutorialCatalog')
    required = unreal.load_asset('/Game/REBoarGetch/DataAssets/Gadget/DA_Gadget_BoarRadar').get_editor_property('required_special_coin_count')
    tut = unreal.load_class(None, '/Game/REBoarGetch/BP/WBP/Tutorial/WBP_Tutorial_CRT.WBP_Tutorial_CRT_C')
    hud = unreal.load_class(None, '/Game/REBoarGetch/BP/WBP/Lobby/WBP_LobbyHUD_CRT.WBP_LobbyHUD_CRT_C')
    chip = [d for d in catalog.get_editor_property('definitions') if str(d.get_editor_property('tutorial_id')) == 'Tutorial.Stage01.CoinReward'][0]
    draw(tut, lambda w: L.show_verification_communication(w, chip), os.path.join(OUT, '0_warmup.png'), STAGE_BG)
    draw(tut, lambda w: L.show_verification_communication(w, chip), os.path.join(OUT, '1_GearChip.png'), STAGE_BG)
    for i, g in enumerate(catalog.get_editor_property('objective_guides')):
        hint = str(g.get_editor_property('hint')).replace('{Current}', str(required)).replace('{Required}', str(required))
        draw(hud, lambda w: w.set_objective(g.get_editor_property('title'), unreal.Text(hint)), os.path.join(OUT, 'objective_%d.png' % i), lobby)
    draw(hud, lambda w: w.set_objective(unreal.Text(''), unreal.Text('')), os.path.join(OUT, 'objective_default.png'), lobby)
    unreal.SystemLibrary.execute_console_command(None, 'Boar.UI.CRT -1')


main()
