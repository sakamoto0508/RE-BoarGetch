"""追加調査（読むだけ）：BP_Cage の SCS Component（旧 cage Mesh・壁Collision）。"""
import os, json, traceback, unreal
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
rep = {}
try:
    bp = unreal.load_asset('/Game/REBoarGetch/BP/Cage/BP_Cage')
    sds = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
    lib = unreal.SubobjectDataBlueprintFunctionLibrary
    out = []
    for h in sds.k2_gather_subobject_data_for_blueprint(bp):
        c = lib.get_object(lib.get_data(h))
        if not isinstance(c, unreal.PrimitiveComponent):
            continue
        d = {'name': c.get_name(), 'visible': c.get_editor_property('visible'), 'hidden_in_game': c.get_editor_property('hidden_in_game'),
             'collision': str(c.get_collision_enabled()), 'profile': str(c.get_collision_profile_name()), 'rel': str(c.get_relative_transform())}
        if isinstance(c, unreal.StaticMeshComponent):
            sm = c.get_editor_property('static_mesh')
            d['mesh'] = sm.get_path_name() if sm else None
        if isinstance(c, unreal.BoxComponent):
            d['extent'] = str(c.get_editor_property('box_extent'))
        out.append(d)
    rep['scs'] = out
    rep['ok'] = True
except Exception:
    rep['error'] = traceback.format_exc()
open(os.path.join(ROOT, 'Logs', 'ue_survey_cage3.json'), 'w').write(json.dumps(rep, indent=1, default=str, ensure_ascii=False))
unreal.log_warning('[CageState] survey3 COMPLETE')
