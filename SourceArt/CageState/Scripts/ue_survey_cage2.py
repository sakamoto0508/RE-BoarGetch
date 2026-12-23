"""追加調査（読むだけ）：BP_Cage の旧 cage Mesh Component と M_Cage_* の WPO 関数。"""
import os, json, traceback, unreal
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
MEL = unreal.MaterialEditingLibrary
rep = {}
try:
    cdo = unreal.get_default_object(unreal.load_object(None, '/Game/REBoarGetch/BP/Cage/BP_Cage.BP_Cage_C'))
    comps = []
    for c in cdo.get_components_by_class(unreal.PrimitiveComponent):
        d = {'name': c.get_name(), 'class': c.get_class().get_name(), 'visible': c.get_editor_property('visible'),
             'hidden_in_game': c.get_editor_property('hidden_in_game'), 'collision': str(c.get_collision_enabled()),
             'profile': str(c.get_collision_profile_name()), 'parent': c.get_attach_parent().get_name() if c.get_attach_parent() else None,
             'rel': str(c.get_relative_transform())}
        if isinstance(c, unreal.StaticMeshComponent):
            d['mesh'] = c.get_editor_property('static_mesh').get_path_name() if c.get_editor_property('static_mesh') else None
            d['override'] = [m.get_path_name() if m else None for m in c.get_editor_property('override_materials')]
        if isinstance(c, unreal.BoxComponent):
            d['extent'] = str(c.get_editor_property('box_extent'))
        comps.append(d)
    rep['components'] = comps
    m = unreal.load_asset('/Game/REBoarGetch/Art/Materials/Cage/M_Cage_White')
    n = MEL.get_material_property_input_node(m, unreal.MaterialProperty.MP_WORLD_POSITION_OFFSET)
    rep['wpo_function'] = n.get_editor_property('material_function').get_path_name()
    rep['wpo_inputs'] = [str(x) for x in MEL.get_inputs_for_material_expression(m, n)]
    rep['m_white_used_with'] = {k: m.get_editor_property(k) for k in ('used_with_static_lighting', 'used_with_instanced_static_meshes')}
    rep['ok'] = True
except Exception:
    rep['error'] = traceback.format_exc()
open(os.path.join(ROOT, 'Logs', 'ue_survey_cage2.json'), 'w').write(json.dumps(rep, indent=1, default=str, ensure_ascii=False))
unreal.log_warning('[CageState] survey2 COMPLETE')
