"""Read-only survey of the three lobby gates (headless commandlet).
For each entrance / portal actor in L_Lobby_Redesign: class, transform, every primitive component with mesh,
relative transform, world bounds, collision profile and materials. Also lists the player capsule size.
Writes Logs/ue_survey_gates.json. Saves nothing."""
import os, json, traceback, unreal

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
LEVEL = os.environ.get('HUBGATE_LEVEL', '/Game/REBoarGetch/Levels/Lobby/L_Lobby_Redesign')
rep = {'actors': []}


def vec(v):
    return [round(v.x, 1), round(v.y, 1), round(v.z, 1)]


def rot(r):
    return [round(r.roll, 1), round(r.pitch, 1), round(r.yaw, 1)]


try:
    unreal.EditorLoadingAndSavingUtils.load_map(LEVEL)
    ea = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    for a in ea.get_all_level_actors():
        cls = a.get_class().get_name()
        label = a.get_actor_label()
        if not any(k in cls for k in ('StageEntrance', 'HubPortal', 'Portal')) and 'Portal' not in label and 'Entrance' not in label:
            continue
        info = {'label': label, 'class': cls, 'loc': vec(a.get_actor_location()), 'rot': rot(a.get_actor_rotation()),
                'scale': vec(a.get_actor_scale3d()), 'folder': str(a.get_folder_path()), 'comps': []}
        o, e = a.get_actor_bounds(False)
        info['bounds_origin'], info['bounds_extent'] = vec(o), vec(e)
        for c in a.get_components_by_class(unreal.PrimitiveComponent):
            ci = {'name': c.get_name(), 'type': c.get_class().get_name(),
                  'rel_loc': vec(c.get_editor_property('relative_location')),
                  'rel_rot': rot(c.get_editor_property('relative_rotation')),
                  'rel_scale': vec(c.get_editor_property('relative_scale3d')),
                  'collision': str(c.get_collision_profile_name()), 'visible': c.is_visible()}
            try:
                o2, e2, _ = unreal.SystemLibrary.get_component_bounds(c)
                ci['world_origin'], ci['world_extent'] = vec(o2), vec(e2)
            except Exception as ex:
                ci['bounds_err'] = str(ex)
            if isinstance(c, unreal.StaticMeshComponent):
                m = c.get_editor_property('static_mesh')
                ci['mesh'] = m.get_path_name() if m else None
                if m:
                    bb = m.get_bounding_box()
                    ci['mesh_bounds'] = [vec(bb.min), vec(bb.max)]
                ci['mats'] = [x.get_path_name() if x else None for x in c.get_materials()]
            if isinstance(c, unreal.BoxComponent):
                ci['box_extent'] = vec(c.get_editor_property('box_extent'))
            info['comps'].append(ci)
        for prop in ('DestinationAsset', 'Action', 'Visual', 'Barrier'):
            try:
                v = a.get_editor_property(prop)
                info[prop] = str(v.get_path_name() if hasattr(v, 'get_path_name') else v)
            except Exception:
                pass
        rep['actors'].append(info)
        if 'Start' in cls:
            pass
    for a in ea.get_all_level_actors():
        if isinstance(a, unreal.PlayerStart) or 'Hologram' in a.get_actor_label():
            o, e = a.get_actor_bounds(False)
            rep.setdefault('others', []).append({'label': a.get_actor_label(), 'class': a.get_class().get_name(),
                                                 'loc': vec(a.get_actor_location()), 'rot': rot(a.get_actor_rotation()),
                                                 'bounds_origin': vec(o), 'bounds_extent': vec(e)})
    pc = unreal.load_class(None, '/Game/REBoarGetch/BP/Player/BP_PlayerCharacter.BP_PlayerCharacter_C') if unreal.EditorAssetLibrary.does_asset_exist('/Game/REBoarGetch/BP/Player/BP_PlayerCharacter') else None
    if pc:
        cdo = unreal.get_default_object(pc)
        cap = cdo.get_editor_property('capsule_component')
        rep['player_capsule'] = [cap.get_unscaled_capsule_radius(), cap.get_unscaled_capsule_half_height()]
    rep['ok'] = True
except Exception:
    rep['error'] = traceback.format_exc()
os.makedirs(os.path.join(ROOT, 'Logs'), exist_ok=True)
open(os.path.join(ROOT, 'Logs', 'ue_survey_gates_%s.json' % LEVEL.rsplit('/', 1)[1]), 'w').write(json.dumps(rep, indent=1))
unreal.log_warning('[HubGate] survey gates COMPLETE')
