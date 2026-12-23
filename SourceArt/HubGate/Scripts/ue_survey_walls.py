"""Read-only wall survey of L_Lobby_Redesign with line traces. Writes Logs/lobby_walls.json:
per direction the wall plane distance, and a coarse grid (along x height) of wall hits so openings show up."""
import os, json, traceback, unreal

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
rep = {}
try:
    unreal.EditorLoadingAndSavingUtils.load_map('/Game/REBoarGetch/Levels/Lobby/L_Lobby_Redesign')
    world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    reg = unreal.AssetRegistryHelpers.get_asset_registry()
    # warm collision (traces return None right after load otherwise)
    unreal.get_editor_subsystem(unreal.EditorValidatorSubsystem).validate_assets_with_settings(
        [reg.get_asset_by_object_path('/Game/REBoarGetch/Levels/Lobby/L_Lobby_Redesign.L_Lobby_Redesign')], unreal.ValidateAssetsSettings())
    def trace(a, b):
        h = unreal.SystemLibrary.line_trace_single(world, unreal.Vector(*a), unreal.Vector(*b), unreal.TraceTypeQuery.TRACE_TYPE_QUERY1,
                                                   False, [], unreal.DrawDebugTrace.NONE, True)
        if not h:
            return None
        t = h.to_tuple()
        loc, actor = t[4], t[9]
        return {'loc': [round(loc.x), round(loc.y), round(loc.z)], 'actor': actor.get_actor_label() if actor else None}
    rep['ceiling'] = trace((0, 0, 200), (0, 0, 5000))
    rep['ceiling_side'] = trace((-1200, 800, 200), (-1200, 800, 5000))
    dirs = {'+X': (1, 0), '-X': (-1, 0), '+Y': (0, 1), '-Y': (0, -1)}
    for k, (dx, dy) in dirs.items():
        rows = []
        for z in range(50, 1601, 100):
            row = []
            rng = range(-1700, 1701, 100)
            for s in rng:
                ox, oy = (0, s) if dx else (s, 0)
                h = trace((ox, oy, z), (ox + dx * 3000, oy + dy * 3000, z))
                row.append(None if not h else (abs(h['loc'][0]) if dx else abs(h['loc'][1]), h['actor']))
            rows.append({'z': z, 'hits': row})
        rep[k] = rows
except Exception:
    rep['error'] = traceback.format_exc()
open(os.path.join(ROOT, 'Logs', 'lobby_walls.json'), 'w').write(json.dumps(rep, indent=0, default=str))
unreal.log_warning('[HubGate] walls COMPLETE')
