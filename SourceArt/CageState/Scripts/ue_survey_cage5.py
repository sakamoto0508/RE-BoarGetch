"""追加調査（読むだけ）：旧 cage Mesh の Material cage_color の構成。"""
import os, json, traceback, unreal
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
MEL = unreal.MaterialEditingLibrary
rep = {}
try:
    m = unreal.load_asset('/Game/REBoarGetch/Art/Meshes/Cage/cage_color')
    rep['class'] = m.get_class().get_name()
    base = m.get_base_material() if hasattr(m, 'get_base_material') else m
    rep['base'] = base.get_path_name()
    rep['blend'] = str(base.get_editor_property('blend_mode'))
    rep['textures'] = [t.get_path_name() for t in MEL.get_used_textures(base)]
    for prop in ('MP_BASE_COLOR', 'MP_EMISSIVE_COLOR', 'MP_WORLD_POSITION_OFFSET', 'MP_OPACITY_MASK'):
        n = MEL.get_material_property_input_node(base, getattr(unreal.MaterialProperty, prop))
        rep[prop] = n.get_name() if n else None
        if n:
            rep[prop + '_in'] = [x.get_name() if x else None for x in MEL.get_inputs_for_material_expression(base, n)]
    rep['tex_params'] = [str(p) for p in MEL.get_texture_parameter_names(base)]
    rep['vec_params'] = [str(p) for p in MEL.get_vector_parameter_names(base)]
    rep['ok'] = True
except Exception:
    rep['error'] = traceback.format_exc()
open(os.path.join(ROOT, 'Logs', 'ue_survey_cage5.json'), 'w').write(json.dumps(rep, indent=1, default=str, ensure_ascii=False))
unreal.log_warning('[CageState] survey5 COMPLETE')
