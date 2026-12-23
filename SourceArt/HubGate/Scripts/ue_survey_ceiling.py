"""Read-only survey of the upper half of L_Lobby_Redesign (headless). Lists every actor whose bounds reach above
z 900 or whose label hints at ceiling / roof / light, with class, mesh, materials, bounds and light settings.
Saves nothing. Writes Logs/ue_survey_ceiling.json."""
import os, json, traceback, unreal

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
LEVEL = '/Game/REBoarGetch/Levels/Lobby/L_Lobby_Redesign'
HINT = ('ceil', 'roof', 'light', 'lamp', 'diffuser', 'beam', 'truss', 'atrium', 'skylight', 'window', 'upper', 'top')
rep = {'actors': []}
r = lambda v: [round(v.x), round(v.y), round(v.z)]
try:
    unreal.EditorLoadingAndSavingUtils.load_map(LEVEL)
    w = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    assert w.get_path_name().startswith(LEVEL + '.'), w.get_path_name()
    for a in unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors():
        lab = a.get_actor_label()
        o, e = a.get_actor_bounds(False)
        top = o.z + e.z
        if top < 900 and not any(h in lab.lower() for h in HINT) and not isinstance(a, unreal.Light):
            continue
        d = {'label': lab, 'class': a.get_class().get_name(), 'folder': str(a.get_folder_path()),
             'loc': r(a.get_actor_location()), 'rot': [round(a.get_actor_rotation().yaw)], 'scale': r(a.get_actor_scale3d() * 100),
             'bmin': r(o - e), 'bmax': r(o + e), 'comps': []}
        for c in a.get_components_by_class(unreal.SceneComponent):
            cd = {'name': c.get_name(), 'class': c.get_class().get_name()}
            if isinstance(c, unreal.StaticMeshComponent):
                sm = c.get_editor_property('static_mesh')
                cd['mesh'] = sm.get_path_name() if sm else None
                cd['mats'] = [m.get_name() if m else None for m in c.get_materials()]
                cd['vis'] = c.get_editor_property('visible')
                cd['coll'] = str(c.get_collision_enabled())
            if isinstance(c, unreal.LightComponent):
                cd['intensity'] = c.get_editor_property('intensity')
                lc = c.get_editor_property('light_color')
                cd['color'] = [lc.r, lc.g, lc.b]
                cd['mobility'] = str(c.get_editor_property('mobility'))
                for k in ('attenuation_radius', 'source_width', 'source_height', 'outer_cone_angle', 'intensity_units'):
                    try:
                        cd[k] = str(c.get_editor_property(k))
                    except Exception:
                        pass
            if len(cd) > 2:
                d['comps'].append(cd)
        rep['actors'].append(d)
    rep['actors'].sort(key=lambda d: d['label'])
    rep['ok'] = True
except Exception:
    rep['error'] = traceback.format_exc()
open(os.path.join(ROOT, 'Logs', 'ue_survey_ceiling.json'), 'w').write(json.dumps(rep, indent=1, default=str))
unreal.log_warning('[HubCeiling] survey COMPLETE')
