"""Read-only survey for the special coin work (nothing is saved).
GameMode BPs (StageConfig / SpecialCoinClass), StageConfig DataAssets (StageId / Level / coin definitions) and the
coin spawn points + any placed ASpecialCoin in the stage levels. Writes Logs/ue_survey_special_coin.json."""
import os, json, traceback, unreal

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
rep = {}


def path_of(o):
    return o.get_path_name() if o else None


try:
    gms = {}
    for bp in ('/Game/REBoarGetch/BP/GameMode/BP_BoarGameMode', '/Game/REBoarGetch/BP/GameMode/BP_GM_Stage02'):
        cls = unreal.load_object(None, bp + '.' + bp.rsplit('/', 1)[1] + '_C')
        cdo = unreal.get_default_object(cls)
        gms[bp] = {'stage_config': path_of(cdo.get_editor_property('stage_config')),
                   'special_coin_class': path_of(cdo.get_editor_property('special_coin_class'))}
    rep['gamemodes'] = gms
    cfgs = {}
    for da in ('DA_Stage01Config', 'DA_Stage02StageConfig', 'DA_TestStageConfig'):
        a = unreal.load_asset('/Game/REBoarGetch/DataAssets/StageConfig/' + da)
        lvl = a.get_editor_property('level')
        cfgs[da] = {'stage_id': str(a.get_editor_property('stage_id')),
                    'level': str(lvl),
                    'coins': [[str(d.get_editor_property('special_coin_id')), str(d.get_editor_property('spawn_point_id'))]
                              for d in a.get_editor_property('special_coin_definitions')]}
    rep['configs'] = cfgs
    levels = {}
    for lv in ('/Game/REBoarGetch/Levels/Stage01/L_Stage01', '/Game/REBoarGetch/Levels/Stage01/L_Stage01_Redesign', '/Game/REBoarGetch/Levels/Stage02/L_Stage02', '/Game/REBoarGetch/Levels/Stage02/L_Stage02'):
        if not unreal.EditorAssetLibrary.does_asset_exist(lv):
            continue
        unreal.EditorLoadingAndSavingUtils.load_map(lv)
        world = unreal.EditorLevelLibrary.get_editor_world()
        ws = world.get_world_settings()
        info = {'gamemode_override': path_of(ws.get_editor_property('default_game_mode')), 'coin_points': [], 'coins': []}
        for a in unreal.GameplayStatics.get_all_actors_of_class(world, unreal.BoarSpawnPoint):
            pid = str(a.get_editor_property('spawn_point_id'))
            if 'oin' in pid:
                l = a.get_actor_location()
                info['coin_points'].append([pid, a.get_actor_label(), [round(l.x, 1), round(l.y, 1), round(l.z, 1)]])
        for a in unreal.GameplayStatics.get_all_actors_of_class(world, unreal.SpecialCoin):
            info['coins'].append([a.get_actor_label(), str(a.get_editor_property('special_coin_id'))])
        levels[lv] = info
    rep['levels'] = levels
except Exception:
    rep['error'] = traceback.format_exc()
os.makedirs(os.path.join(ROOT, 'Logs'), exist_ok=True)
open(os.path.join(ROOT, 'Logs', 'ue_survey_special_coin.json'), 'w').write(json.dumps(rep, indent=1))
unreal.log_warning('[SpecialCoin] survey COMPLETE')
