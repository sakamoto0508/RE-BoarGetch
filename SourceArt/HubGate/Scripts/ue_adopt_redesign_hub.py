"""Makes the redesigned hub the default (headless; run with the editor closed). Re-runnable.
The hub becomes: L_Lobby_Redesign <-> L_GadgetLab_Redesign_ArtPass / L_Archive_Redesign_ArtPass. The old levels
(L_Lobby, L_GadgetLab_Redesign, L_Archive_Redesign) and their BPs are kept as they are; nothing is deleted.
1. L_Lobby_Redesign: the Gadget Lab / Archive portal instances travel to the _ArtPass levels.
2. The _ArtPass levels: the return portal instances (and the defaults of their _ArtPass BPs) travel to L_Lobby_Redesign.
3. DA_Level_Lobby / _GadgetLab / _Archive point at the new levels (L_GadgetTest_Net returns through DA_Level_GadgetLab).
4. BP_BoarPlayerController.LobbyLevel (where the stages return to) -> L_Lobby_Redesign.
Project settings (GameDefaultMap, per-level BGM) live in Config/*.ini and are edited there, not here.
Writes Logs/ue_adopt_redesign_hub.json with the values before and after."""
import os, json, traceback, unreal

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
L = '/Game/REBoarGetch/Levels/'
LOBBY, GADGET, ARCHIVE = L + 'L_Lobby_Redesign', L + 'L_GadgetLab_Redesign_ArtPass', L + 'L_Archive_Redesign_ArtPass'
PORTALS = {  # level: {actor label: destination}
    LOBBY: {'GadgetLab_Portal': GADGET, 'Archive_Portal': ARCHIVE},
    GADGET: {'ReturnToLobby': LOBBY},
    ARCHIVE: {'ReturnToLobby': LOBBY},
}
BP_DEFAULTS = {'/Game/REBoarGetch/BP/Lobby/BP_Portal_LabReturnToLobby_GadgetArtPass': LOBBY,
               '/Game/REBoarGetch/BP/Lobby/BP_Portal_ReturnToLobby_ArchiveArtPass': LOBBY}
DATA = {'/Game/REBoarGetch/DataAssets/Level/DA_Level_Lobby': LOBBY, '/Game/REBoarGetch/DataAssets/Level/DA_Level_GadgetLab': GADGET,
        '/Game/REBoarGetch/DataAssets/Level/DA_Level_Archive': ARCHIVE}
PC = '/Game/REBoarGetch/BP/Player/BP_BoarPlayerController'
eal = unreal.EditorAssetLibrary
EA = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
rep = {}


def world(path):
    w = unreal.load_asset(path)
    assert w, path
    return w


def name(v):
    try:
        return v.get_path_name()
    except Exception:
        return str(v)


try:
    # 1-2. portal instances in the levels
    rep['portals'] = {}
    for lvl, links in PORTALS.items():
        unreal.EditorLoadingAndSavingUtils.load_map(lvl)
        have = {a.get_actor_label(): a for a in EA.get_all_level_actors()}
        for lab, dest in links.items():
            a = have[lab]
            before = name(a.get_editor_property('Destination'))
            a.set_editor_property('Destination', world(dest))
            rep['portals'][lvl.split('/')[-1] + '/' + lab] = [before, dest]
        assert unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).save_current_level()
    # BP defaults of the _ArtPass return portals
    rep['bp_defaults'] = {}
    for bp_path, dest in BP_DEFAULTS.items():
        cls = unreal.load_object(None, bp_path + '.' + bp_path.split('/')[-1] + '_C')
        cdo = unreal.get_default_object(cls)
        before = name(cdo.get_editor_property('Destination'))
        cdo.set_editor_property('Destination', world(dest))
        bp = unreal.load_asset(bp_path)
        unreal.BlueprintEditorLibrary.compile_blueprint(bp)
        assert eal.save_asset(bp_path, only_if_is_dirty=False)
        rep['bp_defaults'][bp_path.split('/')[-1]] = [before, dest]
    # 3. level data assets
    rep['data'] = {}
    for da_path, dest in DATA.items():
        da = unreal.load_asset(da_path)
        before = name(da.get_editor_property('level'))  # BoarLevelDestination.Level
        da.set_editor_property('level', world(dest))
        assert eal.save_asset(da_path, only_if_is_dirty=False)
        rep['data'][da_path.split('/')[-1]] = [before, dest]
    # 4. where the stages return to
    cls = unreal.load_object(None, PC + '.BP_BoarPlayerController_C')
    cdo = unreal.get_default_object(cls)
    before = name(cdo.get_editor_property('LobbyLevel'))
    cdo.set_editor_property('LobbyLevel', world(LOBBY))
    unreal.BlueprintEditorLibrary.compile_blueprint(unreal.load_asset(PC))
    assert eal.save_asset(PC, only_if_is_dirty=False)
    rep['pc_lobby_level'] = [before, LOBBY]

    # read everything back from disk
    back = {}
    for lvl, links in PORTALS.items():
        unreal.EditorLoadingAndSavingUtils.load_map(lvl)
        have = {a.get_actor_label(): a for a in EA.get_all_level_actors()}
        for lab in links:
            back[lvl.split('/')[-1] + '/' + lab] = name(have[lab].get_editor_property('Destination'))
    for bp_path in BP_DEFAULTS:
        c = unreal.load_object(None, bp_path + '.' + bp_path.split('/')[-1] + '_C')
        back[bp_path.split('/')[-1]] = name(unreal.get_default_object(c).get_editor_property('Destination'))
    for da_path in DATA:
        da = unreal.load_asset(da_path)
        back[da_path.split('/')[-1]] = name(da.get_editor_property('level'))
    back['BP_BoarPlayerController.LobbyLevel'] = name(unreal.get_default_object(cls).get_editor_property('LobbyLevel'))
    rep['readback'] = back
    rep['ok'] = True
except Exception:
    rep['error'] = traceback.format_exc()
open(os.path.join(ROOT, 'Logs', 'ue_adopt_redesign_hub.json'), 'w').write(json.dumps(rep, indent=1, default=str))
unreal.log_warning('[HubGate] adopt redesign hub COMPLETE')
