"""Brightens the globe in the middle of the lobby (run with the editor closed). Re-runnable.
- MI_Lobby_WorldGlobe: child of the Clinic MI_World with a stronger Emissive Intensity, so the night side does not go black.
- BP_Lobby_CentralHologram: WorldHologram uses it on the surface slot. The Clinic assets and the level are not touched.
Writes Logs/ue_apply_globe.json."""
import json, os, traceback, unreal

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
MEL, EAL = unreal.MaterialEditingLibrary, unreal.EditorAssetLibrary
FOLDER, NAME = '/Game/REBoarGetch/Levels/Lobby/Materials', 'MI_Lobby_WorldGlobe'
PARENT = '/Game/ThirdParty/Clinic/Materials/MaterialInstances/MI_World'
BP = '/Game/REBoarGetch/BP/Lobby/BP_Lobby_CentralHologram'
SURFACE_SLOT = 1  # slot 0 is the cloud layer
EMISSIVE = 6.0
rep = {'error': None}
try:
    path = FOLDER + '/' + NAME
    if EAL.does_asset_exist(path):
        mi = unreal.load_asset(path)
    else:
        mi = unreal.AssetToolsHelpers.get_asset_tools().create_asset(
            NAME, FOLDER, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    MEL.set_material_instance_parent(mi, unreal.load_asset(PARENT))
    MEL.set_material_instance_scalar_parameter_value(mi, 'Emissive Intensity', EMISSIVE)
    MEL.update_material_instance(mi)
    rep['mi_saved'] = EAL.save_loaded_asset(mi, False)

    bp = unreal.load_asset(BP)
    sub, lib = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem), unreal.SubobjectDataBlueprintFunctionLibrary
    globes = [c for c in (lib.get_object(lib.get_data(h)) for h in sub.k2_gather_subobject_data_for_blueprint(bp))
              if isinstance(c, unreal.SkeletalMeshComponent) and c.get_name().startswith('WorldHologram')]
    if not globes:
        raise RuntimeError('WorldHologram not found in ' + BP)
    for c in globes:
        c.set_material(SURFACE_SLOT, mi)
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    rep['bp_saved'] = EAL.save_loaded_asset(bp, False)
except Exception:
    rep['error'] = traceback.format_exc()
    unreal.log_error(rep['error'])
os.makedirs(os.path.join(ROOT, 'Logs'), exist_ok=True)
with open(os.path.join(ROOT, 'Logs', 'ue_apply_globe.json'), 'w', encoding='utf-8') as f:
    json.dump(rep, f, indent=1)
unreal.log_warning('[LobbyGlobe] COMPLETE %s' % rep)
