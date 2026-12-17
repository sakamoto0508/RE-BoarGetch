"""檻の破壊・復旧演出に関わる既存Assetの調査（読むだけ・保存しない）。

  MSYS_NO_PATHCONV=1 bash Tools/Verification/run_ue_py.sh "$PWD/SourceArt/CageState/Scripts/ue_survey_cage.py"
Log: SourceArt/CageState/Logs/ue_survey_cage.json
"""
import os, json, traceback, unreal

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
E, MEL = unreal.EditorAssetLibrary, unreal.MaterialEditingLibrary
rep = {}


def s(v):
    try:
        return v.get_path_name()
    except Exception:
        return str(v)


def survey_mesh():
    sm = unreal.load_asset('/Game/REBoarGetch/Art/Meshes/Cage/SM_Cage')
    b = sm.get_bounding_box()
    out = {'bounds': [[b.min.x, b.min.y, b.min.z], [b.max.x, b.max.y, b.max.z]], 'tris': sm.get_num_triangles(0), 'slots': []}
    for st in sm.get_editor_property('static_materials'):
        out['slots'].append({'name': str(st.get_editor_property('material_slot_name')), 'mat': s(st.get_editor_property('material_interface'))})
    for n in ('White', 'Navy', 'Yellow', 'Glow'):
        m = unreal.load_asset('/Game/REBoarGetch/Art/Materials/Cage/M_Cage_' + n)
        out['M_Cage_' + n] = {
            'blend': str(m.get_editor_property('blend_mode')), 'shading': str(m.get_editor_property('shading_model')),
            'vec': {str(p): str(MEL.get_material_default_vector_parameter_value(m, p)) for p in MEL.get_vector_parameter_names(m)},
            'scalar': {str(p): MEL.get_material_default_scalar_parameter_value(m, p) for p in MEL.get_scalar_parameter_names(m)},
            'base_node': s(MEL.get_material_property_input_node(m, unreal.MaterialProperty.MP_BASE_COLOR)),
            'wpo_node': s(MEL.get_material_property_input_node(m, unreal.MaterialProperty.MP_WORLD_POSITION_OFFSET)),
        }
    return out


def survey_bp():
    bp = unreal.load_asset('/Game/REBoarGetch/BP/Cage/BP_Cage')
    sds = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
    lib = unreal.SubobjectDataBlueprintFunctionLibrary
    comps = []
    for h in sds.k2_gather_subobject_data_for_blueprint(bp):
        o = lib.get_object(lib.get_data(h))
        if o:
            comps.append({'name': o.get_name(), 'class': o.get_class().get_name()})
    cls = unreal.load_object(None, '/Game/REBoarGetch/BP/Cage/BP_Cage.BP_Cage_C')
    cdo = unreal.get_default_object(cls)
    props = {}
    for p in ('max_hp', 'respawn_delay', 'recovery_per_second', 'recovery_delay', 'hit_sound', 'low_hp_warning_sound',
              'destroyed_sound', 'boar_released_sound', 'restored_sound', 'sound_attenuation', 'warning_hp_ratio'):
        try:
            props[p] = s(cdo.get_editor_property(p))
        except Exception as e:
            props[p] = 'ERR ' + str(e)[:80]
    vis = {}
    for c in cdo.get_components_by_class(unreal.CageVisualComponent):
        for p in ('cage_mesh', 'cage_mesh_transform', 'lamp_material_slots', 'gauge_widget_class', 'break_vfx', 'hit_vfx', 'break_camera_effect'):
            try:
                vis[p] = s(c.get_editor_property(p))
            except Exception as e:
                vis[p] = 'ERR ' + str(e)[:80]
    return {'components': comps, 'cdo': props, 'visual': vis}


def survey_sounds(paths):
    out = {}
    for p in paths:
        if p and p.startswith('/'):
            a = unreal.load_asset(p.split('.')[0])
            if a:
                d = None
                try:
                    d = a.get_editor_property('duration')
                except Exception:
                    pass
                out[p] = {'class': a.get_class().get_name(), 'duration': d}
    return out


def survey_maps():
    out = {}
    for m in ('/Game/REBoarGetch/Levels/Stage01/L_Stage01', '/Game/REBoarGetch/Levels/Stage02/L_Stage02'):
        unreal.EditorLoadingAndSavingUtils.load_map(m)
        cages = []
        for a in unreal.EditorLevelLibrary.get_all_level_actors():
            if isinstance(a, unreal.Cage):
                cages.append({'name': a.get_name(), 'class': a.get_class().get_name(),
                              'loc': str(a.get_actor_location()), 'scale': str(a.get_actor_scale3d()),
                              'respawn_delay': a.get_editor_property('respawn_delay'), 'max_hp': a.get_editor_property('max_hp'),
                              'destroyed_sound': s(a.get_editor_property('destroyed_sound')),
                              'restored_sound': s(a.get_editor_property('restored_sound'))})
        out[m] = cages
    return out


try:
    rep['mesh'] = survey_mesh()
    rep['bp'] = survey_bp()
    rep['sounds'] = survey_sounds([rep['bp']['cdo'].get(k) for k in ('destroyed_sound', 'restored_sound', 'hit_sound', 'low_hp_warning_sound', 'boar_released_sound')])
    rep['maps'] = survey_maps()
    rep['vfx_dirs'] = {d: [str(x) for x in E.list_assets(d, recursive=False)] for d in
                       ('/Game/REBoarGetch/Art/VFX/Cage', '/Game/REBoarGetch/Art/VFX/Capture')}
    rep['ok'] = True
except Exception:
    rep['error'] = traceback.format_exc()
os.makedirs(os.path.join(ROOT, 'Logs'), exist_ok=True)
open(os.path.join(ROOT, 'Logs', 'ue_survey_cage.json'), 'w').write(json.dumps(rep, indent=1, default=str, ensure_ascii=False))
unreal.log_warning('[CageState] survey COMPLETE')
