"""Measure the real player's height and right hand in Blender (read-only probe).
Run: blender -b --factory-startup --python SourceArt/Radar/Scripts/probe_player_hand.py
Writes SourceArt/Radar/Logs/probe_player_hand.json
"""
import bpy, json, os, sys
from mathutils import Vector

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
sys.path.insert(0, os.path.join(os.path.dirname(ROOT), 'StageClear', 'Scripts'))
import victory_common as V  # noqa: E402

V.reset()
rig, body, idle = V.load_rig()
bpy.context.view_layer.update()
dg = bpy.context.evaluated_depsgraph_get()
ev = body.evaluated_get(dg)
me = ev.to_mesh()
mw = body.matrix_world
cos = [mw @ v.co for v in me.vertices]
out = {'bones': [b.name for b in rig.data.bones if 'hand' in b.name or any(k in b.name for k in ('index', 'middle', 'pinky', 'ring', 'thumb'))]}
zs = [c.z for c in cos]
out['body_height_m'] = max(zs) - min(zs)
out['body_min_z_m'] = min(zs)
gi = {g.name: g.index for g in body.vertex_groups}
hand_names = [n for n in gi if n.endswith('_r') and any(k in n for k in ('hand', 'index', 'middle', 'pinky', 'ring', 'thumb'))]
out['hand_groups'] = hand_names
idx = {gi[n] for n in hand_names}
pts = []
for v, c in zip(me.vertices, cos):
    w = sum(g.weight for g in v.groups if g.group in idx)
    if w > 0.5:
        pts.append(c)
out['hand_vert_count'] = len(pts)
if pts:
    mn = Vector((min(p.x for p in pts), min(p.y for p in pts), min(p.z for p in pts)))
    mx = Vector((max(p.x for p in pts), max(p.y for p in pts), max(p.z for p in pts)))
    out['hand_bbox_world_m'] = [list(mn), list(mx)]
    out['hand_bbox_size_cm'] = [round((mx - mn)[i] * 100, 2) for i in range(3)]
pb = rig.pose.bones
heads = {}
for n in out['bones']:
    b = pb[n]
    heads[n] = {'head_cm': [round(x * 100, 2) for x in (rig.matrix_world @ b.head)],
                'tail_cm': [round(x * 100, 2) for x in (rig.matrix_world @ b.tail)]}
out['bone_world_cm'] = heads
hr = rig.matrix_world @ pb['hand_r'].matrix
out['hand_r_world_matrix'] = [list(r) for r in hr]
ev.to_mesh_clear()
os.makedirs(os.path.join(ROOT, 'Logs'), exist_ok=True)
json.dump(out, open(os.path.join(ROOT, 'Logs', 'probe_player_hand.json'), 'w'), indent=1)
print('[probe] COMPLETE')
