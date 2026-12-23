"""Read-only: component templates of the hub portal BPs and sizes of candidate meshes (gadget / boar display reuse).
Writes Logs/ue_survey_portal_bps.json."""
import os, json, traceback, unreal
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
BPS = ['BP_HubPortal', 'BP_Portal_ToGadgetLab', 'BP_Portal_ToArchive', 'BP_Portal_ReturnToLobby', 'BP_Portal_GadgetTest',
       'BP_StageEntrance_Stage01', 'BP_Display_Net']
MESHES = ['/Game/REBoarGetch/Levels/Lobby/Meshes/SM_Hub3_Portal_Ivory', '/Game/REBoarGetch/Levels/Lobby/Meshes/SM_GateEnergy_Ivory', '/Game/REBoarGetch/Levels/Lobby/Meshes/SM_DataPortal_Surface']
rep = {}
sds = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
lib = unreal.SubobjectDataBlueprintFunctionLibrary


def v(x):
    return [round(x.x, 1), round(x.y, 1), round(x.z, 1)]


for n in BPS:
    try:
        bp = unreal.load_asset('/Game/REBoarGetch/BP/Lobby/' + n)
        out = {'parent': str(bp.get_editor_property('parent_class').get_name()) if bp else None, 'comps': []}
        for h in sds.k2_gather_subobject_data_for_blueprint(bp):
            o = lib.get_object(lib.get_data(h))
            if not isinstance(o, unreal.SceneComponent):
                continue
            c = {'name': o.get_name(), 'type': o.get_class().get_name(), 'loc': v(o.get_editor_property('relative_location')),
                 'rot': str(o.get_editor_property('relative_rotation')), 'scale': v(o.get_editor_property('relative_scale3d'))}
            if isinstance(o, unreal.StaticMeshComponent):
                m = o.get_editor_property('static_mesh')
                c['mesh'] = m.get_path_name() if m else None
                if m:
                    b = m.get_bounding_box()
                    c['mesh_bounds'] = [v(b.min), v(b.max)]
            if isinstance(o, unreal.SkeletalMeshComponent):
                m = o.get_editor_property('skeletal_mesh_asset')
                c['skel'] = m.get_path_name() if m else None
            if isinstance(o, unreal.BoxComponent):
                c['box'] = v(o.get_editor_property('box_extent'))
            out['comps'].append(c)
        rep[n] = out
    except Exception:
        rep[n] = traceback.format_exc()
for p in MESHES:
    m = unreal.load_asset(p)
    if m:
        b = m.get_bounding_box()
        rep[p] = [v(b.min), v(b.max), m.get_num_triangles(0)]
# candidate display assets
ar = unreal.AssetRegistryHelpers.get_asset_registry()
cands = []
for a in ar.get_assets_by_path('/Game', recursive=True):
    n = str(a.asset_name)
    cl = str(a.asset_class_path.asset_name)
    if cl in ('StaticMesh', 'SkeletalMesh') and any(k in n.lower() for k in ('net', 'radar', 'boar', 'sword', 'boot', 'gadget', 'trophy', 'medal', 'book')) \
            and 'InportAssets' not in str(a.package_path):
        cands.append([str(a.package_name), cl])
rep['display_candidates'] = cands
open(os.path.join(ROOT, 'Logs', 'ue_survey_portal_bps.json'), 'w').write(json.dumps(rep, indent=1))
unreal.log_warning('[HubGate] portal bps COMPLETE')
