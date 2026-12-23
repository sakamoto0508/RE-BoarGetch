"""追加調査（読むだけ）：InportAssets の旧 cage Mesh の大きさと Material。"""
import os, json, traceback, unreal
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
rep = {}
try:
    sm = unreal.load_asset('/Game/REBoarGetch/Art/Meshes/Cage/cage')
    b = sm.get_bounding_box()
    rep['bounds'] = [[b.min.x, b.min.y, b.min.z], [b.max.x, b.max.y, b.max.z]]
    rep['tris'] = sm.get_num_triangles(0)
    rep['slots'] = [(str(s.get_editor_property('material_slot_name')), s.get_editor_property('material_interface').get_path_name() if s.get_editor_property('material_interface') else None) for s in sm.get_editor_property('static_materials')]
    reg = unreal.AssetRegistryHelpers.get_asset_registry()
    rep['referencers'] = [str(x) for x in reg.get_referencers('/Game/REBoarGetch/Art/Meshes/Cage/cage', unreal.AssetRegistryDependencyOptions())]
    rep['ok'] = True
except Exception:
    rep['error'] = traceback.format_exc()
open(os.path.join(ROOT, 'Logs', 'ue_survey_cage4.json'), 'w').write(json.dumps(rep, indent=1, default=str, ensure_ascii=False))
unreal.log_warning('[CageState] survey4 COMPLETE')
