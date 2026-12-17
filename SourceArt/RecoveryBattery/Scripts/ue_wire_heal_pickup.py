"""BP_BoarGameMode.HealPickupClass へ BP_RecoveryBatteryCell を設定します（headless commandlet、再実行可）。

  MSYS_NO_PATHCONV=1 bash Tools/Verification/run_ue_py.sh "$PWD/SourceArt/RecoveryBattery/Scripts/ue_wire_heal_pickup.py"

L_Stage01 / L_Stage02 の World Settings の GameMode Override を読み、どちらも BP_BoarGameMode を使うことを記録する（Map は保存しない）。
出現確率 HealItemDropChance は変更しない（読むだけ）。
Log: SourceArt/RecoveryBattery/Logs/ue_wire_heal_pickup.json
"""
import os, json, traceback, unreal

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
GAMEMODE = '/Game/REBoarGetch/BP/GameMode/BP_BoarGameMode'
PICKUP = '/Game/REBoarGetch/BP/Item/BP_RecoveryBatteryCell.BP_RecoveryBatteryCell_C'
LEVELS = ['/Game/REBoarGetch/Levels/Stage01/L_Stage01', '/Game/REBoarGetch/Levels/Stage02/L_Stage02']
E = unreal.EditorAssetLibrary
rep = {}


def level_game_modes():
    out = {}
    for path in LEVELS:
        world = unreal.load_asset(path)
        ws = world.get_world_settings() if world else None
        gm = ws.get_editor_property('default_game_mode') if ws else None
        out[path] = gm.get_path_name() if gm else None
    return out


try:
    rep['levels'] = level_game_modes()
    gm_bp = unreal.load_asset(GAMEMODE)
    cdo = unreal.get_default_object(unreal.load_object(None, GAMEMODE + '.BP_BoarGameMode_C'))
    before = cdo.get_editor_property('heal_pickup_class')
    rep['before'] = before.get_path_name() if before else None
    cdo.set_editor_property('heal_pickup_class', unreal.load_class(None, PICKUP))
    unreal.BlueprintEditorLibrary.compile_blueprint(gm_bp)
    rep['saved'] = E.save_loaded_asset(gm_bp, False)
    after = cdo.get_editor_property('heal_pickup_class')
    rep['after'] = after.get_path_name() if after else None
    rep['heal_item_drop_chance'] = cdo.get_editor_property('heal_item_drop_chance')
    rep['ok'] = True
except Exception:
    rep['ok'] = False
    rep['error'] = traceback.format_exc()
    unreal.log_error(rep['error'])
os.makedirs(os.path.join(ROOT, 'Logs'), exist_ok=True)
with open(os.path.join(ROOT, 'Logs', 'ue_wire_heal_pickup.json'), 'w') as f:
    json.dump(rep, f, indent=1)
unreal.log_warning('[WireHealPickup] COMPLETE ' + json.dumps(rep))
