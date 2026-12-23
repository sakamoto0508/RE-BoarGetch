"""Read-only: simple collision count per imported gate mesh. Writes Logs/ue_check_gate_collision.json."""
import os, json, unreal
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sms = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem) or unreal.EditorStaticMeshLibrary
out = {}
for a in unreal.EditorAssetLibrary.list_assets('/Game/REBoarGetch/Levels/Lobby/Meshes/HubGates', recursive=False):
    sm = unreal.load_asset(a)
    if isinstance(sm, unreal.StaticMesh):
        out[sm.get_name()] = {'simple_collision': sms.get_simple_collision_count(sm),
                              'convex': sms.get_convex_collision_count(sm),
                              'lods': sm.get_num_lods(), 'lightmap_index': sm.get_editor_property('light_map_coordinate_index')}
open(os.path.join(ROOT, 'Logs', 'ue_check_gate_collision.json'), 'w').write(json.dumps(out, indent=1))
unreal.log_warning('[HubGates] collision check COMPLETE')
