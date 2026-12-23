"""Gives the remaining boar artwork the whole-boar side view (build_gate.BOAR_ICON) used in the lobby (headless; run
with the editor closed). Re-runnable. Re-imports:
  SM_HubPractice_Goal  the boar inside the target ring on the practice goal tower (L_Lobby_Redesign)
  SM_ArchWall          the boar on the two record screens of L_Archive_Redesign_ArtPass
  SM_HubGate_Stage     the name plate of the HubGate stage gate kit (no level uses it today; kept in step with its
                       source so the kit stays consistent)
Every material slot keeps the material it has now. The collision is read before and after (simple shapes by type
and the trace flag) and must come out the same; the practice goal is walkable, so its UCX box is checked too.
Writes Logs/ue_apply_boar_icon_others.json."""
import os, json, traceback, unreal

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
GATE_MATS = '/Game/REBoarGetch/Levels/Lobby/Materials/HubGate'
MESHES = ['SM_HubPractice_Goal', 'SM_ArchWall', 'SM_HubGate_Stage']
eal = unreal.EditorAssetLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()
rep = {}


def find(name):
    hits = [p for p in eal.list_assets('/Game/REBoarGetch/Levels/Lobby', recursive=True, include_folder=False) if p.split('/')[-1].split('.')[0] == name]
    assert len(hits) == 1, (name, hits)
    return hits[0].split('.')[0]


def collision(sm):
    bs = sm.get_editor_property('body_setup')
    g = bs.get_editor_property('agg_geom')
    out = {'trace': str(bs.get_editor_property('collision_trace_flag')).split('.')[-1].split(':')[0]}
    for k in ('box_elems', 'sphere_elems', 'sphyl_elems', 'convex_elems'):
        try:
            out[k] = len(g.get_editor_property(k))
        except Exception as ex:
            out[k] = 'n/a'
    boxes = []
    try:
        for b in g.get_editor_property('box_elems'):
            boxes.append([round(b.get_editor_property(a), 1) for a in ('x', 'y', 'z')] + [str(b.get_editor_property('center'))[-60:]])
    except Exception:
        pass
    out['boxes'] = boxes
    return out


def reimport(path, fbx):
    sm = unreal.load_asset(path)
    keep = {str(s.get_editor_property('material_slot_name')): s.get_editor_property('material_interface')
            for s in sm.get_editor_property('static_materials')}
    flag = sm.get_editor_property('body_setup').get_editor_property('collision_trace_flag')
    before = {'tris': sm.get_num_triangles(0), 'collision': collision(sm)}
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
    sd.set_editor_property('auto_generate_collision', False)
    t.set_editor_property('options', ui)
    tools.import_asset_tasks([t])
    sm = unreal.load_asset(path)
    slots = []
    for i, s in enumerate(sm.get_editor_property('static_materials')):
        key = str(s.get_editor_property('material_slot_name'))
        m = keep.get(key) or unreal.load_asset(GATE_MATS + '/MI_HubGate_' + key)
        if m:
            sm.set_material(i, m)
        slots.append([key, m.get_name() if m else None])
    sm.get_editor_property('body_setup').set_editor_property('collision_trace_flag', flag)
    assert eal.save_asset(path, only_if_is_dirty=False), 'save failed: ' + path
    after = {'tris': sm.get_num_triangles(0), 'collision': collision(sm)}
    return {'path': path, 'before': before, 'after': after, 'slots': slots,
            'collision_same': before['collision'] == after['collision']}


try:
    rep['meshes'] = {n: reimport(find(n), os.path.join(ROOT, 'FBX', n + '.fbx')) for n in MESHES}
    rep['ok'] = all(v['collision_same'] for v in rep['meshes'].values())
except Exception:
    rep['error'] = traceback.format_exc()
open(os.path.join(ROOT, 'Logs', 'ue_apply_boar_icon_others.json'), 'w').write(json.dumps(rep, indent=1, default=str))
unreal.log_warning('[HubLobby] boar icon others COMPLETE')
