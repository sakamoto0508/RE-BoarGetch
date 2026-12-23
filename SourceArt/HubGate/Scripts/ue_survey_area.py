"""Read-only survey of a hub area level (headless). Saves nothing.
  -run=pythonscript -script=<this> -HubSurveyLevel=/Game/REBoarGetch/Levels/Unused/L_Archive_Redesign
Lists every actor (class, folder, location, bounds, meshes, materials, visibility, collision), lights, post process,
blueprint classes, the class / mesh / material histograms and the overall bounds of the visible geometry.
Writes Logs/ue_survey_area_<level>.json."""
import os, json, collections, traceback, unreal

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
args = unreal.SystemLibrary.get_command_line().split()
LEVEL = next((t.split('=', 1)[1] for t in args if t.startswith('-HubSurveyLevel=')), '/Game/REBoarGetch/Levels/Unused/L_Archive_Redesign')
r = lambda v: [round(v.x), round(v.y), round(v.z)]
rep = {'level': LEVEL, 'actors': [], 'lights': [], 'pp': []}
try:
    unreal.EditorLoadingAndSavingUtils.load_map(LEVEL)
    w = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    assert w.get_path_name().startswith(LEVEL + '.'), w.get_path_name()
    cls_h, mesh_h, mat_h = collections.Counter(), collections.Counter(), collections.Counter()
    lo, hi = [1e9] * 3, [-1e9] * 3
    for a in unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors():
        cls = a.get_class()
        cname = cls.get_name()
        cls_h[cname] += 1
        o, e = a.get_actor_bounds(False)
        d = {'label': a.get_actor_label(), 'class': cname, 'class_path': cls.get_path_name(), 'folder': str(a.get_folder_path()),
             'loc': r(a.get_actor_location()), 'yaw': round(a.get_actor_rotation().yaw), 'scale': [round(x, 2) for x in r(a.get_actor_scale3d() * 100)],
             'bmin': r(o - e), 'bmax': r(o + e), 'hidden': a.is_hidden_ed(), 'meshes': []}
        for c in a.get_components_by_class(unreal.StaticMeshComponent):
            sm = c.get_editor_property('static_mesh')
            mp = sm.get_path_name().split('.')[0] if sm else None
            mats = [m.get_path_name().split('.')[0] if m else None for m in c.get_materials()]
            vis = c.get_editor_property('visible')
            d['meshes'].append({'comp': c.get_name(), 'mesh': mp, 'mats': mats, 'vis': vis, 'coll': str(c.get_collision_enabled()).split('.')[-1].split(':')[0]})
            if vis and mp:
                mesh_h[mp] += 1
                for m in mats:
                    mat_h[m] += 1
                lo = [min(lo[i], (o - e).to_tuple()[i]) for i in range(3)]
                hi = [max(hi[i], (o + e).to_tuple()[i]) for i in range(3)]
        for c in a.get_components_by_class(unreal.LightComponent):
            lc = c.get_editor_property('light_color')
            rep['lights'].append({'actor': d['label'], 'class': c.get_class().get_name(), 'loc': r(c.get_world_location()),
                                  'intensity': round(c.get_editor_property('intensity'), 2), 'color': [lc.r, lc.g, lc.b],
                                  'vis': c.get_editor_property('visible')})
        if isinstance(a, unreal.PostProcessVolume):
            s = a.get_editor_property('settings')
            rep['pp'].append({'label': d['label'], 'unbound': a.get_editor_property('unbound'),
                              'bias': [s.get_editor_property('override_auto_exposure_bias'), s.get_editor_property('auto_exposure_bias')],
                              'bloom': [s.get_editor_property('override_bloom_intensity'), s.get_editor_property('bloom_intensity')]})
        rep['actors'].append(d)
    rep['classes'] = cls_h.most_common()
    rep['meshes'] = mesh_h.most_common()
    rep['materials'] = mat_h.most_common()
    rep['visible_bounds'] = [[round(x) for x in lo], [round(x) for x in hi]]
    rep['ok'] = True
except Exception:
    rep['error'] = traceback.format_exc()
open(os.path.join(ROOT, 'Logs', 'ue_survey_area_%s.json' % LEVEL.rsplit('/', 1)[1]), 'w').write(json.dumps(rep, indent=1, default=str))
unreal.log_warning('[HubSurvey] area COMPLETE ' + LEVEL)
