"""Boar Radar hand-held model (Blender 5.x, bmesh only; reuses SourceArt/HubGate/Scripts/gate_kit.py).

A small research scanner held in one hand: cream-white head that runs from a sloped back (waveform monitor and two
buttons facing the player / TPS camera) to a round front sensor (yellow ring, dark teal dish, cyan glowing dome),
blue top plate and side panels with a cyan light line on each side, blue rubber pistol-style grip with gentle finger
grooves and back ridges, yellow band and white cap at the bottom of the grip.

One Static Mesh, 5 material slots: Body_White / Panel_Blue / Accent_Yellow / Glow / Screen.
- Screen = dark glass (monitor glass + sensor dish). The monitor display face has its own 0..1 UV (channel 0); all
  other Screen faces get UV (-1, -1) so a material can draw the waveform only inside the display.
- Glow   = sensor dome + side light lines (one emissive slot).

Geometry is authored in UE space (cm): +X = forward (sensor), +Y = right, +Z = up. The origin is the grip hold point
(middle of the hand on the grip axis). gate_kit.Part converts to Blender once, so the default FBX export lands in UE
with the same numbers.

Outputs (relative to SourceArt/Radar):
  Blend/BoarRadar.blend, FBX/SM_BoarRadar.fbx, Logs/build_boar_radar.json, Screenshots/*.png
Run (in the project root):
  "C:/Program Files/Blender Foundation/Blender 5.2/blender.exe" -b --factory-startup --python SourceArt/Radar/Scripts/build_boar_radar.py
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

# ---------------------------------------------------------------- dimensions (UE cm, design space; pivot applied last)
N_HEAD = 24                       # vertices per head cross-section
XB, XF = -14.5, 16.0              # back (bottom edge of the slope) and front (sensor housing) of the head
ZB, ZT, ZC = 0.0, 15.0, 7.5       # head bottom / top / centre
HEAD_A, HEAD_B, HEAD_M = 6.5, 7.5, 5.0    # half width, half height, squareness of the rear cross-section
FRONT_R = 7.6                     # round sensor housing radius
SLOPE_DEG = 40.0                  # monitor normal elevation above the horizontal (faces back and up)
TAN_S = math.tan(math.radians(SLOPE_DEG))
SLOPE_N = Vector((-math.cos(math.radians(SLOPE_DEG)), 0.0, math.sin(math.radians(SLOPE_DEG))))
SLOPE_U = Vector((math.sin(math.radians(SLOPE_DEG)), 0.0, math.cos(math.radians(SLOPE_DEG))))
SLOPE_O = Vector((XB, 0.0, ZB))   # slope plane origin (bottom edge), u runs up the slope
BEVEL_HEAD = 0.6

BEZEL_U0, BEZEL_U1, BEZEL_W, BEZEL_R = 8.2, 17.4, 11.0, 2.0
BEZEL_OUT, BEZEL_IN = 0.7, 0.8    # bezel stands BEZEL_OUT proud of the slope
GLASS_BORDER, GLASS_DEPTH, DISPLAY_BORDER = 0.7, 0.35, 0.6
BUTTON_U, BUTTON_V, BUTTON_W, BUTTON_H = 4.6, 2.5, 3.4, 1.6

GRIP_TOP = Vector((-7.0, 0.0, 1.0))      # grip axis point at the head bottom
RAKE_DEG = 14.0                          # grip leans back toward the bottom
_r = math.radians(RAKE_DEG)
GRIP_D = Vector((-math.sin(_r), 0.0, -math.cos(_r)))   # down the grip axis
GRIP_F = Vector((math.cos(_r), 0.0, -math.sin(_r)))    # grip front (perpendicular, toward the fingers)
GRIP_Y = Vector((0.0, 1.0, 0.0))
GRIP_LEN = 19.5                          # blue rubber part
GRIP_A, GRIP_B, GRIP_M = 4.0, 3.4, 2.6   # half depth / half width / squareness at the top
HOLD_S = 10.5                            # pivot = hand centre on the grip axis
PIVOT = GRIP_TOP + GRIP_D * HOLD_S

SENSOR_C = Vector((0.0, 0.0, ZC))

# colours (sRGB). Slot name -> colour; these are the values the UE material instances use too.
HEX = {'Body_White': 'ECE8DF', 'Panel_Blue': '3E5F94', 'Accent_Yellow': 'F2B51D', 'Glow': '33E6F2',
       'Screen': '0D2A33'}
SLOT_OF = {'White': 'Body_White', 'Blue': 'Panel_Blue', 'Yellow': 'Accent_Yellow', 'Cyan': 'Glow', 'Glass': 'Screen'}


def srgb_to_linear(c):
    return c / 12.92 if c <= 0.04045 else ((c + 0.055) / 1.055) ** 2.4


def hex_rgba(h):
    return tuple(srgb_to_linear(int(h[i:i + 2], 16) / 255.0) for i in (0, 2, 4)) + (1.0,)


def lerp(a, b, t):
    return a + (b - a) * t


def smoothstep(t):
    t = max(0.0, min(1.0, t))
    return t * t * (3 - 2 * t)


# ---------------------------------------------------------------- geometry helpers (local cm)
def superellipse(a, b, m, n, offset=0.5):
    """Closed outline (p, q) with half sizes a, b; m = 2 is an ellipse, larger m is a rounder-cornered box."""
    pts = []
    for i in range(n):
        th = 2 * math.pi * (i + offset) / n
        c, s = math.cos(th), math.sin(th)
        pts.append((a * math.copysign(abs(c) ** (2.0 / m), c), b * math.copysign(abs(s) ** (2.0 / m), s)))
    return pts


def loft(rings, cap0=True, cap1=True):
    bm = bmesh.new()
    vs = [[bm.verts.new(p) for p in r] for r in rings]
    n = len(rings[0])
    for a, b in zip(vs, vs[1:]):
        for i in range(n):
            j = (i + 1) % n
            bm.faces.new((a[i], a[j], b[j], b[i]))
    if cap0:
        bm.faces.new(vs[0])
    if cap1:
        bm.faces.new(list(reversed(vs[-1])))
    return K._finish_prim(bm)


def ring_lathe(loop, segs):
    """Closed (r, z) loop revolved round local Z with no caps (a ring / washer with a profile)."""
    bm = bmesh.new()
    rings = [[bm.verts.new((r * math.cos(2 * math.pi * i / segs), r * math.sin(2 * math.pi * i / segs), z))
              for i in range(segs)] for r, z in loop]
    for k in range(len(loop)):
        a, b = rings[k], rings[(k + 1) % len(loop)]
        for i in range(segs):
            j = (i + 1) % segs
            bm.faces.new((a[i], a[j], b[j], b[i]))
    return K._finish_prim(bm)


def rounded_rect(w, h, r, cy=0.0, cz=0.0, n=3):
    pts = []
    for qy, qz, a0 in ((w / 2 - r, h / 2 - r, 0), (-w / 2 + r, h / 2 - r, 90), (-w / 2 + r, -h / 2 + r, 180),
                       (w / 2 - r, -h / 2 + r, 270)):
        for k in range(n + 1):
            a = math.radians(a0 + 90.0 * k / n)
            pts.append((cy + qy + r * math.cos(a), cz + qz + r * math.sin(a)))
    return pts


def side_prism(outline_xz, y0, y1):
    """Outline in the XZ plane extruded along Y from y0 to y1 (returns bmesh + matrix for Part.add)."""
    bm = K.prism([(-x, z) for x, z in outline_xz], y0, y1)
    return bm, K.Rz(90)


def top_prism(outline_xy, z0, z1):
    """Outline in the XY plane extruded along Z from z0 to z1."""
    bm = K.prism([(y, -x) for x, y in outline_xy], z0, z1)
    return bm, K.Ry(-90)


def slope_point(u, v=0.0, w=0.0):
    """Point on the sloped back: u up the slope, v = Y, w along the outward normal."""
    return SLOPE_O + SLOPE_U * u + Vector((0, v, 0)) + SLOPE_N * w


def slope_matrix(u, v=0.0):
    """Local frame for prisms built with K.prism (front = -X): -X -> slope normal, Z -> up the slope."""
    return K.T(*slope_point(u, v)) @ K.Ry(SLOPE_DEG)


# ---------------------------------------------------------------- parts
def head_rings():
    rings = []
    for t in (0.0, 0.12, 0.3, 0.5, 0.68, 0.78, 0.86, 0.92, 0.96, 0.99, 1.0):
        u = smoothstep((t - 0.68) / 0.32)
        a, b, m = lerp(HEAD_A, FRONT_R, u), lerp(HEAD_B, FRONT_R, u), lerp(HEAD_M, 2.0, u)
        ring = []
        for y, dz in superellipse(a, b, m, N_HEAD):
            z = ZC + dz
            xb = XB + (z - ZB) * TAN_S
            ring.append(Vector((lerp(xb, XF, t), y, z)))
        rings.append(ring)
    return rings


def grip_rings():
    front_mod = {2.75: -0.35, 5.5: 0.4, 8.25: -0.35, 11.0: 0.4, 13.75: -0.35, 16.5: 0.35}
    rings = []
    for s in (-2.5, 0.0, 2.75, 5.5, 8.25, 11.0, 13.75, 16.5, GRIP_LEN):
        k = max(0.0, s) / GRIP_LEN
        a, b = GRIP_A + 0.3 * k, GRIP_B + 0.2 * k
        ring = []
        for d, w in superellipse(a, b, GRIP_M, 18, offset=0.0):
            if d > 0:
                d += front_mod.get(s, 0.0) * (d / a) ** 2
            ring.append(GRIP_TOP + GRIP_D * s + GRIP_F * d + GRIP_Y * w)
        rings.append(ring)
    return rings


def grip_section(s, grow, segs=18):
    k = max(0.0, s) / GRIP_LEN
    a, b = GRIP_A + 0.3 * min(k, 1.0) + grow, GRIP_B + 0.2 * min(k, 1.0) + grow
    return [GRIP_TOP + GRIP_D * s + GRIP_F * d + GRIP_Y * w for d, w in superellipse(a, b, GRIP_M, segs, offset=0.0)]


def bezel():
    h = BEZEL_U1 - BEZEL_U0
    bm = K.prism(list(reversed(rounded_rect(BEZEL_W, h, BEZEL_R))), -BEZEL_OUT, BEZEL_IN)
    bm.faces.layers.int.new('radar_display')   # add the layer first: adding layers invalidates face references
    for f in bm.faces:
        f.material_index = K.MI['Blue']
    K.bevel_sharp(bm, 0.3)
    glass = K.inset_face(bm, (-1, 0, 0), 'Glass', GLASS_BORDER, GLASS_DEPTH)
    bmesh.ops.inset_region(bm, faces=[glass], thickness=DISPLAY_BORDER, depth=0.0, use_even_offset=True)
    glass[bm.faces.layers.int['radar_display']] = 1          # the inner face left after the inset = the display area
    return bm, slope_matrix((BEZEL_U0 + BEZEL_U1) / 2)


def build_radar(col):
    part = K.Part('SM_BoarRadar')
    # head shell
    part.add(loft(head_rings()), 'White', bevel=BEVEL_HEAD, angle=45.0)
    # monitor bezel + glass + display (sloped back)
    bm, M = bezel()
    part.add(bm, None, M=M, keep_mats=True)
    # buttons under the monitor
    for v, mat in ((-BUTTON_V, 'Yellow'), (BUTTON_V, 'Blue')):
        bm = K.prism(list(reversed(rounded_rect(BUTTON_W, BUTTON_H, 0.7, cy=v))), -0.6, 0.6)
        part.add(bm, mat, M=slope_matrix(BUTTON_U), bevel=0.25)
    # top plate
    bm, M = top_prism(rounded_rect(10.5, 9.2, 1.6, cy=3.25, n=3), ZT - 0.7, ZT + 0.55)
    part.add(bm, 'Blue', M=M, bevel=0.3)
    # side panels, light lines, vents, screws (mirrored)
    for side in (1, -1):
        y_skin = HEAD_A
        panel = rounded_rect(14.0, 7.4, 2.4, cy=0.5, cz=5.7)
        strip = rounded_rect(9.0, 1.4, 0.68, cy=1.0, cz=5.7)
        for outline, mat, y0, y1, bev in ((panel, 'Blue', y_skin - 0.8, y_skin + 0.55, 0.3),
                                          (strip, 'Cyan', y_skin + 0.3, y_skin + 0.9, 0.15)):
            if side < 0:
                y0, y1 = -y1, -y0
            bm, M = side_prism(outline, y0, y1)
            part.add(bm, mat, M=M, bevel=bev)
        for cx in (-10.3, -9.3, -8.3):
            slat = [(cx - 0.55, 2.3), (cx, 2.3), (cx + 0.6, 4.1), (cx + 0.05, 4.1)]
            y0, y1 = (y_skin - 0.3, y_skin + 0.22)
            if side < 0:
                y0, y1 = -y1, -y0
            bm, M = side_prism(list(reversed(slat)), y0, y1)
            part.add(bm, 'Blue', M=M)
        sc = K.cyl(0.6, 0.8, 8, z0=-0.4)
        part.add(sc, 'Blue', M=K.T(-7.6, side * (y_skin + 0.05), 6.6) @ K.Rx(90), bevel=0.12)
    # front sensor: yellow ring, dark teal dish, cyan dome
    sensor_M = K.T(*SENSOR_C) @ K.Ry(90)
    ring = [(6.3, XF - 0.8), (8.3, XF - 0.8), (8.6, XF - 0.1), (8.6, XF + 1.7), (8.2, XF + 2.3), (6.6, XF + 2.3),
            (6.3, XF + 1.9)]
    part.add(ring_lathe(list(reversed(ring)), 28), 'Yellow', M=sensor_M)
    part.add(K.lathe([(6.5, XF - 0.4), (6.5, XF + 0.9), (5.6, XF + 1.3)], 24), 'Glass', M=sensor_M)
    dome = [(4.5, XF + 0.8), (4.5, XF + 1.5), (4.25, XF + 2.6), (3.5, XF + 3.5), (2.3, XF + 4.15), (0.7, XF + 4.45)]
    part.add(K.lathe(dome, 24), 'Cyan', M=sensor_M)
    # grip: blue rubber (open top hidden inside the head), back ridges, yellow band, white cap
    part.add(loft(grip_rings(), cap0=False), 'Blue')
    for s in (6.0, 9.5, 13.0):
        k = s / GRIP_LEN
        a = GRIP_A + 0.3 * k
        c = GRIP_TOP + GRIP_D * s - GRIP_F * (a + 0.1)
        part.add(K.box(1.0, 3.8, 0.7), 'Blue', M=K.T(*c) @ K.Ry(RAKE_DEG), bevel=0.2)
    band = [grip_section(GRIP_LEN - 0.3, 0.0), grip_section(GRIP_LEN + 0.05, 0.4), grip_section(GRIP_LEN + 1.6, 0.4),
            grip_section(GRIP_LEN + 1.95, 0.05)]
    part.add(loft(band), 'Yellow')
    cap = [grip_section(GRIP_LEN + 1.8, 0.2), grip_section(GRIP_LEN + 3.0, 0.15), grip_section(GRIP_LEN + 3.8, -0.7)]
    part.add(loft(cap), 'White', bevel=0.2, angle=50.0)

    ob = part.finish(col)
    # move the pivot to the hold point
    ob.data.transform(K.C_UE2B @ K.T(*(-PIVOT)) @ K.C_B2UE)
    for i, m in enumerate(list(ob.data.materials)):
        name = SLOT_OF[m.name]
        new = bpy.data.materials.get(name) or bpy.data.materials.new(name)
        new.diffuse_color = hex_rgba(HEX[name])
        ob.data.materials[i] = new
    screen_uv(ob)
    ob['prune'] = json.dumps(prune_hidden(ob))
    return part, ob


def screen_uv(ob):
    """Display face -> 0..1 UV (U = left->right seen from behind, V = top->bottom); glass border lands outside 0..1;
    every other Screen face (glass recess walls, sensor dish) -> (-1, -1)."""
    me = ob.data
    slot = [m.name for m in me.materials].index('Screen')
    assert 'radar_display' in me.attributes, 'display tag lost'
    uvl = me.uv_layers['UVMap'].data
    origin = SLOPE_O - PIVOT
    tag = me.attributes['radar_display'].data
    def ue(v):
        return Vector((v.x * 100, -v.y * 100, v.z * 100))
    disp = [p for p in me.polygons if tag[p.index].value == 1]
    us = [(ue(me.vertices[i].co) - origin).dot(SLOPE_U) for p in disp for i in p.vertices]
    ys = [ue(me.vertices[i].co).y for p in disp for i in p.vertices]
    h, w = max(us) - min(us), max(ys) - min(ys)
    uc = (max(us) + min(us)) / 2
    out = {'display_faces': 0, 'display_uv_min': [9, 9], 'display_uv_max': [-9, -9]}
    for p in me.polygons:
        if p.material_index != slot:
            continue
        n_ue = Vector((p.normal.x, -p.normal.y, p.normal.z))
        flat = n_ue.dot(SLOPE_N) > 0.99
        on_display = tag[p.index].value == 1
        if on_display:
            out['display_faces'] += 1
        for li in p.loop_indices:
            if flat:
                v = me.vertices[me.loops[li].vertex_index].co
                q = ue(v)
                tu = (q.y - min(ys)) / w
                tv = 1.0 - ((q - origin).dot(SLOPE_U) - (uc - h / 2)) / h
                uvl[li].uv = (tu, tv)
                if on_display:
                    out['display_uv_min'] = [min(out['display_uv_min'][0], tu), min(out['display_uv_min'][1], tv)]
                    out['display_uv_max'] = [max(out['display_uv_max'][0], tu), max(out['display_uv_max'][1], tv)]
            else:
                uvl[li].uv = (-1.0, -1.0)
    out['display_size_cm'] = [round(w, 2), round(h, 2)]
    ob['screen_uv'] = json.dumps(out)
    return out


# ---------------------------------------------------------------- checks / export
def fib_dirs(n):
    out = []
    for i in range(n):
        zf = 1 - 2 * (i + 0.5) / n
        rf, ph = math.sqrt(1 - zf * zf), i * math.pi * (3 - math.sqrt(5))
        out.append(Vector((rf * math.cos(ph), rf * math.sin(ph), zf)))
    return out


def prune_hidden(ob):
    """Delete faces that no ray can reach from outside: the parts are merged without booleans, so the skin under the
    panels / bezel / sensor and the embedded backs of those parts are enclosed. A face is kept when a ray from its
    centre or from points toward its corners / edge middles escapes over its front hemisphere (128 directions)."""
    me = ob.data
    bm = bmesh.new()
    bm.from_mesh(me)
    bm.normal_update()
    tree = BVHTree.FromBMesh(bm)
    dirs = fib_dirs(128)
    gone = []
    for f in bm.faces:
        n, c = f.normal, f.calc_center_median()
        vs = [v.co for v in f.verts]
        samples = [c] + [c.lerp((a + b) / 2, k) for i, a in enumerate(vs) for b in vs[i:] for k in (0.5, 0.95)]
        seen = False
        for p in samples:
            p = p + n * 1e-4
            if any(tree.ray_cast(p + d * 2e-4, d, 10.0)[0] is None for d in dirs if d.dot(n) > 0.02):
                seen = True
                break
        if not seen:
            gone.append(f)
    tris = sum(len(f.verts) - 2 for f in gone)
    bmesh.ops.delete(bm, geom=gone, context='FACES_ONLY')
    loose = [v for v in bm.verts if not v.link_faces]
    bmesh.ops.delete(bm, geom=loose, context='VERTS')
    bm.to_mesh(me)
    bm.free()
    me.update()
    return {'pruned_faces': len(gone), 'pruned_tris': tris}


def checks(ob):
    me = ob.data
    bm = bmesh.new()
    bm.from_mesh(me)
    bm.faces.ensure_lookup_table()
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
    # Visibility by rays from each face centre over its front hemisphere (64 Fibonacci directions):
    # no ray escapes = the face cannot be seen from outside (hidden). Front side hidden but back side open = flipped.
    tree = BVHTree.FromBMesh(bm)
    dirs = []
    for i in range(64):
        zf = 1 - 2 * (i + 0.5) / 64
        rf, ph = math.sqrt(1 - zf * zf), i * math.pi * (3 - math.sqrt(5))
        dirs.append(Vector((rf * math.cos(ph), rf * math.sin(ph), zf)))

    def escapes(c, n):
        return any(tree.ray_cast(c + d * 2e-4, d, 10.0)[0] is None for d in dirs if d.dot(n) > 0.05)
    flipped, hidden, hidden_area, area = 0, 0, 0.0, 0.0
    hidden_by_slot = {}
    for f in bm.faces:
        c, n = f.calc_center_median(), f.normal
        a = f.calc_area()
        area += a
        if escapes(c + n * 1e-4, n):
            continue
        if escapes(c - n * 1e-4, -n):
            flipped += 1
        else:
            hidden += 1
            hidden_area += a
            sn = slot[f.material_index]
            hidden_by_slot[sn] = hidden_by_slot.get(sn, 0) + len(f.verts) - 2
    res['suspect_flipped_faces'] = flipped
    res['centre_covered_faces'] = hidden   # centre sample only; partly covered faces count too
    res['centre_covered_tris_by_slot'] = hidden_by_slot
    res['centre_covered_area_ratio'] = round(hidden_area / area, 4)
    res['uv_layers'] = [l.name for l in me.uv_layers]
    bm.free()
    return res


def export_fbx(ob, path):
    bpy.ops.object.select_all(action='DESELECT')
    ob.select_set(True)
    bpy.context.view_layer.objects.active = ob
    bpy.ops.export_scene.fbx(filepath=path, use_selection=True, object_types={'MESH'}, mesh_smooth_type='FACE',
                             add_leaf_bones=False, bake_anim=False, path_mode='STRIP', use_mesh_modifiers=False)


# ---------------------------------------------------------------- preview materials
def wave_image(name='RadarWavePreview', w=512, h=320, signal=0.6):
    """Preview-only stand-in for the UE material's waveform (same formula); not exported."""
    u = (np.arange(w) + 0.5) / w
    v = (np.arange(h) + 0.5) / h
    U, Vv = np.meshgrid(u, v)
    amp = 0.05 + (0.30 - 0.05) * signal
    env = np.sin(U * math.pi)
    wave = 0.5 + amp * env * (0.7 * np.sin(U * 2 * math.pi * 2.5) + 0.3 * np.sin(U * 2 * math.pi * 6.0))
    line = np.clip(1.0 - np.abs(Vv - wave) / 0.06, 0, 1) ** 2
    grid = np.maximum((np.mod(U * 6, 1.0) < 0.04), (np.mod(Vv * 4, 1.0) < 0.05)) * 0.12
    val = np.clip(line + grid + 0.04, 0, 1) * (0.35 + 0.65 * signal)
    img = bpy.data.images.new(name, w, h, alpha=False)
    rgba = np.zeros((h, w, 4), dtype=np.float32)
    col = hex_rgba(HEX['Glow'])
    for k in range(3):
        rgba[..., k] = val * col[k]
    rgba[..., 3] = 1.0
    img.pixels.foreach_set(rgba.ravel())    # row r samples V = r / h in both Blender and UE terms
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


def preview_materials(ob):
    live = {m.name: m for m in ob.data.materials}
    principled(live['Body_White'], HEX['Body_White'], rough=0.45)
    principled(live['Panel_Blue'], HEX['Panel_Blue'], rough=0.55)
    principled(live['Accent_Yellow'], HEX['Accent_Yellow'], rough=0.4)
    principled(live['Glow'], '7FD8E0', emit=4.0, rough=0.3, emit_hex=HEX['Glow'])
    bsdf = principled(live['Screen'], HEX['Screen'], rough=0.12)
    nt = live['Screen'].node_tree
    tex = nt.nodes.new('ShaderNodeTexImage')
    tex.image = wave_image()
    tex.extension = 'CLIP'
    uvn = nt.nodes.new('ShaderNodeUVMap')
    uvn.uv_map = 'UVMap'
    nt.links.new(uvn.outputs['UV'], tex.inputs['Vector'])
    nt.links.new(tex.outputs['Color'], bsdf.inputs['Emission Color'])
    bsdf.inputs['Emission Strength'].default_value = 5.0


def new_mat(name, hexcol, emit=0.0, rough=0.6):
    m = bpy.data.materials.new(name)
    principled(m, hexcol, emit, rough)
    m.diffuse_color = hex_rgba(hexcol)
    return m


# ---------------------------------------------------------------- render setup
def setup_workbench(res=(1100, 1100)):
    sc = bpy.context.scene
    sc.render.engine = 'BLENDER_WORKBENCH'
    sh = sc.display.shading
    sh.light, sh.color_type = 'STUDIO', 'MATERIAL'
    sh.show_shadows, sh.show_cavity, sh.show_object_outline = False, True, True
    sh.cavity_type = 'BOTH'
    sh.object_outline_color = (0.02, 0.05, 0.12)
    sc.render.resolution_x, sc.render.resolution_y = res
    sc.render.film_transparent = False
    sc.view_settings.view_transform = 'Standard'
    sc.world = sc.world or bpy.data.worlds.new('World')
    sc.world.color = (0.55, 0.62, 0.72)


def setup_eevee(res=(1600, 1000), world_hex='E7D2C8', world_strength=1.0):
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
    bg.inputs['Strength'].default_value = world_strength


def aim(cam, eye_ue, tgt_ue, ortho=None, lens=50.0):
    eye, tgt = K.C_UE2B @ Vector(eye_ue), K.C_UE2B @ Vector(tgt_ue)
    aim_b(cam, eye, tgt, ortho, lens)


def aim_b(cam, eye, tgt, ortho=None, lens=50.0):
    cam.location = eye
    cam.rotation_euler = (tgt - eye).to_track_quat('-Z', 'Y').to_euler()
    if ortho:
        cam.data.type, cam.data.ortho_scale = 'ORTHO', ortho / 100.0
    else:
        cam.data.type, cam.data.lens = 'PERSP', lens


def render(path):
    bpy.context.scene.render.filepath = path
    bpy.ops.render.render(write_still=True)


def lamp(name, kind, loc_b, energy, hexcol='FFFFFF', tgt_b=None, size=0.0):
    ld = bpy.data.lights.new(name, kind)
    ld.energy = energy
    ld.color = hex_rgba(hexcol)[:3]
    if kind in ('POINT', 'AREA'):
        if kind == 'AREA':
            ld.size = size
        else:
            ld.shadow_soft_size = size
    ob = bpy.data.objects.new(name, ld)
    bpy.context.scene.collection.objects.link(ob)
    ob.location = loc_b
    if tgt_b is not None:
        ob.rotation_euler = (Vector(tgt_b) - ob.location).to_track_quat('-Z', 'Y').to_euler()
    return ob


# ---------------------------------------------------------------- player hand fit
def grip_axis_world(rad):
    """World point (pivot) and unit direction (up the grip) of the radar object."""
    M = rad.matrix_world
    up = (M.to_3x3() @ (K.C_UE2B.to_3x3() @ (-GRIP_D))).normalized()
    return M.translation.copy(), up


def dist_to_line(p, o, d):
    v = p - o
    return (v - d * v.dot(d)).length


def curl_fingers(rig, body, rad, chains):
    """Curl each finger bone about its head (6 candidate axes, 0-150 deg). The bone's skinned vertices and those of
    its children are moved rigidly with the candidate rotation and scored against the radar surface: no vertex inside
    (deepest penetration weighs most), the bone's own vertices touching the surface, smaller angles preferred."""
    W = rig.matrix_world
    H = (W @ rig.pose.bones['hand_r'].matrix).to_3x3().normalized()
    axes = [H.col[0], -H.col[0], H.col[1], -H.col[1], H.col[2], -H.col[2]]
    rbm = bmesh.new()
    rbm.from_mesh(rad.data)
    rbm.transform(rad.matrix_world)
    tree = BVHTree.FromBMesh(rbm)
    gname = {g.index: g.name for g in body.vertex_groups}
    out = {}
    for chain in chains:
        for k, name in enumerate(chain):
            moving = set(chain[k:])
            dg = bpy.context.evaluated_depsgraph_get()
            me = body.evaluated_get(dg).to_mesh()
            own, sub = [], []
            for v in me.vertices:
                if not v.groups:
                    continue
                g = gname[max(v.groups, key=lambda x: x.weight).group]
                if g in moving:
                    p = body.matrix_world @ v.co
                    sub.append(p)
                    if g == name:
                        own.append(p)
            body.evaluated_get(dg).to_mesh_clear()
            pb = rig.pose.bones[name]
            base = pb.matrix.copy()
            head = W @ base.translation
            best = (1e9, 0, Matrix.Identity(4))
            for ax in axes:
                for ang in range(0, (61 if name.startswith('thumb') else 106), 3):   # keep the mitten from crumpling
                    R = Matrix.Translation(head) @ Matrix.Rotation(math.radians(ang), 4, ax) @ Matrix.Translation(-head)
                    worst, total, contact = 0.0, 0.0, 1.0
                    for p in sub:
                        q = R @ p
                        loc, nrm, _, dd = tree.find_nearest(q, 0.5)
                        if loc is None:
                            continue
                        if (q - loc).dot(nrm) < 0:
                            worst, total = max(worst, dd), total + dd
                    for p in own[::3]:
                        loc, nrm, _, dd = tree.find_nearest(R @ p, 0.5)
                        if loc is not None:
                            contact = min(contact, dd)
                    cost = 10.0 * worst + total / max(1, len(sub)) * 5.0 + contact + 0.0003 * ang
                    if cost < best[0]:
                        best = (cost, ang, R, round(worst * 100, 2), round(contact * 100, 2))
            pb.matrix = W.inverted() @ best[2] @ (W @ base)
            bpy.context.view_layer.update()
            out[name] = {'angle_deg': best[1], 'deepest_cm': best[3], 'gap_cm': best[4]}
    rbm.free()
    return out


def fit_palm(body, rig, rad):
    """Search the wrist deviation (hand_r rotated about the palm normal) and the grip position in hand space that keep
    the palm and the forearm (hand_r / lowerarm_r) out of the radar."""
    W = rig.matrix_world
    pb = rig.pose.bones['hand_r']
    base = pb.matrix.copy()
    head = (W @ base).translation.copy()
    palm_n = (W @ base).to_3x3().normalized().col[2]
    gi = {g.index for g in body.vertex_groups if g.name in ('hand_r', 'lowerarm_r')}
    src = bmesh.new()
    src.from_mesh(rad.data)
    best = None
    for dev in (0, 8, 16, 24, 32, -8, -16, -24, -32):
        pb.matrix = W.inverted() @ (Matrix.Translation(head) @ Matrix.Rotation(math.radians(dev), 4, palm_n) @
                                    Matrix.Translation(-head) @ (W @ base))
        bpy.context.view_layer.update()
        dg = bpy.context.evaluated_depsgraph_get()
        me = body.evaluated_get(dg).to_mesh()
        mw = body.matrix_world
        pts = [mw @ v.co for v in me.vertices if sum(g.weight for g in v.groups if g.group in gi) > 0.5]
        body.evaluated_get(dg).to_mesh_clear()
        b = search_grip(rig, rad, src, pts)
        if best is None or b[0] < best[0]:
            best = b + (dev,)
    pb.matrix = W.inverted() @ (Matrix.Translation(head) @ Matrix.Rotation(math.radians(best[3]), 4, palm_n) @
                                Matrix.Translation(-head) @ (W @ base))
    bpy.context.view_layer.update()
    src.free()
    place_in_hand(rad, rig, best[1])
    return {'grip_center_hand_local_cm': best[1], 'palm_wrist_deepest_cm': best[2], 'wrist_deviation_deg': best[3]}


def search_grip(rig, rad, src, pts):
    best = None
    for gx in (-1.0, 0.0, 1.0, 2.0, 3.0):
        for gy in (3.0, 4.0, 5.0, 6.0, 7.0):
            for gz in (7.6, 8.2, 8.8, 9.4, 10.0, 10.6):
                place_in_hand(rad, rig, (gx, gy, gz))
                bm = src.copy()
                bm.transform(rad.matrix_world)
                tree = BVHTree.FromBMesh(bm)
                worst, total = 0.0, 0.0
                for p in pts:
                    loc, nrm, _, dd = tree.find_nearest(p, 0.3)
                    if loc is not None and (p - loc).dot(nrm) < 0:
                        worst, total = max(worst, dd), total + dd
                bm.free()
                cost = worst * 100 + total + 0.05 * (gz - 7.6)      # prefer the palm close to the grip
                if best is None or cost < best[0]:
                    best = (cost, (gx, gy, gz), round(worst * 100, 2))
    return best


def penetration(body, rad):
    """Hand vertices (evaluated, world) inside the radar mesh: count and deepest depth in cm."""
    dg = bpy.context.evaluated_depsgraph_get()
    me = body.evaluated_get(dg).to_mesh()
    mw = body.matrix_world
    names = {g.index: g.name for g in body.vertex_groups}
    gi = {g.index for g in body.vertex_groups if g.name.endswith('_r') and
          any(k in g.name for k in ('hand', 'index', 'thumb', 'lowerarm'))}
    per = {}
    rbm = bmesh.new()
    rbm.from_mesh(rad.data)
    rbm.transform(rad.matrix_world)
    tree = BVHTree.FromBMesh(rbm)
    inside, deepest, near = 0, 0.0, 0
    for v in me.vertices:
        if sum(g.weight for g in v.groups if g.group in gi) < 0.5:
            continue
        p = mw @ v.co
        loc, nrm, idx, dist = tree.find_nearest(p, 0.2)
        if loc is None:
            continue
        if dist < 0.01:
            near += 1
        if (p - loc).dot(nrm) < 0:
            inside += 1
            deepest = max(deepest, dist * 100)
            g = names[max(v.groups, key=lambda x: x.weight).group]
            per[g] = max(per.get(g, 0.0), round(dist * 100, 2))
    body.evaluated_get(dg).to_mesh_clear()
    rbm.free()
    return {'hand_verts_inside': inside, 'deepest_cm': round(deepest, 2), 'hand_verts_within_1cm': near,
            'deepest_by_bone_cm': per}


def place_in_hand(rad, rig, grip_local_cm):
    """Radar object matrix: grip up -> hand X (thumb), grip front -> hand Y (fingers), palm normal = hand +Z."""
    W = rig.matrix_world
    Hm = W @ rig.pose.bones['hand_r'].matrix
    R = Hm.to_3x3().normalized()
    C = K.C_UE2B.to_3x3().normalized()
    e1 = (C @ (-GRIP_D)).normalized()
    e2 = (C @ GRIP_F).normalized()
    e3 = e1.cross(e2)
    B = Matrix((e1, e2, e3)).transposed()        # columns e1, e2, e3 (radar mesh axes)
    rot = R @ B.transposed()
    pos = Hm.translation + R @ (Vector(grip_local_cm) * 0.01)
    rad.matrix_world = Matrix.Translation(pos) @ rot.to_4x4()
    bpy.context.view_layer.update()


# ---------------------------------------------------------------- main
def main():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    for d in ('Blend', 'FBX', 'Logs', 'Screenshots'):
        os.makedirs(os.path.join(ROOT, d), exist_ok=True)
    shots = os.path.join(ROOT, 'Screenshots')
    col = bpy.data.collections.new('BoarRadar')
    bpy.context.scene.collection.children.link(col)
    part, ob = build_radar(col)
    fbx = os.path.join(ROOT, 'FBX', 'SM_BoarRadar.fbx')
    export_fbx(ob, fbx)

    stats = K.stats(ob)
    stats.update(part.check)
    stats.update(checks(ob))
    stats['screen_uv'] = json.loads(ob['screen_uv'])
    stats['prune'] = json.loads(ob['prune'])
    stats['pivot_design_cm'] = [round(c, 2) for c in PIVOT]
    stats['grip_axis_up_ue'] = [round(c, 4) for c in (-GRIP_D)]
    stats['colors_srgb'] = HEX
    stats['fbx'] = os.path.relpath(fbx, ROOT)

    cam = bpy.data.objects.new('Cam', bpy.data.cameras.new('Cam'))
    bpy.context.scene.collection.objects.link(cam)
    bpy.context.scene.camera = cam
    ctr = Vector(((stats['bounds_ue_cm'][0][i] + stats['bounds_ue_cm'][1][i]) / 2 for i in range(3)))

    # 1) turnaround, flat material colours + outline (Workbench)
    setup_workbench()
    views = {'front': (1, 0, 0), 'back': (-1, 0, 0), 'left': (0, -1, 0), 'right': (0, 1, 0), 'top': (0, 0, 1),
             'diag_front': (0.75, -0.6, 0.45), 'diag_back': (-0.7, 0.55, 0.5)}
    for name, dv in views.items():
        eye = ctr + Vector(dv).normalized() * 200
        aim(cam, eye, ctr, ortho=52.0 if name not in ('top',) else 56.0)
        if name == 'top':
            cam.rotation_euler = (0, 0, 0)
            cam.location = K.C_UE2B @ (ctr + Vector((0, 0, 200)))
            cam.rotation_euler = (0, 0, math.radians(-90))
        render(os.path.join(shots, 'radar_%s.png' % name))

    # 2) material preview (EEVEE): static emission only
    preview_materials(ob)
    setup_eevee()
    lamp('Key', 'SUN', Vector((0, 0, 5)), 3.0, 'FFF6EC', tgt_b=Vector((-1.0, 2.0, -3.0)))
    lamp('Fill', 'SUN', Vector((0, 0, 5)), 1.0, 'E6EEFF', tgt_b=Vector((2.0, -1.5, -1.0)))
    for name, dv, lens in (('beauty_front', (0.85, -0.65, 0.35), 60.0), ('beauty_back', (-0.85, 0.55, 0.6), 60.0),
                           ('beauty_side', (0.05, -1.0, 0.12), 60.0)):
        aim(cam, ctr + Vector(dv).normalized() * 140, ctr, lens=lens)
        render(os.path.join(shots, 'radar_%s.png' % name))

    # 3) player hand fit (real player mesh, reference pose, fingers curled round the grip)
    rig, body, idle = V.load_rig()
    rad = bpy.data.objects.new('RadarInHand', ob.data)
    col.objects.link(rad)
    ob.hide_render = True
    fit = fit_palm(body, rig, rad)
    grip_local = fit['grip_center_hand_local_cm']
    before = penetration(body, rad)
    curl = curl_fingers(rig, body, rad, [('index_01_r', 'index_02_r', 'index_03_r'),
                                         ('thumb_01_r', 'thumb_02_r', 'thumb_03_r')])
    after = penetration(body, rad)
    stats['hand_fit'] = {'grip_center_hand_local_cm': grip_local, 'palm_fit': fit, 'curl': curl, 'penetration_open_hand': before,
                         'penetration_curled': after}
    zs = [(body.matrix_world @ v.co).z for v in body.data.vertices]
    stats['player_height_cm'] = round((max(zs) - min(zs)) * 100, 1)
    stats['radar_vs_player_height'] = round(stats['size_ue_cm'][2] / stats['player_height_cm'], 3)
    for m in body.data.materials:
        if m:
            m.use_nodes = True
    piv, up = grip_axis_world(rad)
    rot = rad.matrix_world.to_3x3()
    setup_eevee((1400, 1000))
    # cameras in radar space (UE cm offsets from the grip hold point): left / right / behind-above / below-front
    for name, off in (('handfit_left', (20, -70, 10)), ('handfit_right', (10, 70, 15)),
                      ('handfit_behind', (-65, 25, 45)), ('handfit_below', (45, -30, -55))):
        eye = piv + rot @ (K.C_UE2B @ Vector(off))
        tgt = piv + rot @ (K.C_UE2B @ Vector((6, 0, 6)))
        fwd = (tgt - eye).normalized()
        right = fwd.cross(up).normalized()            # keep the radar's up as image up (the arm is in the A-pose)
        cam.matrix_world = Matrix.Translation(eye) @ Matrix((right, right.cross(fwd), -fwd)).transposed().to_4x4()
        cam.data.type, cam.data.lens = 'PERSP', 45.0
        render(os.path.join(shots, 'radar_%s.png' % name))
    aim_b(cam, Vector((-0.6, -3.6, 0.5)), Vector((-0.2, 0, 0.05)), lens=45.0)
    render(os.path.join(shots, 'radar_handfit_fullbody.png'))

    # 4) TPS-distance mock (idle pose; the radar floats where the hold pose is expected, facing the player's forward).
    #    The hold animation is not made yet, so this only checks size and silhouette at the game camera distance.
    rad.hide_render = True
    V.assign_action(rig, idle)
    bpy.context.scene.frame_set(10)
    bpy.context.view_layer.update()
    dg = bpy.context.evaluated_depsgraph_get()
    bme = body.evaluated_get(dg).to_mesh()
    pts = [body.matrix_world @ v.co for v in bme.vertices]
    body.evaluated_get(dg).to_mesh_clear()
    lo = Vector((min(p.x for p in pts), min(p.y for p in pts), min(p.z for p in pts)))
    hi = Vector((max(p.x for p in pts), max(p.y for p in pts), max(p.z for p in pts)))
    cx, cy, hgt = (lo.x + hi.x) / 2, (lo.y + hi.y) / 2, hi.z - lo.z
    stats['idle_body_bounds_m'] = [[round(c, 3) for c in lo], [round(c, 3) for c in hi]]
    gv = bpy.data.objects.new('RadarGameView', ob.data)
    col.objects.link(gv)
    # player faces Blender -Y, right hand side = -X. Chest height, in front of the right side of the body.
    gv.matrix_world = (Matrix.Translation((cx - 0.26, cy - 0.40, lo.z + 0.58 * hgt)) @
                       Matrix.Rotation(math.radians(-90), 4, 'Z'))
    floor = bpy.data.meshes.new('Floor')
    fbm = bmesh.new()
    bmesh.ops.create_grid(fbm, x_segments=1, y_segments=1, size=8.0)
    fbm.to_mesh(floor)
    fbm.free()
    fl = bpy.data.objects.new('Floor', floor)
    fl.location = (0, 0, lo.z)
    floor.materials.append(new_mat('FloorMat', 'C9CFD6', rough=0.9))
    bpy.context.scene.collection.objects.link(fl)
    setup_eevee((1600, 900), world_hex='BFD6EA')
    # boom 350 cm behind the capsule centre (about 90 cm up), camera slightly above and to the right
    pivot_c = Vector((cx, cy, lo.z + 0.9))
    aim_b(cam, pivot_c + Vector((-0.45, 3.4, 0.75)), pivot_c + Vector((-0.1, -0.5, 0.15)), lens=35.0)
    render(os.path.join(shots, 'radar_gameview_back.png'))
    # the player turned about 60 degrees: the side light line and the sensor read from the same distance
    aim_b(cam, pivot_c + Vector((-3.0, 1.7, 0.75)), pivot_c + Vector((-0.2, -0.3, 0.15)), lens=35.0)
    render(os.path.join(shots, 'radar_gameview_turn.png'))

    with open(os.path.join(ROOT, 'Logs', 'build_boar_radar.json'), 'w') as f:
        json.dump(stats, f, indent=1)
    ob.hide_render = False
    bpy.ops.wm.save_as_mainfile(filepath=os.path.join(ROOT, 'Blend', 'BoarRadar.blend'))
    print('[BoarRadar] COMPLETE', json.dumps(stats))


# build_radar_anims.py が手合わせの関数を import して使うため、直接実行したときだけ作り直す
if __name__ == "__main__":
    main()
