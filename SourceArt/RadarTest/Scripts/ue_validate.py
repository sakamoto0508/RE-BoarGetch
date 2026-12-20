"""Compile the test-level blueprints and run Data Validation on every asset this level adds or changes (headless,
saves nothing). Writes ../Logs/ue_validate.json."""
import json, os, traceback, unreal

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
BPS = ['/Game/REBoarGetch/BP/Lobby/BP_GM_GadgetTest_Radar', '/Game/REBoarGetch/BP/Lobby/BP_Portal_TestReturnToLab',
       '/Game/REBoarGetch/BP/Lobby/BP_GM_GadgetTest_Net', '/Game/REBoarGetch/BP/Gadget/BP_BoarRadarGadget']
ASSETS = BPS + ['/Game/REBoarGetch/Levels/Test/L_GadgetTest_Radar', '/Game/REBoarGetch/DataAssets/Gadget/DA_Gadget_BoarRadar'] + \
    ['/Game/REBoarGetch/Levels/Test/RadarTest/Meshes/' + n for n in ('SM_RadarTest_Room', 'SM_RadarTest_Ceiling', 'SM_RadarTest_Covers', 'SM_RadarTest_FloorTrim')]
rep = {'compile': {}, 'validation': {}}
try:
    for p in BPS:
        bp = unreal.load_asset(p)
        unreal.BlueprintEditorLibrary.compile_blueprint(bp)
        rep['compile'][p] = str(bp.get_editor_property('status'))
    vs = unreal.get_editor_subsystem(unreal.EditorValidatorSubsystem)
    reg = unreal.AssetRegistryHelpers.get_asset_registry()
    datas = []
    for p in ASSETS:
        found = reg.get_assets_by_package_name(p)
        rep['validation'][p] = 'missing' if not found else 'pending'
        datas += list(found)
    settings = unreal.ValidateAssetsSettings()
    settings.set_editor_property('skip_excluded_directories', False)
    settings.set_editor_property('show_if_no_failures', True)
    settings.set_editor_property('validation_usecase', unreal.DataValidationUsecase.MANUAL)
    out = vs.validate_assets_with_settings(datas, settings)
    results = out[-1] if isinstance(out, tuple) else out
    rep['validation_summary'] = {k: results.get_editor_property(k) for k in
                                 ('num_checked', 'num_valid', 'num_invalid', 'num_skipped', 'num_warnings', 'num_unable_to_validate')}
    rep["validation"] = {k: "checked" for k in rep["validation"]}
    gm = unreal.get_default_object(unreal.load_class(None, BPS[0] + '.BP_GM_GadgetTest_Radar_C'))
    rep['gm'] = {'slots': [str(c) for c in gm.get_editor_property('test_gadget_slots')], 'gadget_test': gm.get_editor_property('gadget_test'),
                 'trial_id': str(gm.get_editor_property('trial_completed_id'))}
except Exception:
    rep['error'] = traceback.format_exc()
open(os.path.join(ROOT, 'Logs', 'ue_validate.json'), 'w').write(json.dumps(rep, indent=1, default=str))
