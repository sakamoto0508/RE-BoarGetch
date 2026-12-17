"""Read-only survey of the lobby look: materials on visible meshes (with colour params), lights, post process.
Writes Logs/lobby_look.json."""
import os, json, traceback, unreal

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
mel = unreal.MaterialEditingLibrary
rep = {'materials': {}, 'lights': [], 'pp': {}}
try:
    unreal.EditorLoadingAndSavingUtils.load_map('/Game/REBoarGetch/Levels/Unused/L_Lobby')
    ea = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    for a in ea.get_all_level_actors():
        if a.get_editor_property('hidden'):
            continue
        for c in a.get_components_by_class(unreal.StaticMeshComponent):
            if not c.is_visible():
                continue
            o, e = a.get_actor_bounds(False)
            area = e.x * e.y + e.y * e.z + e.x * e.z
            for m in c.get_materials():
                if not m:
                    continue
                p = m.get_path_name()
                r = rep['materials'].setdefault(p, {'users': 0, 'area': 0})
                r['users'] += 1
                r['area'] += round(area)
        if isinstance(a, unreal.Light):
            lc = a.get_component_by_class(unreal.LightComponent)
            rep['lights'].append({'label': a.get_actor_label(), 'class': a.get_class().get_name(),
                                  'intensity': lc.get_editor_property('intensity'),
                                  'color': str(lc.get_editor_property('light_color'))})
        if isinstance(a, unreal.SkyLight):
            sc = a.get_component_by_class(unreal.SkyLightComponent)
            rep['lights'].append({'label': a.get_actor_label(), 'intensity': sc.get_editor_property('intensity')})
        if isinstance(a, unreal.PostProcessVolume):
            s = a.get_editor_property('settings')
            for k in ['auto_exposure_method', 'auto_exposure_bias', 'auto_exposure_min_brightness', 'auto_exposure_max_brightness',
                      'override_auto_exposure_bias', 'override_auto_exposure_method', 'color_saturation', 'color_contrast',
                      'bloom_intensity', 'override_bloom_intensity']:
                try:
                    rep['pp'][k] = str(s.get_editor_property(k))
                except Exception as ex:
                    rep['pp'][k] = 'ERR'
            rep['pp']['unbound'] = a.get_editor_property('unbound')
    for p, r in rep['materials'].items():
        m = unreal.load_asset(p)
        if isinstance(m, unreal.MaterialInstanceConstant):
            r['parent'] = m.get_editor_property('parent').get_path_name()
            r['vectors'] = {str(n): str(mel.get_material_instance_vector_parameter_value(m, n)) for n in mel.get_vector_parameter_names(m)}
            r['scalars'] = {str(n): mel.get_material_instance_scalar_parameter_value(m, n) for n in mel.get_scalar_parameter_names(m)}
except Exception:
    rep['error'] = traceback.format_exc()
open(os.path.join(ROOT, 'Logs', 'lobby_look.json'), 'w').write(json.dumps(rep, indent=1, default=str))
unreal.log_warning('[HubGate] survey COMPLETE')
