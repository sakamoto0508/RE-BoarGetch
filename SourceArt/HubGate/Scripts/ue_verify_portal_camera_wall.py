"""Read-only check of CameraWall (headless). Sweeps the camera probe (12 cm sphere, 350 cm arm) from each arrival point,
and reads the wall's collision back from the placed portals.
Writes Logs/ue_verify_portal_camera_wall.json."""
import os, json, math, traceback, unreal

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
L = '/Game/REBoarGetch/Levels/'
CASES = {L + 'GadgetLab/L_GadgetLab_Redesign_ArtPass': 'BP_Portal_LabReturnToLobby_GadgetArtPass_C',
         L + 'Archive/L_Archive_Redesign_ArtPass': 'BP_Portal_ReturnToLobby_ArchiveArtPass_C',
         L + 'Test/L_GadgetTest_Radar': 'BP_Portal_TestReturnToLab_C'}
CAMERA = unreal.TraceTypeQuery.TRACE_TYPE_QUERY2
CC = unreal.CollisionChannel
rep = {}


def sweep(world, a, b):
    h = unreal.SystemLibrary.sphere_trace_single(world, a, b, 12.0, CAMERA, False, [], unreal.DrawDebugTrace.NONE, True)
    if not h:
        return None
    t = h.to_tuple()
    comp = next((x for x in t if isinstance(x, unreal.PrimitiveComponent)), None)
    return {'dist': round((t[4] - a).length()), 'comp': comp.get_name() if comp else None}


try:
    for path, cls in CASES.items():
        unreal.EditorLoadingAndSavingUtils.load_map(path)
        world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
        assert world.get_path_name().startswith(path + '.')
        data = unreal.EditorAssetLibrary.find_asset_data(path)
        unreal.get_editor_subsystem(unreal.EditorValidatorSubsystem).validate_assets_with_settings([data], unreal.ValidateAssetsSettings())
        acts = unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors()
        start = next(a for a in acts if isinstance(a, unreal.PlayerStart)).get_actor_location()
        portal = next(a for a in acts if a.get_class().get_name() == cls)
        by = {c.get_name(): c for c in portal.get_components_by_class(unreal.PrimitiveComponent)}
        w = by.get('CameraWall')
        r = rep[path] = {'start': str(start), 'wall': None, 'sweeps': {}}
        if w:
            r['wall'] = {'loc': str(w.get_world_location()), 'extent': str(w.get_scaled_box_extent()), 'enabled': str(w.get_collision_enabled()),
                         'responses': {n: str(w.get_collision_response_to_channel(getattr(CC, n))) for n in
                                       ('ECC_CAMERA', 'ECC_PAWN', 'ECC_VISIBILITY', 'ECC_WORLD_STATIC', 'ECC_WORLD_DYNAMIC', 'ECC_PHYSICS_BODY')},
                         'overlap_events': w.get_editor_property('generate_overlap_events'), 'nav': w.get_editor_property('can_ever_affect_navigation'),
                         'hidden_in_game': w.get_editor_property('hidden_in_game')}
        r['surface_x'] = by['PortalSurface'].get_world_location().x
        for pitch in (-35, -15, 0):
            for yaw in (-30, 0, 30):
                p, y = math.radians(pitch), math.radians(yaw)
                d = unreal.Vector(math.cos(p) * math.cos(y), math.cos(p) * math.sin(y), math.sin(p))
                r['sweeps']['pitch %d yaw %d' % (pitch, yaw)] = sweep(world, start, start - d * 350.0)
    rep['ok'] = True
except Exception:
    rep['error'] = traceback.format_exc()
open(os.path.join(ROOT, 'Logs', 'ue_verify_portal_camera_wall.json'), 'w').write(json.dumps(rep, indent=1))
unreal.log_warning('[HubGate] verify portal camera wall COMPLETE')
