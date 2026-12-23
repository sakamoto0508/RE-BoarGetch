"""既存アミ（mushitoriami）をプレイヤーの手に付けた状態で、握り位置・柄・枠・袋の寸法を測る（読み取り専用）。

  "C:/Program Files/Blender Foundation/Blender 5.2/blender.exe" -b --factory-startup --python SourceArt/NetGear/Scripts/probe_old_net.py

SourceArt/StageClear/UEExport の Player_Mesh / A_Player_Idle / Net_Mesh FBX と socket_probe.json を使う。
寸法は Mesh の素の単位（UE の mushitoriami と同じ cm、BP では Socket 0.63 × Component 0.63 = 0.3969 倍で表示）。
Log: SourceArt/NetGear/Logs/probe_old_net.json
"""
import bpy, json, math, os, sys
from mathutils import Matrix, Vector

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
sys.path.insert(0, os.path.join(os.path.dirname(ROOT), 'StageClear', 'Scripts'))
import victory_common as V  # noqa: E402

SCALE = 0.63 * 0.63


def main():
    V.reset()
    rig, body, idle = V.load_rig()
    net = V.attach_net(rig)
    bpy.context.view_layer.update()
    # Net mesh coordinates: me was transformed to cm Blender axes (= S * p_ue); obj.matrix_world = UE_TO_WORLD @ T @ S
    # so the mesh-local point p (cm, Blender axes) is p_ue = S * p ; world = matrix_world @ p.
    co = [v.co.copy() for v in net.data.vertices]
    ue = [Vector((c.x, -c.y, c.z)) for c in co]
    mn = Vector([min(p[i] for p in ue) for i in range(3)])
    mx = Vector([max(p[i] for p in ue) for i in range(3)])
    rep = {'raw_bbox_ue': [list(map(lambda x: round(x, 2), mn)), list(map(lambda x: round(x, 2), mx))],
           'ingame_scale': SCALE}
    # handle: verts with |x|<6 and z<230 -> radius profile along z
    handle = [p for p in ue if p.z < 236]
    rings = {}
    for p in handle:
        k = int(p.z // 10) * 10
        r = math.hypot(p.x, p.y)
        rings.setdefault(k, []).append(r)
    rep['handle_radius_by_z'] = {k: round(max(v), 2) for k, v in sorted(rings.items())}
    hoop = [p for p in ue if p.z >= 236]
    rep['hoop_x_range'] = [round(min(p.x for p in hoop), 2), round(max(p.x for p in hoop), 2)]
    rep['hoop_z_range'] = [round(min(p.z for p in hoop), 2), round(max(p.z for p in hoop), 2)]
    rep['bag_y_min'] = round(min(p.y for p in ue), 2)
    # hoop ring: verts near y ~ 0 plane
    ring = [p for p in hoop if p.y > -4]
    rep['hoop_ring_y_range'] = [round(min(p.y for p in ring), 2), round(max(p.y for p in ring), 2)]
    rep['hoop_center_guess'] = [0.0, 0.0, round((min(p.z for p in ring) + max(p.z for p in ring)) / 2, 2)]
    # hand: centroid of hand_r weighted verts (world), projected on handle axis
    dg = bpy.context.evaluated_depsgraph_get()
    ev = body.evaluated_get(dg)
    me = ev.to_mesh()
    gi = body.vertex_groups['hand_r'].index
    pts = []
    for v in me.vertices:
        for g in v.groups:
            if g.group == gi and g.weight > 0.6:
                pts.append(ev.matrix_world @ v.co)
    palm = sum(pts, Vector()) / len(pts)
    W = net.matrix_world
    base, top = W @ Vector((0, 0, 0)), W @ Vector((0, 0, 241.3))
    axis = (top - base)
    L = axis.length
    t = (palm - base).dot(axis) / (L * L)
    closest = base + axis * t
    rep['palm_world_m'] = list(map(lambda x: round(x, 4), palm))
    rep['handle_world_len_m'] = round(L, 4)
    rep['grip_param_raw_z'] = round(t * 241.3, 2)
    rep['palm_to_axis_m'] = round((palm - closest).length, 4)
    # world scale check
    rep['world_total_len_m'] = round((W @ Vector((0, 0, 334.8)) - base).length, 4)
    ev.to_mesh_clear()
    os.makedirs(os.path.join(ROOT, 'Logs'), exist_ok=True)
    with open(os.path.join(ROOT, 'Logs', 'probe_old_net.json'), 'w') as f:
        json.dump(rep, f, indent=1)
    print('PROBE', json.dumps(rep))


main()
