"""目的地マーカーを、Lobbyの固定カメラの撮影に重ねてPNGへ描画する確認用スクリプト（PIEを使わない）。

  sh Tools/Verification/run_ue_gui.sh .../SourceArt/HubGate/Scripts/capture_editor_views.py -HubCapTag=labguide2 -HubCapSet=labguide
  sh Tools/Verification/run_ue_gui.sh C:/UnrealGames/REBoarGetch/SourceArt/CRTUI/Scripts/render_destination_marker.py

背景と同じカメラ（capture_editor_views.py の LABGUIDE_CAMS、水平画角90度）から、施設のBPに置いた位置を指す。置き方の計算はゲームと同じ。
出力: Saved/Verification/DestinationMarker/<cam>.png
"""
import os
import re
import unreal

L = unreal.BoarUIAuthoringLibrary
ROOT = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())
OUT = os.path.join(ROOT, 'Saved', 'Verification', 'DestinationMarker')
BACK = os.path.join(ROOT, 'SourceArt', 'HubGate', 'Screenshots', 'artpass', 'labguide2')
SIZE = unreal.Vector2D(1920, 1080)
DT = 1.0 / 60.0


def main():
    os.makedirs(OUT, exist_ok=True)
    unreal.EditorLoadingAndSavingUtils.load_map('/Game/REBoarGetch/Levels/Lobby/L_Lobby_Redesign')
    portal = next(a for a in unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors()
                  if isinstance(a, unreal.HubPortal) and a.get_components_by_tag(unreal.SceneComponent, 'PortalGuideMarker'))
    target = portal.get_components_by_tag(unreal.SceneComponent, 'PortalGuideMarker')[0].get_world_location()
    label = portal.get_editor_property('guide_marker_label')
    unreal.log_warning('[MarkerRender] target=%s label=%s' % (target, label))
    unreal.SystemLibrary.execute_console_command(None, 'Boar.UI.CRT 1')
    guide = [g for g in unreal.load_asset('/Game/REBoarGetch/Levels/Tutorial/DA_TutorialCatalog').get_editor_property('objective_guides')
             if g.get_editor_property('objective') == unreal.BoarObjectiveGuide.GO_TO_GADGET_LAB][0]
    hud = unreal.load_class(None, '/Game/REBoarGetch/BP/WBP/Lobby/WBP_LobbyHUD_CRT.WBP_LobbyHUD_CRT_C')
    src = open(os.path.join(ROOT, 'SourceArt', 'HubGate', 'Scripts', 'capture_editor_views.py'), encoding='utf-8').read()
    cams = eval('{' + re.search(r'LABGUIDE_CAMS = \{[^\n]*\n(.*?)\n\}', src, re.S).group(1) + '}')
    for name, (loc, pitch, yaw) in cams.items():
        back = os.path.join(BACK, name + '.png')
        path = os.path.join(OUT, name + '.png')
        w = L.create_verification_widget(hud)
        L.render_widget_to_png(w, SIZE, path, DT, 30, back, 1.0)
        w.set_objective(guide.get_editor_property('title'), guide.get_editor_property('hint'))
        shown = L.show_verification_destination_marker(w, label, target, unreal.Vector(*loc),
                                                       unreal.Rotator(roll=0.0, pitch=pitch, yaw=yaw), 90.0, SIZE)
        ok = L.render_widget_to_png(w, SIZE, path, DT, 90, back, 1.0)
        w.remove_from_parent()
        unreal.log_warning('[MarkerRender] %s shown=%s ok=%s' % (name, shown, ok))
    unreal.SystemLibrary.execute_console_command(None, 'Boar.UI.CRT -1')


try:
    main()
finally:
    if '-RetroQuit' in unreal.SystemLibrary.get_command_line():
        unreal.SystemLibrary.quit_editor()
