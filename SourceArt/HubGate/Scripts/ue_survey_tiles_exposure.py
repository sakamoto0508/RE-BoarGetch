"""Read-only survey of L_Lobby_Redesign (headless): the direction tiles and the route / approach blocks around them
(bounds, collision, mesh), and every post process volume's exposure settings. Saves nothing.
Writes Logs/ue_survey_tiles_exposure.json."""
import os, json, traceback, unreal

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
LEVEL = '/Game/REBoarGetch/Levels/Lobby/L_Lobby_Redesign'
PREFIX = ('Port_DirectionTile_', 'StageApproach', 'HubFloor_Routes', 'LobbyFloor')
PP_KEYS = ['auto_exposure_method', 'auto_exposure_bias', 'auto_exposure_min_brightness', 'auto_exposure_max_brightness',
           'auto_exposure_apply_physical_camera_exposure', 'auto_exposure_speed_up', 'auto_exposure_speed_down',
           'bloom_intensity', 'local_exposure_shadow_contrast_scale', 'local_exposure_highlight_contrast_scale']
rep = {'tiles': [], 'pp': []}
r = lambda v: [round(v.x, 1), round(v.y, 1), round(v.z, 1)]
try:
    unreal.EditorLoadingAndSavingUtils.load_map(LEVEL)
    w = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    assert w.get_path_name().startswith(LEVEL + '.'), w.get_path_name()
    for a in unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors():
        lab = a.get_actor_label()
        if lab.startswith(PREFIX):
            o, e = a.get_actor_bounds(False)
            d = {'label': lab, 'class': a.get_class().get_name(), 'loc': r(a.get_actor_location()), 'scale': r(a.get_actor_scale3d()),
                 'bmin': r(o - e), 'bmax': r(o + e), 'comps': []}
            for c in a.get_components_by_class(unreal.StaticMeshComponent):
                sm = c.get_editor_property('static_mesh')
                d['comps'].append({'mesh': sm.get_path_name() if sm else None, 'vis': c.get_editor_property('visible'),
                                   'coll': str(c.get_collision_enabled()), 'profile': str(c.get_collision_profile_name()),
                                   'nav': c.get_editor_property('can_ever_affect_navigation'), 'mobility': str(c.get_editor_property('mobility'))})
            rep['tiles'].append(d)
        if isinstance(a, unreal.PostProcessVolume):
            s = a.get_editor_property('settings')
            pp = {'label': lab, 'unbound': a.get_editor_property('unbound'), 'priority': a.get_editor_property('priority')}
            for k in PP_KEYS:
                try:
                    pp[k] = str(s.get_editor_property(k))
                    pp['override_' + k] = s.get_editor_property('override_' + k)
                except Exception as ex:
                    pp[k] = 'n/a'
            rep['pp'].append(pp)
    rep['ok'] = True
except Exception:
    rep['error'] = traceback.format_exc()
open(os.path.join(ROOT, 'Logs', 'ue_survey_tiles_exposure.json'), 'w').write(json.dumps(rep, indent=1, default=str))
unreal.log_warning('[HubSurvey] tiles / exposure COMPLETE')
