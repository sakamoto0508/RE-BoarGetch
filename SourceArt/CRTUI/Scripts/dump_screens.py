"""CRT UI：対象画面のWidget Tree・Graph・Class Defaults・Material Parameterを書き出す調査スクリプト（何も変更しません）。

  bash Plugins/ActionCameraFramework/Scripts/RunEditorPython.sh SourceArt/CRTUI/Scripts/dump_screens.py
出力: Saved/Verification/CRTUI/dump_screens.txt
"""
import pathlib
import unreal

L = unreal.BoarUIAuthoringLibrary
MEL = unreal.MaterialEditingLibrary
ROOT = pathlib.Path(unreal.Paths.project_dir()).resolve()
WIDGETS = [
    '/Game/BP/Widget/WBP_PauseMenu', '/Game/BP/Widget/WBP_HoloActionFrame', '/Game/BP/Widget/WBP_LobbyExitConfirmation',
    '/Game/BP/Widget/WBP_Result', '/Game/BP/Widget/WBP_ResultBoarCard', '/Game/BP/Widget/WBP_StageClearBanner',
    '/Game/BP/Widget/WBP_GameOver', '/Game/BP/Widget/WBP_GameOverEffect',
]
MATERIALS = [
    '/Game/UI/Prototype/M_UI_FlowGlow', '/Game/UI/Prototype/MI_UI_FlowGlow_Button', '/Game/UI/Prototype/MI_UI_HoloPause_Panel_Prototype',
    '/Game/UI/GameOver/M_UI_GameOverNoise', '/Game/UI/GameOver/MI_UI_GameOverNoise', '/Game/UI/GameOver/M_UI_GameOverDash',
    '/Game/UI/GameOver/M_UI_GameOverEdge', '/Game/UI/GameOver/MI_UI_GameOverVignette', '/Game/UI/GameOver/MI_UI_GameOverFlash',
    '/Game/UI/CRT/MI_UI_CRT_Overlay_Weak', '/Game/UI/CRT/MI_UI_CRT_Overlay_Medium',
]
CDO_PROPS = {
    'BoarPauseWidget': ['resume_button_name', 'lobby_button_name', 'loadout_button_name', 'settings_button_name'],
    'BoarGameOverWidget': ['retry_button_widget_name', 'lobby_button_widget_name', 'normal_frame_texture', 'selected_frame_texture'],
    'BoarResultWidget': ['clear_time_text_widget_name', 'new_boar_count_text_widget_name', 'special_coin_count_text_widget_name',
                         'reveal_step_interval', 'world_fade_in_time', 'reveal_step_widget_names', 'late_reveal_widget_names'],
}

lines = []
for path in WIDGETS:
    bp = unreal.load_asset(path)
    if bp is None:
        lines.append('### %s : missing' % path)
        continue
    lines.append('### ' + path)
    lines.append(L.describe_widget_blueprint(bp))
    lines.append(L.describe_blueprint_graphs(bp))
    cdo = unreal.get_default_object(bp.generated_class())
    for cls, props in CDO_PROPS.items():
        if isinstance(cdo, getattr(unreal, cls, type(None))):
            for p in props:
                try:
                    lines.append('  cdo.%s = %s' % (p, cdo.get_editor_property(p)))
                except Exception as e:
                    lines.append('  cdo.%s : %s' % (p, e))
for path in MATERIALS:
    m = unreal.load_asset(path)
    if m is None:
        lines.append('### %s : missing' % path)
        continue
    lines.append('### %s (%s)' % (path, m.get_class().get_name()))
    for n in MEL.get_scalar_parameter_names(m):
        v = MEL.get_material_instance_scalar_parameter_value(m, n) if isinstance(m, unreal.MaterialInstance) else MEL.get_material_default_scalar_parameter_value(m, n)
        lines.append('  %s = %s' % (n, v))
    for n in MEL.get_texture_parameter_names(m):
        lines.append('  tex %s' % n)
(ROOT / 'Saved/Verification/CRTUI').mkdir(parents=True, exist_ok=True)
(ROOT / 'Saved/Verification/CRTUI/dump_screens.txt').write_text('\n'.join(str(x) for x in lines), encoding='utf-8')
unreal.log_warning('[CRTDump] COMPLETE')
