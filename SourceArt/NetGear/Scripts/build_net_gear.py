"""Net Gear (research capture net, same product line as the Boar Radar): Skeletal Mesh that drops in for mushitoriami.

  "C:/Program Files/Blender Foundation/Blender 5.2/blender.exe" -b --factory-startup --python SourceArt/NetGear/Scripts/build_net_gear.py

Compatibility with the existing net (SourceArt/StageClear/UEExport/Net_Mesh.fbx = /Game/REBoarGetch/Art/Meshes/Net/mushitoriami):
- Same space as mushitoriami (cm in the mesh's own units; the BP shows it at component scale 0.63): origin at the bottom
  end of the pole, +Z up the pole, hoop in the XZ plane centred at Z 287.5 (outer radius 47), bag hanging toward -Y.
- Same armature (bone names, hierarchy and positions are taken from Net_Mesh.fbx), so the FBX imports onto
  mushitoriami_Skeleton: pole -> Bone, hoop and control unit -> Bone_001, bag -> Bone_002..Bone_009 by depth (the
  bones are not animated today; the weights keep a later sway usable).
- The right hand holds the pole at Z ~118 and the left hand slides between Z ~47 and ~125 in the swing, so the blue
  rubber grip runs from Z 7.5 to 136.

Design: white body, blue sleeves / panels / rubber grip, yellow bands, cyan light lines on the lower left / right of the
hoop and a small cyan panel on the control unit where the pole meets the hoop. The bag is one light surface; the mesh
pattern is drawn by a masked material (UV: U round the bag 0..1, V rim -> tip 0..1 by arc length).

Material slots: Body_White, Panel_Blue, Accent_Yellow, Glow, Net.
Outputs: Blend/NetGear.blend, FBX/SK_NetGear.fbx, Logs/build_net_gear.json, Screenshots/*.png
"""
import bpy, bmesh, math, os, sys, json
import numpy as np
from mathutils import Vector, Matrix
from mathutils.bvhtree import BVHTree

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
ART = os.path.dirname(ROOT)
sys.path.insert(0, os.path.join(ART, 'HubGate', 'Scripts'))
sys.path.insert(0, os.path.join(ART, 'StageClear', 'Scripts'))
import gate_kit as K  # noqa: E402
import victory_common as V  # noqa: E402

OLD_FBX = os.path.join(ART, 'StageClear', 'UEExport', 'Net_Mesh.fbx')
COMPONENT_SCALE = 0.63            # BP_NetGadget / BP_Display_Net show the mesh at this scale

# ---------------------------------------------------------------- dimensions (mesh units = mushitoriami units)
ZC = 287.5                        # hoop centre (old hoop Z 240.2 .. 334.8)
R_IN, R_OUT = 42.0, 47.0          # hoop ring radial extent (old outer radius 47.0)
RM = (R_IN + R_OUT) / 2
RING_A, RING_B = (R_OUT - R_IN) / 2, 2.1   # ring cross-section half sizes: radial, along Y
N_RING = 48
GRIP_Z0, GRIP_Z1 = 7.5, 136.5     # blue rubber
SHAFT_R = 2.3
UNIT_Y = 4.2                      # control unit half depth
BAG_SEGS = 24
NET_CELLS_U, NET_CELLS_V = 18, 8  # diamond cells round the bag / rim -> tip (material defaults)
# bone heads along the bag (depth = -Y), from Net_Mesh.fbx
CHAIN = [('Bone_002', 5.7), ('Bone_003', 28.1), ('Bone_004', 47.0), ('Bone_005', 63.6), ('Bone_006', 76.6),
         ('Bone_007', 84.3), ('Bone_008', 90.4), ('Bone_009', 95.0)]

HEX = {'Body_White': 'ECE8DF', 'Panel_Blue': '3E5F94', 'Accent_Yellow': 'F2B51D', 'Glow': '33E6F2', 'Net': 'EEECE6'}
SLOT_OF = {'White': 'Body_White', 'Blue': 'Panel_Blue', 'Yellow': 'Accent_Yellow', 'Cyan': 'Glow', 'Glass': 'Net'}


def srgb_to_linear(c):
    return c / 12.92 if c <= 0.04045 else ((c + 0.055) / 1.055) ** 2.4


def hex_rgba(h):
    return tuple(srgb_to_linear(int(h[i:i + 2], 16) / 255.0) for i in (0, 2, 4)) + (1.0,)


def superellipse(a, b, m, n, offset=0.5):
    pts = []
    for i in range(n):
        th = 2 * math.pi * (i + offset) / n
        c, s = math.cos(th), math.sin(th)
        pts.append((a * math.copysign(abs(c) ** (2.0 / m), c), b * math.copysign(abs(s) ** (2.0 / m), s)))
    return pts


def rounded_rect(w, h, r, cy=0.0, cz=0.0, n=3):
    pts = []
    for qy, qz, a0 in ((w / 2 - r, h / 2 - r, 0), (-w / 2 + r, h / 2 - r, 90), (-w / 2 + r, -h / 2 + r, 180),
                       (w / 2 - r, -h / 2 + r, 270)):
        for k in range(n + 1):
            a = math.radians(a0 + 90.0 * k / n)
            pts.append((cy + qy + r * math.cos(a), cz + qz + r * math.sin(a)))
    return pts


def side_prism(outline_xz, y0, y1):
    """Outline in the XZ plane extruded along Y from y0 to y1."""
    return K.prism([(-x, z) for x, z in outline_xz], y0, y1), K.Rz(90)


def hoop_dir(phi):
    """Unit radial direction in the hoop plane; phi in degrees, 0 = top, 90 = +X, 180 = bottom (control unit)."""
    a = math.radians(phi)
    return Vector((math.sin(a), 0.0, math.cos(a)))


def sweep(phi0, phi1, sec, closed=False, step=7.5, rm=RM):
    """Section [(radial offset, y)] swept round the hoop centre from phi0 to phi1 (capped unless closed)."""
    n = max(1, int(math.ceil(abs(phi1 - phi0) / step)))
    bm = bmesh.new()
    rings = []
    for i in range(n if closed else n + 1):
        d = hoop_dir(phi0 + (phi1 - phi0) * i / n)
        rings.append([bm.verts.new(Vector((0, 0, ZC)) + d * (rm + p) + Vector((0, q, 0))) for p, q in sec])
    pairs = list(zip(rings, rings[1:])) + ([(rings[-1], rings[0])] if closed else [])
    m = len(sec)
    for a, b in pairs:
        for k in range(m):
            j = (k + 1) % m
            bm.faces.new((a[k], a[j], b[j], b[k]))
    if not closed:
        bm.faces.new(rings[0])
        bm.faces.new(rings[-1])
    return K._finish_prim(bm)


# ---------------------------------------------------------------- old net (reference only)
def load_old():
    """Import Net_Mesh.fbx; returns (armature object at world identity, old mesh object baked to world metres)."""
    before = set(bpy.data.objects)
    bpy.ops.import_scene.fbx(filepath=OLD_FBX)
    objs = [o for o in bpy.data.objects if o not in before]
    arm = next(o for o in objs if o.type == 'ARMATURE')
    old = next(o for o in objs if o.type == 'MESH')
    bpy.context.view_layer.update()
    me = bpy.data.meshes.new_from_object(old)
    me.transform(old.matrix_world)
    ref = bpy.data.objects.new('OldNet', me)
    bpy.context.scene.collection.objects.link(ref)
    mw = arm.matrix_world.copy()
    arm.parent = None
    arm.matrix_world = mw
    for o in objs:
        if o not in (arm,):
            bpy.data.objects.remove(o, do_unlink=True)
    arm.name = 'アーマチュア'
    arm.data.name = 'アーマチュア'
    return arm, ref


def old_profile(ref):
    """Bag cross-section of the old net per depth bin: centre (x, z) and radius, mesh units."""
    pts = [Vector((v.co.x * 100, -v.co.y * 100, v.co.z * 100)) for v in ref.data.vertices]
    out = []
    for d0 in range(6, 104, 6):               # from 6: shallower bins still hold the old hoop ring
        sl = [p for p in pts if d0 <= -p.y < d0 + 6 and p.z > 236]
        if len(sl) < 6:
            continue
        cx = sum(p.x for p in sl) / len(sl)
        cz = sum(p.z for p in sl) / len(sl)
        r = max(math.hypot(p.x - cx, p.z - cz) for p in sl)
        out.append((d0 + 3.0, round(cx, 2), round(cz, 2), round(r, 2)))
    return out


def centre(profile, d):
    """Bag row centre (x, z) at depth d: on the hoop axis at the rim, then following the old bag."""
    if d <= profile[0][0]:
        return 0.0, ZC
    return interp(profile, d, 1), interp(profile, d, 2)


def interp(table, d, k):
    if d <= table[0][0]:
        return table[0][k]
    for a, b in zip(table, table[1:]):
        if d <= b[0]:
            t = (d - a[0]) / (b[0] - a[0])
            return a[k] + (b[k] - a[k]) * t
    return table[-1][k]


# ---------------------------------------------------------------- parts
def bag_mesh(profile, tip):
    """Open bag surface from inside the ring to a small flat tip; rows follow the old bag's centre line and radius."""
    rows = [(-1.2, 42.6)]
    for d in (6, 14, 24, 35, 47, 58, 68, 77, 85, 92, 97):
        # leave the ring from its inner face, then follow the old bag (it bulges a little past the hoop)
        rows.append((d, R_IN - 0.4 if d < 10 else min(45.0, interp(profile, d, 3))))
    bm = bmesh.new()
    rings = []
    for d, r in rows:
        cx, cz = centre(profile, d)
        ring = []
        for i in range(BAG_SEGS):
            a = 2 * math.pi * i / BAG_SEGS
            ring.append(bm.verts.new((cx + r * math.sin(a), -d, cz - r * math.cos(a))))
        rings.append(ring)
    for a, b in zip(rings, rings[1:]):
        for i in range(BAG_SEGS):
            j = (i + 1) % BAG_SEGS
            bm.faces.new((a[i], a[j], b[j], b[i]))
    tx, tz = centre(profile, tip)
    c = bm.verts.new((tx, -tip, tz))
    for i in range(BAG_SEGS):
        bm.faces.new((rings[-1][i], rings[-1][(i + 1) % BAG_SEGS], c))
    bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=0.01)
    return bm, rows, tip


def build(col, profile, tip):
    part = K.Part('SK_NetGear')
    ring_sec = superellipse(RING_A, RING_B, 4.0, 8)
    # hoop ring (white) with blue sleeves and yellow bands
    part.add(sweep(0, 360, ring_sec, closed=True, step=360.0 / N_RING), 'White')
    sleeve = superellipse(RING_A + 0.35, RING_B + 0.35, 4.0, 8)
    for a0, a1 in ((-62, -32), (32, 62), (112, 148), (-148, -112)):
        part.add(sweep(a0, a1, sleeve, step=6.0), 'Blue')
    band = superellipse(RING_A + 0.6, RING_B + 0.6, 4.0, 8)
    for a in (-14, 90, -90):
        part.add(sweep(a - 2.2, a + 2.2, band, step=4.4), 'Yellow')
    # cyan light lines on the lower sleeves, both faces of the hoop
    for a0, a1 in ((118, 142), (-142, -118)):
        for side in (1, -1):
            sec = [(p, side * (RING_B + 0.45) + q) for p, q in superellipse(0.8, 0.3, 4.0, 6)]
            part.add(sweep(a0, a1, sec, step=6.0), 'Cyan')
    # control unit where the pole meets the hoop
    outline = [(-14.0, 249.5), (-11.0, 251.5), (11.0, 251.5), (14.0, 249.5), (14.5, 246.0), (10.0, 239.0),
               (5.2, 231.0), (4.2, 227.0), (-4.2, 227.0), (-5.2, 231.0), (-10.0, 239.0), (-14.5, 246.0)]
    bm, M = side_prism(outline, -UNIT_Y, UNIT_Y)
    part.add(bm, 'White', M=M, bevel=0.9, angle=30.0)
    for side in (1, -1):
        def ys(y0, y1):
            return (y0, y1) if side > 0 else (-y1, -y0)
        y0, y1 = ys(UNIT_Y - 0.4, UNIT_Y + 0.45)
        bm, M = side_prism(rounded_rect(12.0, 6.4, 2.0, cy=0.0, cz=244.6, n=2), y0, y1)
        part.add(bm, 'Blue', M=M)
        y0, y1 = ys(UNIT_Y + 0.2, UNIT_Y + 0.85)
        bm, M = side_prism(rounded_rect(6.4, 1.8, 0.88, cy=0.0, cz=245.0, n=2), y0, y1)
        part.add(bm, 'Cyan', M=M)
        for cx in (-1.8, 0.0, 1.8):
            y0, y1 = ys(UNIT_Y - 0.3, UNIT_Y + 0.3)
            part.add(K.box_span(cx - 0.4, cx + 0.4, y0, y1, 234.7, 237.7), 'Blue')
        for sx in (-10.6, 10.6):
            sc = K.cyl(0.8, 0.8, 8, z0=-0.4)
            part.add(sc, 'Blue', M=K.T(sx, side * (UNIT_Y + 0.05), 245.6) @ K.Rx(90))
    # collar under the unit, shaft with blue strips
    part.add(K.lathe([(2.9, 219.5), (3.1, 223.0), (3.75, 223.4), (3.75, 227.2), (3.4, 228.0)], 16), 'Yellow',
             bevel=0.25)
    part.add(K.lathe([(SHAFT_R, 148.5), (SHAFT_R, 221.0)], 12), 'White')
    for side in (1, -1):
        part.add(K.box(1.7, 0.9, 50.0, (0.0, side * (SHAFT_R - 0.1), 186.0)), 'Blue', bevel=0.3)
    # joint above the grip: yellow ring, white collar with screws, yellow band
    part.add(K.lathe([(2.6, 146.5), (3.05, 147.0), (3.05, 149.8), (2.6, 150.3)], 16), 'Yellow')
    part.add(K.lathe([(3.4, 139.0), (3.85, 139.6), (3.85, 146.0), (3.2, 147.2)], 16), 'White', bevel=0.2)
    for side in (1, -1):
        part.add(K.cyl(0.75, 0.6, 8, z0=-0.3), 'Blue', M=K.T(0, side * 3.8, 143.0) @ K.Rx(90))
    part.add(K.lathe([(3.3, 135.6), (3.95, 136.2), (3.95, 139.4), (3.4, 139.9)], 16), 'Yellow')
    # blue rubber grip with diagonal ribs, yellow band and white end cap with a blue disc
    grip = [(3.3, GRIP_Z0), (3.55, 18.0), (3.65, 50.0), (3.6, 90.0), (3.45, 120.0), (3.35, GRIP_Z1)]
    part.add(K.lathe(grip, 16), 'Blue')
    for z in range(22, 128, 13):
        for az in (0, 120, 240):
            rib = K.box(2.6, 0.55, 0.9)
            r = 3.62
            M = K.Rz(az) @ K.T(0, r, z) @ K.Ry(25)        # diagonal rib on the surface
            part.add(rib, 'Blue', M=M)
    part.add(K.lathe([(3.4, 3.2), (3.95, 3.7), (3.95, 7.6), (3.4, 8.1)], 16), 'Yellow')
    part.add(K.lathe([(2.7, 0.3), (3.35, 0.7), (3.7, 1.8), (3.7, 3.9)], 16), 'White', bevel=0.15)
    part.add(K.lathe([(2.35, 0.0), (2.35, 0.45)], 16), 'Blue')
    # bag (net): one open surface
    bm, rows, tip = bag_mesh(profile, tip)
    for f in bm.faces:
        f.material_index = K.MI['Glass']
    me = bpy.data.meshes.new('_bag')
    bm.to_mesh(me)
    bm.free()
    part.bm.from_mesh(me)
    bpy.data.meshes.remove(me)

    ob = part.finish(col)
    for i, m in enumerate(list(ob.data.materials)):
        name = SLOT_OF[m.name]
        new = bpy.data.materials.get(name) or bpy.data.materials.new(name)
        new.diffuse_color = hex_rgba(HEX[name])
        ob.data.materials[i] = new
    net_index = [m.name for m in ob.data.materials].index('Net')
    bag_uv(ob, net_index, rows, tip, profile)
    ob['prune'] = json.dumps(prune_hidden(ob, net_index))
    return part, ob, net_index, rows, tip


def bag_uv(ob, net_index, rows, tip, profile):
    """Net faces: U round the bag (seam at the top), V by arc length from the rim to the tip; normals point out."""
    arc = [0.0]
    for (d0, r0), (d1, r1) in zip(rows, rows[1:]):
        arc.append(arc[-1] + math.hypot(d1 - d0, r1 - r0))
    arc.append(arc[-1] + math.hypot(tip - rows[-1][0], rows[-1][1]))
    depths = [d for d, _ in rows] + [tip]
    total = arc[-1]

    def v_of(d):
        for k in range(len(depths) - 1):
            if d <= depths[k + 1] + 1e-6:
                t = (d - depths[k]) / max(1e-6, depths[k + 1] - depths[k])
                return (arc[k] + (arc[k + 1] - arc[k]) * max(0.0, min(1.0, t))) / total
        return 1.0
    me = ob.data
    bm = bmesh.new()
    bm.from_mesh(me)
    uv = bm.loops.layers.uv['UVMap']
    for f in bm.faces:
        if f.material_index != net_index:
            continue
        c = f.calc_center_median()
        dc = c.y * 100                              # depth = -Y_ue = +Y_blender (mesh units)
        cx, cz = centre(profile, dc)
        if f.normal.dot(c - Vector((cx / 100, c.y, cz / 100))) < 0:
            f.normal_flip()
        us, vs = [], []
        for loop in f.loops:
            p = loop.vert.co
            x, z, d = p.x * 100, p.z * 100, p.y * 100
            cx, cz = centre(profile, d)
            if d >= tip - 1e-3:
                us.append(None)
            else:
                us.append(math.atan2(x - cx, -(z - cz)) / (2 * math.pi) + 0.5)
            vs.append(v_of(d))
        known = [u for u in us if u is not None]
        if max(known) - min(known) > 0.5:
            known = [u + 1.0 if u < 0.5 else u for u in known]
            us = [None if u is None else (u + 1.0 if u < 0.5 else u) for u in us]
        mean = sum(known) / len(known)
        for loop, u, v in zip(f.loops, us, vs):
            loop[uv].uv = (mean if u is None else u, 1.0 - v)   # V = 0 at the rim in UE (FBX flips V)
    bm.to_mesh(me)
    bm.free()


def fib_dirs(n):
    out = []
    for i in range(n):
        zf = 1 - 2 * (i + 0.5) / n
        rf, ph = math.sqrt(1 - zf * zf), i * math.pi * (3 - math.sqrt(5))
        out.append(Vector((rf * math.cos(ph), rf * math.sin(ph), zf)))
    return out


def prune_hidden(ob, net_index):
    """Delete solid faces no ray can reach from outside (skin under sleeves / panels, ends buried in the unit).
    The net is see-through, so it neither blocks rays nor gets pruned."""
    me = ob.data
    bm = bmesh.new()
    bm.from_mesh(me)
    bm.normal_update()
    occ = bm.copy()
    bmesh.ops.delete(occ, geom=[f for f in occ.faces if f.material_index == net_index], context='FACES_ONLY')
    tree = BVHTree.FromBMesh(occ)
    dirs = fib_dirs(96)
    gone = []
    for f in bm.faces:
        if f.material_index == net_index:
            continue
        n, c = f.normal, f.calc_center_median()
        vs = [v.co for v in f.verts]
        samples = [c] + [c.lerp((a + b) / 2, k) for i, a in enumerate(vs) for b in vs[i:] for k in (0.5, 0.95)]
        seen = False
        for p in samples:
            p = p + n * 1e-5
            if any(tree.ray_cast(p + d * 2e-5, d, 10.0)[0] is None for d in dirs if d.dot(n) > 0.02):
                seen = True
                break
        if not seen:
            gone.append(f)
    tris = sum(len(f.verts) - 2 for f in gone)
    bmesh.ops.delete(bm, geom=gone, context='FACES_ONLY')
    bmesh.ops.delete(bm, geom=[v for v in bm.verts if not v.link_faces], context='VERTS')
    bm.to_mesh(me)
    bm.free()
    occ.free()
    me.update()
    return {'pruned_faces': len(gone), 'pruned_tris': tris}


def checks(ob, net_index):
    me = ob.data
    bm = bmesh.new()
    bm.from_mesh(me)
    bm.normal_update()
    slot = {i: m.name for i, m in enumerate(me.materials)}
    res = {'loose_verts': sum(1 for v in bm.verts if not v.link_faces),
           'degenerate_faces': sum(1 for f in bm.faces if f.calc_area() < 1e-9)}
    res['tris_per_slot'] = {n: sum(len(f.verts) - 2 for f in bm.faces if slot[f.material_index] == n)
                            for n in slot.values()}
    keys = {}
    for f in bm.faces:
        k = tuple(sorted(tuple(round(c * 1000) for c in v.co) for v in f.verts))
        keys[k] = keys.get(k, 0) + 1
    res['duplicate_faces'] = sum(c - 1 for c in keys.values() if c > 1)
    solid = bm.copy()
    bmesh.ops.delete(solid, geom=[f for f in solid.faces if f.material_index == net_index], context='FACES_ONLY')
    tree = BVHTree.FromBMesh(solid)
    dirs = fib_dirs(64)

    def escapes(c, n):
        return any(tree.ray_cast(c + d * 2e-5, d, 10.0)[0] is None for d in dirs if d.dot(n) > 0.05)
    flipped = 0
    for f in solid.faces:
        c, n = f.calc_center_median(), f.normal
        if not escapes(c + n * 1e-5, n) and escapes(c - n * 1e-5, -n):
            flipped += 1
    res['suspect_flipped_faces'] = flipped
    uv = bm.loops.layers.uv['UVMap']
    nuv = [l[uv].uv for f in bm.faces if f.material_index == net_index for l in f.loops]
    res['net_uv_range'] = [[round(min(u.x for u in nuv), 3), round(min(u.y for u in nuv), 3)],
                           [round(max(u.x for u in nuv), 3), round(max(u.y for u in nuv), 3)]]
    solid.free()
    bm.free()
    return res


# ---------------------------------------------------------------- skin + export
def skin(ob, arm, net_index):
    """Pole -> Bone, hoop / unit -> Bone_001, bag -> Bone_001..Bone_009 by depth (linear between bone heads)."""
    me = ob.data
    groups = {b.name: ob.vertex_groups.new(name=b.name) for b in arm.data.bones if b.name != arm.name}
    net_verts = {v for p in me.polygons if p.material_index == net_index for v in p.vertices}
    chain = [('Bone_001', 0.0)] + CHAIN
    for v in me.vertices:
        z, d = v.co.z * 100, v.co.y * 100       # depth = -Y_ue = +Y_blender
        if v.index not in net_verts:
            groups['Bone' if z < 220.0 else 'Bone_001'].add([v.index], 1.0, 'REPLACE')
            continue
        if d >= chain[-1][1]:
            groups[chain[-1][0]].add([v.index], 1.0, 'REPLACE')
            continue
        for (na, da), (nb, db) in zip(chain, chain[1:]):
            if d <= db:
                t = max(0.0, (d - da) / (db - da))
                groups[na].add([v.index], 1.0 - t, 'REPLACE')
                if t > 0:
                    groups[nb].add([v.index], t, 'REPLACE')
                break
    ob.parent = arm
    ob.matrix_parent_inverse = arm.matrix_world.inverted()
    mod = ob.modifiers.new('Armature', 'ARMATURE')
    mod.object = arm
    return {g: sum(1 for v in me.vertices for x in v.groups if x.group == ob.vertex_groups[g].index and x.weight > 0.01)
            for g in groups}


def export_fbx(arm, ob, path):
    bpy.ops.object.select_all(action='DESELECT')
    arm.select_set(True)
    ob.select_set(True)
    bpy.context.view_layer.objects.active = arm
    bpy.ops.export_scene.fbx(filepath=path, use_selection=True, object_types={'ARMATURE', 'MESH'},
                             mesh_smooth_type='FACE', add_leaf_bones=False, bake_anim=False, path_mode='STRIP',
                             use_mesh_modifiers=False, use_armature_deform_only=False)


# ---------------------------------------------------------------- preview materials (not exported)
def net_image(w=1536, h=768, line=0.055, knot=0.11):
    """Preview stand-in for the UE masked net (same diamond formula as M_NetGearMesh, without the pixel-width floor)."""
    u = (np.arange(w) + 0.5) / w
    v = (np.arange(h) + 0.5) / h
    U, Vv = np.meshgrid(u, 1.0 - v)
    gu, gv = U * NET_CELLS_U, Vv * NET_CELLS_V
    a, b = gu + gv, gu - gv
    da, db = np.abs(np.mod(a + 0.5, 1.0) - 0.5), np.abs(np.mod(b + 0.5, 1.0) - 0.5)
    m = (da < line) | (db < line) | ((da < knot) & (db < knot))
    img = bpy.data.images.new('NetMaskPreview', w, h, alpha=True)
    rgba = np.ones((h, w, 4), dtype=np.float32)
    rgba[..., 3] = m.astype(np.float32)
    img.pixels.foreach_set(rgba.ravel())
    img.pack()
    return img


def principled(mat, hexcol, emit=0.0, rough=0.5, emit_hex=None):
    mat.use_nodes = True
    nt = mat.node_tree
    bsdf = nt.nodes.get('Principled BSDF')
    bsdf.inputs['Base Color'].default_value = hex_rgba(hexcol)
    bsdf.inputs['Roughness'].default_value = rough
    if emit > 0:
        bsdf.inputs['Emission Color'].default_value = hex_rgba(emit_hex or hexcol)
        bsdf.inputs['Emission Strength'].default_value = emit
    return bsdf


def preview_materials(mats):
    live = {m.name: m for m in mats}
    principled(live['Body_White'], HEX['Body_White'], rough=0.45)
    principled(live['Panel_Blue'], HEX['Panel_Blue'], rough=0.55)
    principled(live['Accent_Yellow'], HEX['Accent_Yellow'], rough=0.4)
    principled(live['Glow'], '7FD8E0', emit=4.0, rough=0.3, emit_hex=HEX['Glow'])
    net = live['Net']
    bsdf = principled(net, HEX['Net'], rough=0.7)
    nt = net.node_tree
    tex = nt.nodes.new('ShaderNodeTexImage')
    tex.image = net_image()
    uvn = nt.nodes.new('ShaderNodeUVMap')
    uvn.uv_map = 'UVMap'
    nt.links.new(uvn.outputs['UV'], tex.inputs['Vector'])
    nt.links.new(tex.outputs['Alpha'], bsdf.inputs['Alpha'])
    net.use_backface_culling = False
    if hasattr(net, 'surface_render_method'):
        net.surface_render_method = 'DITHERED'
    else:
        net.blend_method = 'CLIP'


def flat_mat(name, hexcol, emit=0.0, alpha=1.0):
    m = bpy.data.materials.new(name)
    b = principled(m, hexcol, emit, 0.6, hexcol)
    if alpha < 1.0:
        b.inputs['Alpha'].default_value = alpha
        if hasattr(m, 'surface_render_method'):
            m.surface_render_method = 'BLENDED'
    m.diffuse_color = hex_rgba(hexcol)
    return m


# ---------------------------------------------------------------- render helpers
def setup_eevee(res=(1400, 1400), world_hex='E7D2C8', strength=1.0):
    sc = bpy.context.scene
    sc.render.engine = 'BLENDER_EEVEE'
    sc.render.resolution_x, sc.render.resolution_y = res
    sc.render.film_transparent = False
    sc.view_settings.view_transform = 'Standard'
    w = sc.world or bpy.data.worlds.new('World')
    sc.world = w
    w.use_nodes = True
    bg = w.node_tree.nodes.get('Background')
    bg.inputs['Color'].default_value = hex_rgba(world_hex)
    bg.inputs['Strength'].default_value = strength


def aim_b(cam, eye, tgt, ortho=None, lens=50.0, up=None):
    eye, tgt = Vector(eye), Vector(tgt)
    cam.location = eye
    if up is None:
        cam.rotation_euler = (tgt - eye).to_track_quat('-Z', 'Y').to_euler()
    else:
        f = (tgt - eye).normalized()
        r = f.cross(up).normalized()
        cam.matrix_world = Matrix.Translation(eye) @ Matrix((r, r.cross(f), -f)).transposed().to_4x4()
    if ortho:
        cam.data.type, cam.data.ortho_scale = 'ORTHO', ortho
    else:
        cam.data.type, cam.data.lens = 'PERSP', lens


def ue(x, y, z):
    """Mesh-space point (mesh units, UE axes) -> Blender metres."""
    return Vector((x * 0.01, -y * 0.01, z * 0.01))


def render(path):
    bpy.context.scene.render.filepath = path
    bpy.ops.render.render(write_still=True)


def lamp(name, kind, loc_b, energy, hexcol='FFFFFF', tgt_b=None):
    ld = bpy.data.lights.new(name, kind)
    ld.energy = energy
    ld.color = hex_rgba(hexcol)[:3]
    ob = bpy.data.objects.new(name, ld)
    bpy.context.scene.collection.objects.link(ob)
    ob.location = loc_b
    if tgt_b is not None:
        ob.rotation_euler = (Vector(tgt_b) - ob.location).to_track_quat('-Z', 'Y').to_euler()
    return ob


def in_hand(me, rig, name):
    """Object with mesh data `me` (Blender metres) on hand_r with the game's socket transform and component scale."""
    probe = json.load(open(V.EXP + 'socket_probe.json'))
    s = probe['hand_r_net_socket']
    T = V.ue_matrix(s['loc'], s['quat'], s['scale'])           # socket scale = component scale (0.63)
    ob = bpy.data.objects.new(name, me)
    bpy.context.scene.collection.objects.link(ob)
    ob.matrix_world = V.UE_TO_WORLD @ T @ V.S @ Matrix.Scale(100.0, 4)   # same chain as victory_common.attach_net
    bpy.context.view_layer.update()
    mw = ob.matrix_world.copy()
    ob.parent = rig
    ob.parent_type = 'BONE'
    ob.parent_bone = 'hand_r'
    bpy.context.view_layer.update()
    ob.matrix_world = mw
    return ob


def hand_inside(body, obj, skip_index=None):
    """Right-hand vertices inside the solid part of obj (count, deepest in cm, world)."""
    dg = bpy.context.evaluated_depsgraph_get()
    me = body.evaluated_get(dg).to_mesh()
    mw = body.matrix_world
    gi = {g.index for g in body.vertex_groups if g.name.endswith('_r') and
          any(k in g.name for k in ('hand', 'index', 'thumb'))}
    bm = bmesh.new()
    bm.from_mesh(obj.data)
    if skip_index is not None:
        bmesh.ops.delete(bm, geom=[f for f in bm.faces if f.material_index == skip_index], context='FACES_ONLY')
    bm.transform(obj.matrix_world)
    bm.normal_update()
    tree = BVHTree.FromBMesh(bm)
    inside, deepest = 0, 0.0
    for v in me.vertices:
        if sum(g.weight for g in v.groups if g.group in gi) < 0.5:
            continue
        p = mw @ v.co
        loc, nrm, _, dist = tree.find_nearest(p, 0.1)
        if loc is not None and (p - loc).dot(nrm) < 0:
            inside += 1
            deepest = max(deepest, dist * 100)
    body.evaluated_get(dg).to_mesh_clear()
    bm.free()
    return {'hand_verts_inside': inside, 'deepest_cm': round(deepest, 2)}


def grip_param(body, obj, total=241.3):
    """Where the right palm sits along the pole (mesh units from the bottom end) and its distance to the axis (cm)."""
    dg = bpy.context.evaluated_depsgraph_get()
    ev = body.evaluated_get(dg)
    me = ev.to_mesh()
    gi = body.vertex_groups['hand_r'].index
    pts = [ev.matrix_world @ v.co for v in me.vertices for g in v.groups if g.group == gi and g.weight > 0.6]
    ev.to_mesh_clear()
    palm = sum(pts, Vector()) / len(pts)
    W = obj.matrix_world
    b, t = W @ ue(0, 0, 0), W @ ue(0, 0, total)
    ax = t - b
    u = (palm - b).dot(ax) / ax.length_squared
    return round(u * total, 1), round((palm - (b + ax * u)).length * 100, 1)


# ---------------------------------------------------------------- main
def main():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    for d in ('Blend', 'FBX', 'Logs', 'Screenshots'):
        os.makedirs(os.path.join(ROOT, d), exist_ok=True)
    shots = os.path.join(ROOT, 'Screenshots')
    arm, old = load_old()
    profile = old_profile(old)
    old_tip = max(v.co.y * 100 for v in old.data.vertices)    # deepest point of the old bag (depth = +Y_blender)
    col = bpy.data.collections.new('NetGear')
    bpy.context.scene.collection.children.link(col)
    part, ob, net_index, rows, tip = build(col, profile, old_tip)

    stats = K.stats(ob)
    stats.update(part.check)
    stats.update(checks(ob, net_index))
    stats['prune'] = json.loads(ob['prune'])
    stats['old_bag_profile'] = profile
    stats['bag_rows_depth_radius'] = [[round(d, 1), round(r, 2)] for d, r in rows] + [[round(tip, 1), 0.0]]
    om = old.data
    oco = [Vector((v.co.x * 100, -v.co.y * 100, v.co.z * 100)) for v in om.vertices]
    stats['old'] = {'tris': sum(len(p.vertices) - 2 for p in om.polygons), 'verts': len(om.vertices),
                    'bounds': [[round(min(p[i] for p in oco), 1) for i in range(3)],
                               [round(max(p[i] for p in oco), 1) for i in range(3)]]}
    stats['component_scale'] = COMPONENT_SCALE
    stats['ingame_size_cm'] = [round(s * COMPONENT_SCALE, 1) for s in stats['size_ue_cm']]
    stats['ingame_size_old_cm'] = [round((stats['old']['bounds'][1][i] - stats['old']['bounds'][0][i]) * COMPONENT_SCALE, 1)
                                   for i in range(3)]
    stats['bones'] = [b.name for b in arm.data.bones]
    stats['weights'] = skin(ob, arm, net_index)
    fbx = os.path.join(ROOT, 'FBX', 'SK_NetGear.fbx')
    export_fbx(arm, ob, fbx)
    stats['fbx'] = os.path.relpath(fbx, ROOT)
    stats['colors_srgb'] = HEX

    preview_materials(ob.data.materials)
    cam = bpy.data.objects.new('Cam', bpy.data.cameras.new('Cam'))
    bpy.context.scene.collection.objects.link(cam)
    bpy.context.scene.camera = cam
    lamp('Key', 'SUN', Vector((0, 0, 5)), 3.0, 'FFF6EC', tgt_b=Vector((-1.0, 2.0, -3.0)))
    lamp('Fill', 'SUN', Vector((0, 0, 5)), 1.2, 'E6EEFF', tgt_b=Vector((2.0, -1.5, -1.0)))
    old.hide_render = True
    arm.hide_render = True

    # 1) turnaround + details (EEVEE, static emission)
    setup_eevee((1200, 1400))
    ctr = ue(0, -30, 168)
    views = {'front': (0, 1, 0), 'back': (0, -1, 0), 'left': (-1, 0, 0), 'right': (1, 0, 0),
             'diag_front': (0.55, 0.65, 0.35), 'diag_back': (-0.6, -0.6, 0.4)}
    for name, dv in views.items():
        eye = ctr + Vector(ue(*dv)).normalized() * 6.0
        aim_b(cam, eye, ctr, ortho=3.75, up=Vector((0, 0, 1)))
        render(os.path.join(shots, 'net_%s.png' % name))
    aim_b(cam, ue(0, -40, 520), ue(0, -40, 287.5), ortho=1.35, up=Vector((0, -1, 0)))
    render(os.path.join(shots, 'net_top.png'))
    setup_eevee((1400, 1000))
    for name, eye, tgt, orth in (('detail_unit', (30, 55, 262), (0, 0, 240), 0.62),
                                 ('detail_joint', (25, 50, 150), (0, 0, 142), 0.42),
                                 ('detail_grip_end', (30, 50, 22), (0, 0, 14), 0.42),
                                 ('detail_hoop_lower', (35, 70, 270), (0, -5, 262), 1.1)):
        aim_b(cam, ue(*eye), ue(*tgt), ortho=orth, up=Vector((0, 0, 1)))
        render(os.path.join(shots, 'net_%s.png' % name))
    aim_b(cam, ue(170, 210, 260), ue(0, -25, 200), lens=50.0, up=Vector((0, 0, 1)))
    render(os.path.join(shots, 'net_beauty.png'))

    # 2) old vs new in the same space (old in red, new solid) and side by side
    old.hide_render = False
    old.data.materials.clear()
    old.data.materials.append(flat_mat('OldNetRed', 'E0402A', emit=1.5))
    setup_eevee((1200, 1400), world_hex='F2EEE8')
    for name, dv in (('compare_overlay_front', (0, 1, 0)), ('compare_overlay_side', (1, 0, 0))):
        eye = ctr + Vector(ue(*dv)).normalized() * 6.0
        aim_b(cam, eye, ctr, ortho=3.75, up=Vector((0, 0, 1)))
        render(os.path.join(shots, 'net_%s.png' % name))
    old.location.x = 1.25                       # seen from the bag side: old (red) on the left, new on the right
    sbs = ue(62.5, -30, 168)
    setup_eevee((1600, 1400), world_hex='F2EEE8')
    aim_b(cam, sbs + Vector((0.0, 6.0, 0.0)), sbs, ortho=4.2, up=Vector((0, 0, 1)))
    render(os.path.join(shots, 'net_compare_side_by_side.png'))
    old.location.x = 0.0
    old.hide_render = True

    # 3) player: hand fit with the game socket, idle and mid swing, old vs new hand penetration
    ob.hide_render = True
    rig, body, idle = V.load_rig()
    swing = V.load_action(V.EXP + 'A_Player_NetSwing.fbx', 'A_Player_NetSwing')
    static_me = bpy.data.meshes.new_from_object(ob)
    new_h = in_hand(static_me, rig, 'NetGearInHand')
    old_h = in_hand(old.data, rig, 'OldNetInHand')
    old_h.hide_render = True
    fit = {}
    for act, frames in ((idle, (10,)), (swing, (1, 13, 25, 37, 43))):
        V.assign_action(rig, act)
        for fr in frames:
            bpy.context.scene.frame_set(fr)
            bpy.context.view_layer.update()
            fit['%s_%d' % (act.name, fr)] = {'grip_param_new': grip_param(body, new_h),
                                             'grip_param_old': grip_param(body, old_h),
                                             'new': hand_inside(body, new_h, net_index),
                                             'old': hand_inside(body, old_h)}
    stats['hand_fit'] = fit
    floor = bpy.data.meshes.new('Floor')
    fbm = bmesh.new()
    bmesh.ops.create_grid(fbm, x_segments=1, y_segments=1, size=8.0)
    fbm.to_mesh(floor)
    fbm.free()
    fl = bpy.data.objects.new('Floor', floor)
    floor.materials.append(flat_mat('FloorMat', 'C9CFD6'))
    bpy.context.scene.collection.objects.link(fl)
    V.assign_action(rig, idle)
    bpy.context.scene.frame_set(10)
    bpy.context.view_layer.update()
    zs = [(body.matrix_world @ v.co).z for v in body.data.vertices]
    fl.location = (0, 0, min(zs))
    hand = (rig.matrix_world @ rig.pose.bones['hand_r'].matrix).translation
    setup_eevee((1400, 1000), world_hex='BFD6EA')
    aim_b(cam, hand + Vector((0.9, -0.55, 0.25)), hand, lens=45.0, up=Vector((0, 0, 1)))
    render(os.path.join(shots, 'net_handfit_close.png'))
    aim_b(cam, hand + Vector((-0.2, -0.95, 0.1)), hand, lens=45.0, up=Vector((0, 0, 1)))
    render(os.path.join(shots, 'net_handfit_close_front.png'))
    aim_b(cam, Vector((4.2, 0.6, 1.1)), Vector((0.0, 0.2, 1.05)), lens=40.0, up=Vector((0, 0, 1)))
    render(os.path.join(shots, 'net_handfit_idle.png'))
    old_h.hide_render = False
    new_h.hide_render = True
    render(os.path.join(shots, 'net_handfit_idle_old.png'))
    old_h.hide_render = True
    new_h.hide_render = False
    V.assign_action(rig, swing)
    bpy.context.scene.frame_set(25)
    aim_b(cam, Vector((4.2, 0.6, 1.1)), Vector((0.0, 0.2, 1.05)), lens=40.0, up=Vector((0, 0, 1)))
    render(os.path.join(shots, 'net_handfit_swing.png'))
    # TPS distance: boom about 3.5 m behind the player (player faces Blender -Y)
    V.assign_action(rig, idle)
    bpy.context.scene.frame_set(10)
    aim_b(cam, Vector((-0.4, 3.5, 1.65)), Vector((-0.1, -0.4, 1.0)), lens=35.0, up=Vector((0, 0, 1)))
    render(os.path.join(shots, 'net_gameview_back.png'))
    aim_b(cam, Vector((-3.1, 1.6, 1.65)), Vector((-0.1, -0.2, 1.0)), lens=35.0, up=Vector((0, 0, 1)))
    render(os.path.join(shots, 'net_gameview_turn.png'))

    with open(os.path.join(ROOT, 'Logs', 'build_net_gear.json'), 'w') as f:
        json.dump(stats, f, indent=1)
    ob.hide_render = False
    bpy.ops.wm.save_as_mainfile(filepath=os.path.join(ROOT, 'Blend', 'NetGear.blend'))
    print('[NetGear] COMPLETE', json.dumps({k: stats[k] for k in ('tris', 'size_ue_cm', 'tris_per_slot')}))


main()
