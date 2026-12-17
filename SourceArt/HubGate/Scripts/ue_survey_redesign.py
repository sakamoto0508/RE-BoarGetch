"""Read-only survey of L_Lobby_Redesign for the art pass: removal candidates (free-standing columns and their
energy sleeves, nature), floor heights, lights, and whether the level script references actors.
Writes Logs/redesign_survey.json."""
import os, json, traceback, unreal

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
LEVEL = '/Game/REBoarGetch/Levels/Lobby/L_Lobby_Redesign'
COLUMN_XY = [(-650, -610), (-650, 610), (650, -610), (650, 610)]
rep = {'columns': [], 'nature': [], 'floor': {}, 'lights': []}
try:
    unreal.EditorLoadingAndSavingUtils.load_map(LEVEL)
    world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    reg = unreal.AssetRegistryHelpers.get_asset_registry()
    unreal.get_editor_subsystem(unreal.EditorValidatorSubsystem).validate_assets_with_settings(
        [reg.get_asset_by_object_path(LEVEL + '.L_Lobby_Redesign')], unreal.ValidateAssetsSettings())
    ea = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    for a in ea.get_all_level_actors():
        lab, loc = a.get_actor_label(), a.get_actor_location()
        folder = str(a.get_folder_path())
        near_col = any(abs(loc.x - x) < 90 and abs(loc.y - y) < 90 for x, y in COLUMN_XY)
        row = {'label': lab, 'folder': folder, 'loc': [round(loc.x), round(loc.y), round(loc.z)], 'hidden': a.get_editor_property('hidden')}
        c = a.get_component_by_class(unreal.StaticMeshComponent)
        if c:
            row['collision'] = str(c.get_collision_enabled()).split('.')[-1].rstrip('>')
            row['mesh'] = c.get_editor_property('static_mesh').get_path_name().split('.')[-1] if c.get_editor_property('static_mesh') else None
        if near_col and isinstance(a, unreal.StaticMeshActor):
            rep['columns'].append(row)
        if folder.endswith('Garden') or 'Grass' in lab or 'Tree' in lab or 'Bush' in lab or 'Rock' in lab:
            rep['nature'].append(row)
        if isinstance(a, unreal.Light) or isinstance(a, unreal.SkyLight):
            lc = a.get_component_by_class(unreal.LightComponentBase)
            rep['lights'].append({'label': lab, 'class': a.get_class().get_name(), 'loc': row['loc'],
                                  'intensity': lc.get_editor_property('intensity')})
    def down(x, y):
        h = unreal.SystemLibrary.line_trace_single(world, unreal.Vector(x, y, 400), unreal.Vector(x, y, -200),
                                                   unreal.TraceTypeQuery.TRACE_TYPE_QUERY1, False, [], unreal.DrawDebugTrace.NONE, True)
        if not h:
            return None
        t = h.to_tuple()
        return [round(t[4].z, 1), t[9].get_actor_label() if t[9] else None]
    for x in range(-1700, 1701, 340):
        for y in range(-1400, 1401, 350):
            rep['floor']['%d,%d' % (x, y)] = down(x, y)
    for p in [(0, -700), (0, 700), (0, -1000), (0, 1000), (900, 0), (700, 0), (-450, 0), (-1000, 0), (0, -650), (0, 650)]:
        rep['floor']['%d,%d' % p] = down(*p)
    ls = world.get_editor_property('persistent_level')
    try:
        bp = unreal.EditorLevelLibrary.get_level_script_blueprint() if hasattr(unreal.EditorLevelLibrary, 'get_level_script_blueprint') else None
        rep['level_script'] = str(bp)
    except Exception as ex:
        rep['level_script'] = 'n/a %s' % ex
except Exception:
    rep['error'] = traceback.format_exc()
open(os.path.join(ROOT, 'Logs', 'redesign_survey.json'), 'w').write(json.dumps(rep, indent=0, default=str))
unreal.log_warning('[HubGate] survey COMPLETE')
