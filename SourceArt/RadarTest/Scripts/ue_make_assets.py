"""Gameplay assets for the Boar Radar test level (headless commandlet; run with the editor closed). Re-runnable.
1. BP_GM_GadgetTest_Radar (parent ABoarGadgetTrialGameMode): same player controller / pawn / HUD / state classes as
   BP_GM_GadgetTest_Net, test slots Slot 1 = BP_BoarRadarGadget, Slot 2 = BP_NetGadget. BP_GM_GadgetTest_Net is only read.
2. BP_Portal_TestReturnToLab: copy of BP_Portal_LabReturnToLobby_GadgetArtPass (the gadget-lab gate with its return
   field) whose class destination is the Gadget Lab, with the transition style of the Net test's return portal.
   The source BP is never changed. bClearTestTargetOnTravel stays false (instance-only, default) so the lab keeps the selection.
Writes ../Logs/ue_make_assets.json."""
import os, json, traceback, unreal

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
GM_DIR, GM = '/Game/REBoarGetch/BP/Lobby', 'BP_GM_GadgetTest_Radar'
NET_GM = '/Game/REBoarGetch/BP/Lobby/BP_GM_GadgetTest_Net'
PORTAL_SRC = '/Game/REBoarGetch/BP/Lobby/BP_Portal_LabReturnToLobby_GadgetArtPass'
PORTAL_DST = '/Game/REBoarGetch/BP/Lobby/BP_Portal_TestReturnToLab'
LAB = '/Game/REBoarGetch/Levels/GadgetLab/L_GadgetLab_Redesign_ArtPass'
NET_LEVEL = '/Game/REBoarGetch/Levels/Test/L_GadgetTest_Net'
RADAR = '/Game/REBoarGetch/BP/Gadget/BP_BoarRadarGadget.BP_BoarRadarGadget_C'
NET = '/Game/REBoarGetch/BP/Gadget/BP_NetGadget.BP_NetGadget_C'
COPY = ['player_controller_class', 'default_pawn_class', 'hud_class', 'game_state_class', 'player_state_class',
        'spectator_class', 'game_session_class']
eal = unreal.EditorAssetLibrary
rep = {}


def make_gm():
    path = GM_DIR + '/' + GM
    if not eal.does_asset_exist(path):
        f = unreal.BlueprintFactory()
        f.set_editor_property('parent_class', unreal.BoarGadgetTrialGameMode)
        bp = unreal.AssetToolsHelpers.get_asset_tools().create_asset(GM, GM_DIR, unreal.Blueprint, f)
        assert bp, 'create failed'
        rep['gm_created'] = True
    bp = unreal.load_asset(path)
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    cdo = unreal.get_default_object(bp.generated_class())
    net = unreal.get_default_object(unreal.load_asset(NET_GM).generated_class())
    for k in COPY:
        cdo.set_editor_property(k, net.get_editor_property(k))
    cdo.set_editor_property('test_gadget_slots', [unreal.load_class(None, RADAR), unreal.load_class(None, NET)])
    assert eal.save_loaded_asset(bp, False)
    rep['gm'] = {k: str(cdo.get_editor_property(k)) for k in COPY + ['test_gadget_slots', 'gadget_test', 'test_gadget_class']}


def net_return_style():
    unreal.EditorLoadingAndSavingUtils.load_map(NET_LEVEL)
    for a in unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors():
        if a.get_actor_label() == 'ReturnToGadgetLab':
            return {k: a.get_editor_property(k) for k in ['transition_style', 'override_transition', 'transition',
                                                          'destination', 'destination_asset']}
    raise RuntimeError('ReturnToGadgetLab not found')


def make_portal(style):
    if not eal.does_asset_exist(PORTAL_DST):
        assert eal.duplicate_asset(PORTAL_SRC, PORTAL_DST)
        rep['portal_created'] = True
    bp = unreal.load_asset(PORTAL_DST)
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    cdo = unreal.get_default_object(bp.generated_class())
    cdo.set_editor_property('destination', unreal.load_asset(LAB))
    cdo.set_editor_property('destination_asset', style['destination_asset'])
    for k in ('transition_style', 'override_transition', 'transition'):
        cdo.set_editor_property(k, style[k])
    assert eal.save_loaded_asset(bp, False)
    rep['portal'] = {k: str(cdo.get_editor_property(k)) for k in ['action', 'destination', 'use_class_destination',
                     'transition_style', 'override_transition', 'clear_test_target_on_travel', 'requires_interaction']}


try:
    make_gm()
    style = net_return_style()
    rep['net_return'] = {k: str(v) for k, v in style.items()}
    make_portal(style)
    rep['ok'] = True
except Exception:
    rep['error'] = traceback.format_exc()
os.makedirs(os.path.join(ROOT, 'Logs'), exist_ok=True)
open(os.path.join(ROOT, 'Logs', 'ue_make_assets.json'), 'w', encoding='utf-8').write(json.dumps(rep, indent=1, ensure_ascii=False))
unreal.log_warning('[RadarTest] assets COMPLETE')
