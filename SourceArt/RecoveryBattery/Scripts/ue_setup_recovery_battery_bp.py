"""BP_RecoveryBatteryCell（AHealPickup の子）を作成・設定します（headless commandlet、再実行可）。

  MSYS_NO_PATHCONV=1 bash Tools/Verification/run_ue_py.sh "$PWD/SourceArt/RecoveryBattery/Scripts/ue_setup_recovery_battery_bp.py"

構成：PickupCollision（C++ の取得判定 Sphere、Root）→ BatteryMesh（SM_RecoveryBatteryCell、Collision なし）。
Mesh は通常版の MI（Slot の既定）のまま。回転・浮遊・取得演出は持たない（別作業）。
BP_BoarGameMode.HealPickupClass は読むだけで変更しない。
Log: SourceArt/RecoveryBattery/Logs/ue_setup_recovery_battery_bp.json
"""
import os, json, traceback, unreal

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
BP_DIR, BP_NAME = '/Game/REBoarGetch/BP/Item', 'BP_RecoveryBatteryCell'
MESH = '/Game/REBoarGetch/Art/Meshes/RecoveryBattery/SM_RecoveryBatteryCell'
GAMEMODE = '/Game/REBoarGetch/BP/GameMode/BP_BoarGameMode'
E = unreal.EditorAssetLibrary
TOOLS = unreal.AssetToolsHelpers.get_asset_tools()
SDS = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
LIB = unreal.SubobjectDataBlueprintFunctionLibrary
rep = {}


def handles(bp):
    out = {}
    for h in SDS.k2_gather_subobject_data_for_blueprint(bp):
        o = LIB.get_object(LIB.get_data(h))
        if o:
            out[o.get_name().replace('_GEN_VARIABLE', '')] = (h, o)
    return out


def add_comp(bp, parent_handle, cls, name):
    hs = handles(bp)
    if name in hs:
        return hs[name]
    h, fail = SDS.add_new_subobject(unreal.AddNewSubobjectParams(parent_handle=parent_handle, new_class=cls, blueprint_context=bp))
    assert not str(fail), fail
    SDS.rename_subobject(h, unreal.Text(name))
    return h, LIB.get_object(LIB.get_data(h))


def build():
    path = BP_DIR + '/' + BP_NAME
    if E.does_asset_exist(path):
        bp = unreal.load_asset(path)
    else:
        fac = unreal.BlueprintFactory()
        fac.set_editor_property('parent_class', unreal.HealPickup)
        bp = TOOLS.create_asset(BP_NAME, BP_DIR, unreal.Blueprint, fac)
    assert bp, 'create BP'
    hs = handles(bp)
    root_h = hs['PickupCollision'][0]
    _, mesh = add_comp(bp, root_h, unreal.StaticMeshComponent, 'BatteryMesh')
    mesh.set_editor_property('static_mesh', unreal.load_asset(MESH))
    # 見た目だけの Mesh。取得判定は Root の Sphere が持つので、Mesh は何にも当たらず Nav にも影響しない
    mesh.set_collision_profile_name('NoCollision')
    mesh.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
    mesh.set_editor_property('generate_overlap_events', False)
    mesh.set_editor_property('can_ever_affect_navigation', False)
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    assert E.save_loaded_asset(bp, False), 'save BP'

    hs = handles(bp)
    sphere = hs['PickupCollision'][1]
    m = hs['BatteryMesh'][1]
    return {'bp': path, 'is_heal_pickup': isinstance(unreal.get_default_object(unreal.load_object(None, path + '.' + BP_NAME + '_C')), unreal.HealPickup),
            'components': sorted(hs.keys()),
            'mesh': m.get_editor_property('static_mesh').get_name(),
            'mesh_collision': str(m.get_collision_enabled()),
            'mesh_relative': [m.get_editor_property('relative_location').z],
            'pickup_radius': sphere.get_editor_property('sphere_radius')}


def gamemode_state():
    gm = unreal.get_default_object(unreal.load_object(None, GAMEMODE + '.BP_BoarGameMode_C'))
    cls = gm.get_editor_property('heal_pickup_class')
    return {'heal_pickup_class': cls.get_path_name() if cls else None,
            'heal_item_drop_chance': gm.get_editor_property('heal_item_drop_chance')}


try:
    rep['bp'] = build()
    rep['gamemode_read_only'] = gamemode_state()
    rep['ok'] = True
except Exception:
    rep['ok'] = False
    rep['error'] = traceback.format_exc()
    unreal.log_error(rep['error'])
os.makedirs(os.path.join(ROOT, 'Logs'), exist_ok=True)
with open(os.path.join(ROOT, 'Logs', 'ue_setup_recovery_battery_bp.json'), 'w') as f:
    json.dump(rep, f, indent=1)
unreal.log_warning('[RecoveryBatteryBP] COMPLETE ' + json.dumps(rep))
