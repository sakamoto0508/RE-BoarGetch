"""Re-imports rebuilt static meshes over the assets they came from (headless; run with the editor closed).
UnrealEditor-Cmd <project> -run=pythonscript -script=SourceArt/Tools/ue_reimport_meshes.py -ReimportList=<txt>
The list file has one FBX path per line (absolute, or relative to the project). Each FBX replaces the one asset in
/Game with the same name; a mesh without such an asset is skipped and reported, nothing new is created.
Kept as they were: every material slot's material, the collision trace flag, and the simple collision. A mesh that
had simple collision is imported with collision on (so its UCX hulls come in again) and must come back with the
same number of shapes; one that had none is imported without. Every save is checked.
Writes SourceArt/Tools/Logs/ue_reimport_meshes.json."""
import os, json, traceback, unreal

PROJECT = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())
args = unreal.SystemLibrary.get_command_line().split()
LIST = next((a.split('=', 1)[1] for a in args if a.startswith('-ReimportList=')), None)
LOG = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'Logs')
eal = unreal.EditorAssetLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()
rep = {'meshes': {}, 'skipped': []}


def shapes(sm):
    bs = sm.get_editor_property('body_setup')
    if not bs:
        return 0, None
    g = bs.get_editor_property('agg_geom')
    n = sum(len(g.get_editor_property(k)) for k in ('box_elems', 'sphere_elems', 'sphyl_elems', 'convex_elems'))
    return n, bs.get_editor_property('collision_trace_flag')


def find(name):
    ar = unreal.AssetRegistryHelpers.get_asset_registry()
    hits = [str(a.package_name) for a in ar.get_assets_by_class(unreal.TopLevelAssetPath('/Script/Engine', 'StaticMesh'))
            if str(a.asset_name) == name and str(a.package_name).startswith('/Game/')]
    # the project's own content lives under /Game/REBoarGetch; older copies left elsewhere are ignored
    own = [h for h in hits if h.startswith('/Game/REBoarGetch/')]
    return own if own else hits


try:
    assert LIST and os.path.exists(LIST), 'pass -ReimportList=<file>'
    files = [l.strip() for l in open(LIST, encoding='utf-8') if l.strip()]
    for f in files:
        fbx = f if os.path.isabs(f) else os.path.join(PROJECT, f)
        name = os.path.splitext(os.path.basename(fbx))[0]
        hits = find(name)
        if len(hits) != 1:
            rep['skipped'].append([name, hits])
            continue
        path = hits[0]
        sm = unreal.load_asset(path)
        keep = {str(s.get_editor_property('material_slot_name')): s.get_editor_property('material_interface')
                for s in sm.get_editor_property('static_materials')}
        n0, flag = shapes(sm)
        tris0 = sm.get_num_triangles(0)
        t = unreal.AssetImportTask()
        t.set_editor_property('filename', fbx)
        t.set_editor_property('destination_path', path.rsplit('/', 1)[0])
        t.set_editor_property('replace_existing', True)
        t.set_editor_property('automated', True)
        ui = unreal.FbxImportUI()
        ui.set_editor_property('import_mesh', True)
        ui.set_editor_property('import_materials', False)
        ui.set_editor_property('import_textures', False)
        sd = ui.get_editor_property('static_mesh_import_data')
        sd.set_editor_property('combine_meshes', True)
        sd.set_editor_property('auto_generate_collision', n0 > 0)  # on = bring the UCX hulls in again
        t.set_editor_property('options', ui)
        tools.import_asset_tasks([t])
        sm = unreal.load_asset(path)
        missing = []
        for i, s in enumerate(sm.get_editor_property('static_materials')):
            key = str(s.get_editor_property('material_slot_name'))
            if key in keep and keep[key]:
                sm.set_material(i, keep[key])
            else:
                missing.append(key)
        if flag is not None:
            sm.get_editor_property('body_setup').set_editor_property('collision_trace_flag', flag)
        assert eal.save_asset(path, only_if_is_dirty=False), 'save failed: ' + path
        n1, _ = shapes(unreal.load_asset(path))
        rep['meshes'][name] = {'path': path, 'tris': [tris0, sm.get_num_triangles(0)], 'shapes': [n0, n1], 'new_slots': missing}
    rep['ok'] = all(v['shapes'][0] == v['shapes'][1] and not v['new_slots'] for v in rep['meshes'].values())
except Exception:
    rep['error'] = traceback.format_exc()
os.makedirs(LOG, exist_ok=True)
open(os.path.join(LOG, 'ue_reimport_meshes.json'), 'w').write(json.dumps(rep, indent=1, default=str))
unreal.log_warning('[Tools] reimport meshes COMPLETE')
