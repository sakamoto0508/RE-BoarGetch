"""Special coin "A-3' GOLD GADGET CHIP" (Blender 5.x, bmesh only; reuses SourceArt/HubGate/Scripts/gate_kit.py).

8-tooth chamfered gold gear, recessed dark navy plate, raised gold wrench, thin cyan ring just inside the rim and a
few short gold circuit traces. Front (-X) and back (+X) carry the same design (the back wrench is mirrored so it reads
the same when the coin has spun round). One Static Mesh, 3 material slots: Navy / Gold / Glow.

Geometry is authored in UE space (cm): X = face normal (-X front, +X back), Y = width, Z = up, origin = coin centre
(the spin / bob pivot). gate_kit.Part converts to Blender once so the default FBX export lands in UE unchanged.

Gold faces get a byte colour attribute `Col` used as a tone mask by M_SpecialCoin (R = chamfer highlight,
G = side / shadow, black = base colour); the colours themselves stay in the material instance.

Outputs (relative to SourceArt/SpecialCoin):
  Blend/SpecialCoin.blend, FBX/SM_SpecialCoin.fbx, Logs/build_special_coin.json,
  Screenshots/coin_{front,side,back,diag,top}.png, Textures/T_Result_IconCoin.png (512x512, transparent)
Run:  "C:/Program Files/Blender Foundation/Blender 5.2/blender.exe" -b --factory-startup --python Scripts/build_special_coin.py
"""
import bpy, bmesh, math, os, sys, json
from mathutils import Vector, Matrix

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
sys.path.insert(0, os.path.join(os.path.dirname(ROOT), 'HubGate', 'Scripts'))
import gate_kit as K  # noqa: E402

# ---------------------------------------------------------------- dimensions (cm)
R_TIP, R_ROOT, TEETH, TIP_FRAC = 25.0, 20.5, 8, 0.42     # gear outline; a tooth points straight up
R_HOLE = 16.5               # inner edge of the gold rim = edge of the navy plate
H_RIM = 4.5                 # gold rim faces at x = -/+ H_RIM (9 cm thick body)
H_PLATE = 3.5               # navy plate faces at x = -/+ H_PLATE (1 cm recess)
SINK = 0.2                  # raised details start this far inside the plate so no coplanar faces are left
RING_R0, RING_R1, RING_UP = 14.4, 15.6, 0.6               # cyan ring radii and height above the plate
WRENCH_UP, WRENCH_SCALE, WRENCH_ANGLE = 1.5, 1.15, 45.0  # wrench top = 0.5 cm above the rim face
TRACE_UP, TRACE_HALF_W, PAD_R = 0.5, 0.4, 1.0
BEVEL_RIM, BEVEL_WRENCH = 0.7, 0.35

# sRGB hex -> preview colours (the real colours live in the UE material instances)
HEX = {'gold': 'FFC83D', 'gold_hi': 'FFF2A0', 'gold_lo': 'D38B00', 'navy': '0B2A56', 'cyan': '5FF4FF'}


def srgb_to_linear(c):
    return c / 12.92 if c <= 0.04045 else ((c + 0.055) / 1.055) ** 2.4


def hex_rgba(h, linear=True):
    rgb = [int(h[i:i + 2], 16) / 255.0 for i in (0, 2, 4)]
    return tuple([srgb_to_linear(c) for c in rgb] if linear else rgb) + (1.0,)


def rot2(pts, deg):
    a = math.radians(deg)
    c, s = math.cos(a), math.sin(a)
    return [(y * c - z * s, y * s + z * c) for y, z in pts]


# ---------------------------------------------------------------- gold rim + navy plate (one closed shell)
def rim_and_plate():
    step = 360.0 / TEETH
    # gate_kit puts the first tooth centre at half a step; turn it to 90 deg so a tooth points up
    outer = rot2(K.gear_poly(R_ROOT, R_TIP, TEETH, TIP_FRAC), 90.0 - step / 2)
    angles = [math.atan2(z, y) for y, z in outer]
    inner = [(R_HOLE * math.cos(a), R_HOLE * math.sin(a)) for a in angles]
    bm = bmesh.new()
    n = len(outer)
    rings = {}
    for s in (-1, 1):
        rings[s] = ([bm.verts.new((s * H_RIM, y, z)) for y, z in outer],
                    [bm.verts.new((s * H_RIM, y, z)) for y, z in inner],
                    [bm.verts.new((s * H_PLATE, y, z)) for y, z in inner])
    gold, navy = K.MI['Yellow'], K.MI['Navy']
    for s in (-1, 1):
        o, i_, l = rings[s]
        for a in range(n):
            b = (a + 1) % n
            bm.faces.new((o[a], o[b], i_[b], i_[a])).material_index = gold      # rim face
            bm.faces.new((i_[a], i_[b], l[b], l[a])).material_index = gold      # recess lip
        bm.faces.new(l).material_index = navy                                   # plate
    of, ob = rings[-1][0], rings[1][0]
    for a in range(n):
        b = (a + 1) % n
        bm.faces.new((of[a], of[b], ob[b], ob[a])).material_index = gold        # outer wall / teeth
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    return bm


# ---------------------------------------------------------------- wrench outline (open-end head + rounded tail)
def wrench_poly(mirror=False):
    h, R, w, head_u, notch_u, tail_u = 1.8, 5.0, 1.6, 7.0, 6.5, -6.0
    meet = head_u - math.sqrt(R * R - h * h)            # where the handle edges meet the head circle
    a_h, a_n = math.degrees(math.atan2(h, meet - head_u)), math.degrees(math.asin(w / R))
    pts = [(tail_u, -h), (meet, -h)]
    for k in range(1, 7):                               # lower head arc: -a_h .. -a_n (CCW)
        a = math.radians(-a_h + (a_h - a_n) * k / 6)
        pts.append((head_u + R * math.cos(a), R * math.sin(a)))
    pts += [(notch_u, -w), (notch_u, w)]
    for k in range(0, 6):                               # upper head arc: a_n .. a_h
        a = math.radians(a_n + (a_h - a_n) * k / 6)
        pts.append((head_u + R * math.cos(a), R * math.sin(a)))
    pts.append((meet, h))
    pts.append((tail_u, h))
    for k in range(1, 6):                               # rounded tail: 90 .. 270 deg
        a = math.radians(90 + 180 * k / 6)
        pts.append((tail_u + h * math.cos(a), h * math.sin(a)))
    centre = (head_u + R + tail_u - h) / 2
    pts = [((u - centre) * WRENCH_SCALE, v * WRENCH_SCALE) for u, v in pts]
    pts = rot2(pts, WRENCH_ANGLE)
    if mirror:
        pts = [(-y, z) for y, z in reversed(pts)]
    return pts


# ---------------------------------------------------------------- circuit traces (two short L traces per empty corner)
def trace_polys(mirror=False):
    out = []
    for corner in (WRENCH_ANGLE + 90.0, WRENCH_ANGLE - 90.0):
        d = Vector((math.cos(math.radians(corner)), math.sin(math.radians(corner))))
        t = Vector((-d.y, d.x))
        for o in (-2.4, 2.4):
            p0, p1 = d * 6.0 + t * o, d * 10.0 + t * o
            sgn = 1.0 if o > 0 else -1.0
            p2 = p1 + t * (sgn * 3.0)
            n1 = Vector((-d.y, d.x)) * TRACE_HALF_W                 # left of p0->p1
            seg2 = (p2 - p1).normalized()
            n2 = Vector((-seg2.y, seg2.x)) * TRACE_HALF_W           # left of p1->p2
            m = n1 + n2
            poly = [p0 + n1, p1 + m, p2 + n2, p2 - n2, p1 - m, p0 - n1]
            pad = K.circle_poly(PAD_R, 8, 22.5, p2.x, p2.y)
            out.append(([(v.x, v.y) for v in poly], pad))
    if mirror:
        out = [([(-y, z) for y, z in reversed(p)], [(-y, z) for y, z in reversed(q)]) for p, q in out]
    return out


def build_coin(col):
    part = K.Part('SM_SpecialCoin')
    part.add(rim_and_plate(), None, keep_mats=True, bevel=BEVEL_RIM)
    for s in (-1, 1):
        x_in, mirror = s * (H_PLATE - SINK), s > 0
        ring = K.annulus(RING_R0, RING_R1, 0.0, RING_UP + SINK, segs=40)
        part.add(ring, 'Cyan', M=K.T(x_in, 0, 0) @ K.Ry(90 * s))
        wx = s * (H_PLATE + WRENCH_UP)
        part.add(K.prism(wrench_poly(mirror), min(x_in, wx), max(x_in, wx)), 'Yellow', bevel=BEVEL_WRENCH)
        tx = s * (H_PLATE + TRACE_UP)
        px = s * (H_PLATE + TRACE_UP + 0.15)
        for line, pad in trace_polys(mirror):
            part.add(K.prism(line, min(x_in, tx), max(x_in, tx)), 'Yellow')
            part.add(K.prism(pad, min(x_in, px), max(x_in, px)), 'Yellow')
    ob = part.finish(col)
    remove_buried_caps(ob)
    # slot names = UE material slot names
    names = {'Navy': 'Navy', 'Yellow': 'Gold', 'Cyan': 'Glow'}
    for i, m in enumerate(list(ob.data.materials)):
        new = bpy.data.materials.get(names[m.name]) or bpy.data.materials.new(names[m.name])
        new.diffuse_color = {'Navy': hex_rgba(HEX['navy']), 'Gold': hex_rgba(HEX['gold']), 'Glow': hex_rgba(HEX['cyan'])}[new.name]
        ob.data.materials[i] = new
    return part, ob


def remove_buried_caps(ob):
    """Delete the bottom caps of the raised details: they sit SINK cm inside the plate and are never visible."""
    bm = bmesh.new()
    bm.from_mesh(ob.data)
    depth = (H_PLATE - SINK) / 100.0
    caps = [f for f in bm.faces if abs(f.normal.x) > 0.95 and abs(abs(f.calc_center_median().x) - depth) < 1e-5
            and f.normal.x * f.calc_center_median().x < 0]
    bmesh.ops.delete(bm, geom=caps, context='FACES')
    bmesh.ops.delete(bm, geom=[v for v in bm.verts if not v.link_faces], context='VERTS')
    bm.to_mesh(ob.data)
    bm.free()
    ob['buried_caps_removed'] = len(caps)


def classify(me):
    """Per-face tone of the gold slot: 0 base (faces looking along X), 1 highlight (chamfers), 2 shadow (sides)."""
    gold = [i for i, m in enumerate(me.materials) if m.name == 'Gold'][0]
    tone = {}
    for p in me.polygons:
        if p.material_index != gold:
            tone[p.index] = None
            continue
        ax = abs(p.normal.x)
        tone[p.index] = 0 if ax > 0.95 else (2 if ax < 0.25 else 1)
    return tone


def add_color(me, name, fn, tone):
    attr = me.color_attributes.new(name, 'BYTE_COLOR', 'CORNER')
    for p in me.polygons:
        c = fn(p, tone[p.index])
        for li in p.loop_indices:
            attr.data[li].color = c
    return attr


def mask_color(p, t):
    return {None: (0, 0, 0, 1), 0: (0, 0, 0, 1), 1: (1, 0, 0, 1), 2: (0, 1, 0, 1)}[t]


def preview_color_fn(me):
    slot = {i: m.name for i, m in enumerate(me.materials)}

    def fn(p, t):
        name = slot[p.material_index]
        if name == 'Navy':
            return hex_rgba(HEX['navy'])
        if name == 'Glow':
            return hex_rgba(HEX['cyan'])
        return hex_rgba(HEX[('gold', 'gold_hi', 'gold_lo')[t]])
    return fn


def checks(ob):
    bm = bmesh.new()
    bm.from_mesh(ob.data)
    res = {
        'nonmanifold_edges': sum(1 for e in bm.edges if not e.is_manifold),
        'loose_verts': sum(1 for v in bm.verts if not v.link_faces),
        'degenerate_faces': sum(1 for f in bm.faces if f.calc_area() < 1e-9),
    }
    # duplicate verts: identical position AND identical normal set would merge; split edges intentionally duplicate
    seen = {}
    for v in bm.verts:
        key = (round(v.co.x, 6), round(v.co.y, 6), round(v.co.z, 6), round(v.normal.x, 3), round(v.normal.y, 3), round(v.normal.z, 3))
        seen[key] = seen.get(key, 0) + 1
    res['coincident_verts_same_normal'] = sum(c - 1 for c in seen.values() if c > 1)
    # outward test: every face of the convex-ish coin should point away from the centre plane it sits on
    inward = 0
    for f in bm.faces:
        c = f.calc_center_median()
        if abs(f.normal.x) > 0.95 and f.normal.x * c.x < 0:
            inward += 1
    res['inward_facing_caps'] = inward
    bm.free()
    return res


def export_fbx(ob, path):
    bpy.ops.object.select_all(action='DESELECT')
    ob.select_set(True)
    bpy.context.view_layer.objects.active = ob
    bpy.ops.export_scene.fbx(filepath=path, use_selection=True, object_types={'MESH'}, mesh_smooth_type='FACE',
                             add_leaf_bones=False, bake_anim=False, path_mode='STRIP', use_mesh_modifiers=False,
                             colors_type='LINEAR')


def setup_render(res=(1280, 960), transparent=False):
    sc = bpy.context.scene
    sc.render.engine = 'BLENDER_WORKBENCH'
    sh = sc.display.shading
    sh.light, sh.color_type = 'STUDIO', 'VERTEX'
    sh.show_shadows, sh.show_cavity, sh.show_object_outline = False, True, True
    sh.cavity_type = 'BOTH'
    sh.object_outline_color = (0.02, 0.05, 0.12)
    sc.render.resolution_x, sc.render.resolution_y = res
    sc.render.film_transparent = transparent
    sc.view_settings.view_transform = 'Standard'
    sc.world = sc.world or bpy.data.worlds.new('World')
    sc.world.color = (0.55, 0.66, 0.8)


def shoot(cam, eye_ue, path, ortho=70.0, tgt_ue=(0, 0, 0)):
    eye, tgt = K.C_UE2B @ Vector(eye_ue), K.C_UE2B @ Vector(tgt_ue)
    cam.location = eye
    cam.rotation_euler = (tgt - eye).to_track_quat('-Z', 'Y').to_euler()
    cam.data.type, cam.data.ortho_scale = 'ORTHO', ortho / 100.0
    bpy.context.scene.render.filepath = path
    bpy.ops.render.render(write_still=True)


def main():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    for d in ('Blend', 'FBX', 'Logs', 'Screenshots', 'Textures'):
        os.makedirs(os.path.join(ROOT, d), exist_ok=True)
    col = bpy.data.collections.new('SpecialCoin')
    bpy.context.scene.collection.children.link(col)
    part, ob = build_coin(col)
    me = ob.data
    tone = classify(me)
    mask = add_color(me, 'Col', mask_color, tone)
    me.color_attributes.active_color = mask
    me.color_attributes.render_color_index = me.color_attributes.find('Col')
    fbx = os.path.join(ROOT, 'FBX', 'SM_SpecialCoin.fbx')
    export_fbx(ob, fbx)

    # preview colours only after the export so the FBX carries just the tone mask
    prev = add_color(me, 'PreviewCol', preview_color_fn(me), tone)
    me.color_attributes.active_color = prev
    stats = K.stats(ob)
    stats.update(part.check)
    stats.update(checks(ob))
    stats['gold_tone_faces'] = {k: sum(1 for t in tone.values() if t == v) for k, v in (('base', 0), ('highlight', 1), ('shadow', 2))}
    stats['teeth'] = TEETH
    stats['buried_caps_removed'] = ob['buried_caps_removed']
    stats['fbx'] = os.path.relpath(fbx, ROOT)

    cam = bpy.data.objects.new('Cam', bpy.data.cameras.new('Cam'))
    bpy.context.scene.collection.objects.link(cam)
    bpy.context.scene.camera = cam
    setup_render()
    shots = {'front': (-200, 0, 0), 'back': (200, 0, 0), 'side': (0, 200, 0), 'top': (0, 0, 200),
             'diag': (-150, 110, 70)}
    for name, eye in shots.items():
        shoot(cam, eye, os.path.join(ROOT, 'Screenshots', 'coin_%s.png' % name))

    # UI icon: front, slightly turned, transparent background. Flat light shows the authored tones exactly
    # (base / chamfer highlight / side shadow), which keeps the hex colours of the design and reads at small sizes.
    setup_render((512, 512), transparent=True)
    sh = bpy.context.scene.display.shading
    sh.light, sh.show_cavity = 'FLAT', False
    shoot(cam, (-200, 28, 22), os.path.join(ROOT, 'Textures', 'T_Result_IconCoin.png'), ortho=55.0)

    me.color_attributes.active_color = mask
    with open(os.path.join(ROOT, 'Logs', 'build_special_coin.json'), 'w') as f:
        json.dump(stats, f, indent=1)
    bpy.ops.wm.save_as_mainfile(filepath=os.path.join(ROOT, 'Blend', 'SpecialCoin.blend'))
    print('[SpecialCoin] COMPLETE', json.dumps(stats))


main()
