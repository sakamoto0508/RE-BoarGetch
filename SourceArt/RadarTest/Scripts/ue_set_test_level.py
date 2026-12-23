"""Point DA_Gadget_BoarRadar's test level at L_GadgetTest_Radar (headless). Only that one property changes.
Writes ../Logs/ue_set_test_level.json."""
import json, os, traceback, unreal

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
DA = '/Game/REBoarGetch/DataAssets/Gadget/DA_Gadget_BoarRadar'
LEVEL = '/Game/REBoarGetch/Levels/Test/L_GadgetTest_Radar'
rep = {}
try:
    path = DA
    rep['asset'] = path
    da = unreal.load_asset(path)
    rep['before'] = str(da.get_editor_property('test_level'))
    da.set_editor_property('test_level', unreal.load_asset(LEVEL))
    unreal.EditorAssetLibrary.save_loaded_asset(da)
    rep['after'] = str(da.get_editor_property('test_level'))
except Exception:
    rep['error'] = traceback.format_exc()
open(os.path.join(ROOT, 'Logs', 'ue_set_test_level.json'), 'w').write(json.dumps(rep, indent=1))
