"""Hub stage gate builder (Blender 5.x, background).
blender -b --factory-startup --python build_gate.py -- [--no-render]

Authored in UE component space (cm): X = depth (-X faces the player), Y = width, Z = up, origin on the floor
at the gate centre. MB.v() converts once: UE (x, y, z) -> Blender (x/100, -y/100, z/100); default FBX export
brings it back unchanged. Palette: White body, Navy structure, Yellow accents, NeonBlue emissive.
The opening covers the existing portal surface (493 x 644 cm, centre z 406) used by the stage entrance BP.
Also builds SM_HubFloorEmblem (plaza floor badge).
Writes Blend/HubGate.blend, FBX/SM_HubGate_Stage.fbx, FBX/SM_HubFloorEmblem.fbx, Screenshots/*.png.
"""
import bpy, bmesh, math, os, sys
from mathutils import Vector, geometry

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
argv = sys.argv[sys.argv.index('--') + 1:] if '--' in sys.argv else []
RENDER = '--no-render' not in argv

COLORS = {'White': (0.90, 0.92, 0.95), 'Navy': (0.03, 0.07, 0.24), 'Yellow': (0.98, 0.70, 0.04),
          'NeonBlue': (0.05, 0.45, 1.0)}

D = 65        # half depth of the frame
BEVEL = 12    # front/back chamfer
OPEN_CENTRE_Z = 406
INNER = [(-275, 0), (-275, 630), (-165, 740), (165, 740), (275, 630), (275, 0)]
OUTER = [(-440, 0), (-400, 690), (-260, 840), (260, 840), (400, 690), (440, 0)]


class MB:
    def __init__(self, name):
        self.name, self.bm, self.mats = name, bmesh.new(), []

    @staticmethod
    def v(p):
        return Vector((p[0] / 100.0, -p[1] / 100.0, p[2] / 100.0))

    def face(self, pts, mat, out):
        if mat not in self.mats:
            self.mats.append(mat)
        f = self.bm.faces.new([self.bm.verts.new(self.v(p)) for p in pts])
        f.material_index = self.mats.index(mat)
        f.normal_update()
        if f.normal.dot(Vector((out[0], -out[1], out[2]))) < 0:
            f.normal_flip()
        return f

    def poly(self, pts, mat, inside):
        c = [sum(p[i] for p in pts) / len(pts) for i in range(3)]
        return self.face(pts, mat, (c[0] - inside[0], c[1] - inside[1], c[2] - inside[2]))

    def finish(self):
        bm = self.bm
        bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=0.0005)
        stats = separate_overlays(bm, self.mats)
        if stats['moved'] or stats['unresolved']:
            print('[MB] %s: moved %d corners of overlapping faces by up to %.1f cm, %d overlaps left (shared corners)'
                  % (self.name, stats['moved'], stats['max_lift_cm'], stats['unresolved']))
        uv = bm.loops.layers.uv.new('UVMap')
        for f in bm.faces:
            ax = max(range(3), key=lambda i: abs(f.normal[i]))
            for loop in f.loops:
                co = loop.vert.co
                loop[uv].uv = [(co.y, co.z), (co.x, co.z), (co.x, co.y)][ax]
            f.smooth = False
        me = bpy.data.meshes.new(self.name)
        bm.to_mesh(me)
        bm.free()
        for m in self.mats:
            me.materials.append(material(m))
        ob = bpy.data.objects.new(self.name, me)
        bpy.context.scene.collection.objects.link(ob)
        return ob


# ------------------------------------------------------------------------------------------- overlapping faces
# Two faces that face the same way and lie less than OVERLAY_GAP apart fight in the depth buffer: far away the
# renderer cannot tell 2-4 mm apart, so the colours flicker through each other (z-fighting). MB.finish() separates
# them: the smaller face of each pair (a decal, a band, a plate) is pushed out along its normal until it sits
# OVERLAY_LIFT above the other face. Same-material faces that are exactly coplanar are left alone (no colour to
# fight). Faces that share a corner with the face they overlap cannot be pushed apart and are only counted.
OVERLAY_GAP, OVERLAY_LIFT = 0.8, 1.0   # cm (pairs found below 0.8 cm end at least 1 cm apart)


def _poly_area(poly):
    s = 0.0
    for j in range(len(poly)):
        x0, y0 = poly[j]
        x1, y1 = poly[(j + 1) % len(poly)]
        s += x0 * y1 - x1 * y0
    return s / 2


def _clip(subject, clipper):
    out = subject
    for k in range(len(clipper)):
        a, b = clipper[k], clipper[(k + 1) % len(clipper)]
        inp, out = out, []
        if not inp:
            break
        side = lambda p: (b[0] - a[0]) * (p[1] - a[1]) - (b[1] - a[1]) * (p[0] - a[0])
        for j in range(len(inp)):
            p, q = inp[j], inp[(j + 1) % len(inp)]
            sp, sq = side(p), side(q)
            if sp >= 0:
                out.append(p)
            if (sp >= 0) != (sq >= 0):
                t = sp / (sp - sq)
                out.append((p[0] + (q[0] - p[0]) * t, p[1] + (q[1] - p[1]) * t))
    return out


def find_overlaps(bm, mats, gap=OVERLAY_GAP, min_area=1.0):
    """Pairs (lower face, upper face, gap cm) of same-facing faces closer than gap cm that overlap > min_area cm^2."""
    bm.faces.ensure_lookup_table()
    data = []
    for f in bm.faces:
        if f.calc_area() < 1e-8 or len(f.verts) < 3:
            continue
        f.normal_update()
        n = f.normal.normalized()
        a = Vector((1, 0, 0)) if abs(n.x) < 0.9 else Vector((0, 1, 0))
        u = n.cross(a).normalized()
        v = n.cross(u).normalized()
        pts = [l.vert.co * 100.0 for l in f.loops]
        poly = [(p.dot(u), p.dot(v)) for p in pts]
        # concave faces (text glyphs, chevrons) are split into triangles so the convex clip stays exact
        tris = []
        for t in geometry.tessellate_polygon([[Vector((x, y, 0)) for x, y in poly]]):
            tri = [poly[k] for k in t]
            tris.append(tri if _poly_area(tri) >= 0 else tri[::-1])
        data.append((f, n, n.dot(pts[0]), tris, f.material_index))
    buckets = {}
    for rec in data:
        n = rec[1]
        buckets.setdefault((round(n.x * 50), round(n.y * 50), round(n.z * 50)), []).append(rec)
    pairs = []
    for recs in buckets.values():
        recs.sort(key=lambda r: r[2])
        for i, (fa, na, da, ta, ma) in enumerate(recs):
            pa = [p for t in ta for p in t]
            ax0, ax1 = min(p[0] for p in pa), max(p[0] for p in pa)
            ay0, ay1 = min(p[1] for p in pa), max(p[1] for p in pa)
            for fb, nb, db, tb, mb_ in recs[i + 1:]:
                pb = [p for t in tb for p in t]
                g = db - da
                if g > gap:
                    break
                if g < 1e-4 and ma == mb_:
                    continue
                if max(p[0] for p in pb) < ax0 or min(p[0] for p in pb) > ax1 or \
                   max(p[1] for p in pb) < ay0 or min(p[1] for p in pb) > ay1:
                    continue
                ov = 0.0
                for x in ta:
                    for y in tb:
                        inter = _clip(x, y)
                        if len(inter) >= 3:
                            ov += abs(_poly_area(inter))
                if ov > min_area:
                    pairs.append((fa, fb, g, na))
    return pairs


def separate_overlays(bm, mats, passes=8):
    """Push the smaller face of every overlapping pair out along its normal until it sits OVERLAY_LIFT above the
    other. Its corners move, so the side faces of a decal box simply get a little deeper, and a band wrapped round a
    cylinder grows evenly. A pair whose faces share a corner cannot be separated this way and is left (counted)."""
    stats = {'moved': 0, 'max_lift_cm': 0.0, 'unresolved': 0}
    for _ in range(passes):
        pairs = find_overlaps(bm, mats)
        if not pairs:
            break
        vert_moves = {}
        for fa, fb, g, n in pairs:
            small = fb if fb.calc_area() <= fa.calc_area() else fa
            big = fa if small is fb else fb
            if set(small.verts) & set(big.verts):
                continue
            lift = (OVERLAY_LIFT - g) if small is fb else (g + OVERLAY_LIFT)
            for v in small.verts:
                acc = vert_moves.setdefault(v, {})
                key = (round(n.x, 3), round(n.y, 3), round(n.z, 3))
                acc[key] = max(acc.get(key, 0.0), lift)
        if not vert_moves:
            break
        for v, acc in vert_moves.items():
            # a corner shared by faces with different normals (a band round a cylinder) moves along their blended
            # direction, far enough that each of those faces ends at least its lift out along its own normal
            d = Vector()
            for (nx, ny, nz), lift in acc.items():
                d += Vector((nx, ny, nz)) * lift
            if d.length < 1e-9:
                continue
            d.normalize()
            scale = 0.0
            for (nx, ny, nz), lift in acc.items():
                c = d.dot(Vector((nx, ny, nz)))
                if c > 0.2:
                    scale = max(scale, lift / c)
            off = d * (scale / 100.0)
            v.co += off
            stats['max_lift_cm'] = max(stats['max_lift_cm'], off.length * 100.0)
        stats['moved'] += len(vert_moves)
    stats['unresolved'] = len(find_overlaps(bm, mats))
    return stats


def material(name):
    m = bpy.data.materials.get(name)
    if not m:
        m = bpy.data.materials.new(name)
        m.diffuse_color = COLORS[name] + (1.0,)
    return m


def centroid2(q):
    return (sum(p[0] for p in q) / len(q), sum(p[1] for p in q) / len(q))


def inset2(q, d):
    """Move each (y, z) vertex towards the centroid by d cm; floor vertices stay on the floor."""
    cy, cz = centroid2(q)
    out = []
    for y, z in q:
        v = Vector((cy - y, cz - z))
        v = v.normalized() * min(d, v.length * 0.45) if v.length > 0 else v
        out.append((y + v.x, z if z <= 0.01 else z + v.y))
    return out


def scale2(q, s):
    cy, cz = centroid2(q)
    return [(cy + (y - cy) * s, cz + (z - cz) * s) for y, z in q]


def slab(mb, q, x0, x1, mat, bevel=0.0, side=None, front=None):
    """Extrude a (y, z) polygon along X from x0 (front) to x1 (back), chamfering both faces by `bevel`."""
    side, front = side or mat, front or mat
    mid = ((x0 + x1) / 2, ) + centroid2(q)
    inside = (mid[0], mid[1], mid[2])
    P = lambda x, p: (x, p[0], p[1])
    n = len(q)
    if bevel > 0:
        qi = inset2(q, bevel)
        fa, fb = x0 + bevel, x1 - bevel
        for i in range(n):
            j = (i + 1) % n
            mb.poly([P(fa, q[i]), P(fa, q[j]), P(fb, q[j]), P(fb, q[i])], side, inside)
            mb.poly([P(x0, qi[i]), P(x0, qi[j]), P(fa, q[j]), P(fa, q[i])], front, inside)
            mb.poly([P(x1, qi[i]), P(x1, qi[j]), P(fb, q[j]), P(fb, q[i])], side, inside)
        mb.poly([P(x0, p) for p in qi], front, inside)
        mb.poly([P(x1, p) for p in qi], side, inside)
    else:
        for i in range(n):
            j = (i + 1) % n
            mb.poly([P(x0, q[i]), P(x0, q[j]), P(x1, q[j]), P(x1, q[i])], side, inside)
        mb.poly([P(x0, p) for p in q], front, inside)
        mb.poly([P(x1, p) for p in q], side, inside)


def box(mb, c, s, mat, top=None):
    hx, hy, hz = s[0] / 2, s[1] / 2, s[2] / 2
    x, y, z = c
    corners = [(x + sx * hx, y + sy * hy, z + sz * hz) for sx in (-1, 1) for sy in (-1, 1) for sz in (-1, 1)]
    quads = [(0, 1, 3, 2), (4, 5, 7, 6), (0, 1, 5, 4), (2, 3, 7, 6), (0, 2, 6, 4), (1, 3, 7, 5)]
    for qd in quads:
        pts = [corners[i] for i in qd]
        is_top = all(abs(p[2] - (z + hz)) < 1e-6 for p in pts)
        mb.poly(pts, top if (top and is_top) else mat, c)


def hexa(mb, bot, topq, mat, top_mat=None):
    """Closed solid from a bottom quad and a top quad (UE points, same winding)."""
    c = tuple(sum(p[i] for p in bot + topq) / 8 for i in range(3))
    mb.poly(bot, mat, c)
    mb.poly(topq, top_mat or mat, c)
    for i in range(4):
        j = (i + 1) % 4
        mb.poly([bot[i], bot[j], topq[j], topq[i]], mat, c)


def extrude(mb, prof, P, u0, u1, mats, caps=None):
    """Extrude a convex (a, b) profile from u0 to u1. P(u, a, b) -> UE point. mats: one name per profile edge (edge i
    runs from prof[i] to prof[i + 1]) or a single name; caps: material of the two end faces (None leaves them open)."""
    n = len(prof)
    ms = list(mats) if isinstance(mats, (list, tuple)) else [mats] * n
    inside = P((u0 + u1) / 2, sum(p[0] for p in prof) / n, sum(p[1] for p in prof) / n)
    for i in range(n):
        j = (i + 1) % n
        mb.poly([P(u0, *prof[i]), P(u0, *prof[j]), P(u1, *prof[j]), P(u1, *prof[i])], ms[i], inside)
    if caps:
        mb.poly([P(u0, *p) for p in prof], caps, inside)
        mb.poly([P(u1, *p) for p in prof], caps, inside)


def octagon(r, cx=0.0, cy=0.0, rot=22.5):
    return [(cx + r * math.cos(math.radians(rot + 45 * i)), cy + r * math.sin(math.radians(rot + 45 * i))) for i in range(8)]


def ring_xy(mb, r0, r1, z0, z1, mats, cx=0.0):
    """Flat octagonal ring in the XY plane. mats = (top, side, bottom)."""
    top, side, bot = mats
    a, b = octagon(r0, cx), octagon(r1, cx)
    for i in range(8):
        j = (i + 1) % 8
        mid = ((a[i][0] + b[i][0] + a[j][0] + b[j][0]) / 4, (a[i][1] + b[i][1] + a[j][1] + b[j][1]) / 4, (z0 + z1) / 2)
        mb.poly([(a[i][0], a[i][1], z1), (a[j][0], a[j][1], z1), (b[j][0], b[j][1], z1), (b[i][0], b[i][1], z1)], top, mid)
        mb.poly([(a[i][0], a[i][1], z0), (a[j][0], a[j][1], z0), (b[j][0], b[j][1], z0), (b[i][0], b[i][1], z0)], bot, mid)
        mb.poly([(b[i][0], b[i][1], z0), (b[j][0], b[j][1], z0), (b[j][0], b[j][1], z1), (b[i][0], b[i][1], z1)], side, mid)
        mb.poly([(a[i][0], a[i][1], z0), (a[j][0], a[j][1], z0), (a[j][0], a[j][1], z1), (a[i][0], a[i][1], z1)], side, mid)


def build_gate():
    mb = MB('SM_HubGate_Stage')
    segs = [[INNER[i], INNER[i + 1], OUTER[i + 1], OUTER[i]] for i in range(5)]
    # chunky white frame pieces; the bevels leave V grooves between them
    for k, q in enumerate(segs):
        slab(mb, q, -D, D, 'White', bevel=BEVEL)
        if k == 2:  # top piece: yellow name plate carrying the boar emblem
            plate = scale2(q, 0.8)
            slab(mb, plate, -D - 4, -D + 6, 'Yellow')
        else:       # neon light panel set into each side piece
            slab(mb, scale2(q, 0.5), -D - 3, -D + 6, 'NeonBlue', side='Navy')
    # neon lip running round the opening (front and back)
    for i in range(5):
        (ay, az), (by, bz) = INNER[i], INNER[i + 1]
        t = Vector((by - ay, bz - az)).normalized()
        n = Vector((-t.y, t.x))
        if n.dot(Vector((0 - ay, OPEN_CENTRE_Z - az))) < 0:
            n = -n
        strip = [(ay, az), (by, bz), (by + n.x * 9, bz + n.y * 9), (ay + n.x * 9, az + n.y * 9)]
        slab(mb, strip, -D + 18, D - 18, 'NeonBlue')
    # yellow joint caps where the side pieces meet the diagonals
    for s in (-1, 1):
        for (iy, iz), (oy, oz) in ((INNER[1], OUTER[1]), (INNER[4], OUTER[4])):
            if (iy > 0) != (s > 0):
                continue
            c = ((iy + oy) / 2, (iz + oz) / 2)
            box(mb, (-D - 4, c[0], c[1]), (12, 70, 46), 'Yellow')
    # boar emblem on the top plate: the whole navy boar in side view, snout to the left, white tusk
    ey, ez = 0, 790
    boar_icon(lambda pts, mat, layer: slab(mb, [(ey + u, ez + v) for u, v in pts], -D - 9 - 1.2 * layer, -D - 4, mat), 0.75,
              {'body': 'Navy', 'snout': 'NeonBlue', 'ear': 'NeonBlue', 'eye': 'White', 'nostril': 'Navy', 'tusk': 'White'})
    # side buttresses: navy wedges with a white sloped cap, neon strip and yellow foot
    for s in (-1, 1):
        y0, y1 = s * 380, s * 560
        bot = [(-170, y0, 0), (170, y0, 0), (170, y1, 0), (-170, y1, 0)]
        top = [(-120, y0, 430), (120, y0, 430), (150, y1, 170), (-150, y1, 170)]
        hexa(mb, bot, top, 'Navy')
        cap = [(p[0] * 1.04, p[1], p[2] + 1) for p in top]
        hexa(mb, top, [(p[0], p[1], p[2] + 16) for p in cap], 'White')
        ym = s * 470
        strip = [(-171, ym - s * 22, 40), (-171, ym + s * 22, 40), (-140, ym + s * 22, 300), (-140, ym - s * 22, 300)]
        mb.poly(strip, 'NeonBlue', (0, ym, 150))
        box(mb, (0, s * 470, 14), (360, 200, 28), 'Yellow')
    # floating halo ring with a glowing underside
    ring_xy(mb, 300, 370, 905, 933, ('Yellow', 'White', 'NeonBlue'))
    ring_xy(mb, 286, 300, 909, 929, ('NeonBlue', 'NeonBlue', 'NeonBlue'))
    # low dais with a neon ring and yellow approach chevrons
    # (kept inside x >= -416 so it stays clear of the lobby plaza disc)
    a = octagon(450)
    for i in range(8):
        j = (i + 1) % 8
        mb.poly([(a[i][0], a[i][1], 0), (a[j][0], a[j][1], 0), (a[j][0], a[j][1], 6), (a[i][0], a[i][1], 6)], 'Yellow', (0, 0, 3))
    mb.poly([(p[0], p[1], 6) for p in a], 'White', (0, 0, 0))
    ring_xy(mb, 350, 375, 6, 7.5, ('NeonBlue', 'NeonBlue', 'NeonBlue'))
    for k, x in enumerate((-330, -265, -200)):
        for s in (-1, 1):
            p = [(x, 0, 6.5), (x + 40, s * 0.1, 6.5), (x + 8, s * 70, 6.5), (x - 32, s * 70, 6.5)]
            mb.face(p, 'Yellow', (0, 0, 1))
    return mb.finish()


BOAR_HEAD = [(-60, -14), (-48, 14), (-20, 26), (-6, 44), (8, 30), (36, 28), (58, 8), (54, -22), (24, -30), (-30, -26)]

# Whole boar in side view, snout to the left (u right, v up; about 148 x 82 units, centre near the origin): a long
# snout with a flat nose disc, a tusk curling up past the snout, a pointed ear, a bristly mane rising to the
# shoulders, a lower rump with a small tail, and four short legs. Parts in drawing order (each sits above the last).
BOAR_ICON = (
    ('body', [(-70, 4), (-70, -8), (-58, -12), (-44, -16), (-30, -20), (-29, -40), (-20, -40), (-18, -24),
              (-13, -24), (-12, -40), (-3, -40), (-2, -25), (32, -25), (34, -40), (43, -40), (45, -25), (49, -24),
              (50, -40), (59, -40), (61, -20), (66, -6), (67, 4), (74, 10), (66, 9), (60, 14), (50, 20), (46, 30),
              (40, 22), (34, 34), (28, 26), (20, 38), (14, 28), (6, 38), (0, 28), (-8, 28), (-12, 27), (-16, 42),
              (-24, 22), (-40, 16), (-56, 10), (-64, 8)]),
    ('snout', [(-74, 6), (-68, 6), (-66, -1), (-68, -10), (-74, -10)]),
    ('ear', [(-16, 37), (-14, 27), (-21, 25)]),
    ('eye', [(-40, 6), (-35, 6), (-35, 11), (-40, 11)]),
    ('nostril', [(-72, 0), (-70, 0), (-70, -5), (-72, -5)]),
    ('tusk', [(-57, -13), (-51, -11), (-54, 2), (-60, 14), (-65, 18), (-62, 5)]),
)


def boar_icon(draw, k, mats, mirror=False):
    """Draw BOAR_ICON through draw(points_uv, material, layer): k scales it, mirror turns the snout to the right,
    mats maps each part name to a material (a part missing from mats is skipped)."""
    for layer, (part, pts) in enumerate(BOAR_ICON):
        if part in mats:
            draw([((-u if mirror else u) * k, v * k) for u, v in pts], mats[part], layer)


def build_emblem():
    """Floor badge for the lobby plaza, flat in XY, pivot at its centre on the floor.
    Read upright by a player looking down +X: badge 'up' is +X, 'right' is +Y."""
    mb = MB('SM_HubFloorEmblem')
    top = lambda pts, mat, z: mb.face([(p[0], p[1], z) for p in pts], mat, (0, 0, 1))
    ring_xy(mb, 150, 168, 0, 1.2, ('Yellow', 'Yellow', 'Yellow'))
    top(octagon(150), 'Navy', 0.8)
    ring_xy(mb, 132, 138, 0.8, 1.6, ('NeonBlue', 'NeonBlue', 'NeonBlue'))
    # the whole boar in side view, snout to the badge's left
    boar_icon(lambda pts, mat, layer: top([(v, u) for u, v in pts], mat, 1.6 + 0.2 * layer), 1.5,
              {'body': 'White', 'snout': 'NeonBlue', 'ear': 'NeonBlue', 'eye': 'Navy', 'nostril': 'Navy', 'tusk': 'Yellow'})
    return mb.finish()


def export_fbx(ob):
    bpy.ops.object.select_all(action='DESELECT')
    ob.select_set(True)
    bpy.context.view_layer.objects.active = ob
    os.makedirs(os.path.join(ROOT, 'FBX'), exist_ok=True)
    bpy.ops.export_scene.fbx(filepath=os.path.join(ROOT, 'FBX', ob.name + '.fbx'), use_selection=True,
                             object_types={'MESH'}, mesh_smooth_type='FACE', add_leaf_bones=False, bake_anim=False,
                             path_mode='STRIP')


def setup_render():
    sc = bpy.context.scene
    sc.render.engine = 'BLENDER_WORKBENCH'
    sh = sc.display.shading
    sh.light, sh.color_type = 'STUDIO', 'MATERIAL'
    sh.show_shadows, sh.show_cavity, sh.show_object_outline = True, True, True
    sh.cavity_type = 'BOTH'
    sc.render.resolution_x, sc.render.resolution_y = 960, 640
    sc.world = sc.world or bpy.data.worlds.new('World')
    sc.world.color = (0.55, 0.72, 0.9)


def render_views(ob):
    sc = bpy.context.scene
    cam = bpy.data.objects.new('Cam', bpy.data.cameras.new('Cam'))
    sc.collection.objects.link(cam)
    sc.camera = cam
    cam.data.lens = 35
    out = os.path.join(ROOT, 'Screenshots')
    os.makedirs(out, exist_ok=True)
    # UE positions: player start view (-2330, 0, 240 relative to the gate), then oblique / side / back
    views = [('player', (-2330, 0, 240), (0, 0, 420)), ('front34', (-1300, -900, 500), (0, 0, 420)),
             ('side', (0, -1700, 500), (0, 0, 420)), ('back34', (1300, 900, 500), (0, 0, 420))]
    for tag, eye, tgt in views:
        cam.location = MB.v(eye)
        cam.rotation_euler = (MB.v(tgt) - MB.v(eye)).to_track_quat('-Z', 'Y').to_euler()
        sc.render.filepath = os.path.join(out, '%s_%s.png' % (ob.name, tag))
        bpy.ops.render.render(write_still=True)


def main():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    setup_render()
    ob = build_gate()
    em = build_emblem()
    for o in (ob, em):
        export_fbx(o)
        tris = sum(len(p.vertices) - 2 for p in o.data.polygons)
        print('[HubGate] exported %s tris=%d mats=%s dims_cm=%s' % (o.name, tris, [m.name for m in o.data.materials],
              [round(d * 100) for d in o.dimensions]))
    if RENDER:
        em.hide_render = True
        render_views(ob)
    os.makedirs(os.path.join(ROOT, 'Blend'), exist_ok=True)
    bpy.ops.wm.save_as_mainfile(filepath=os.path.join(ROOT, 'Blend', 'HubGate.blend'))
    print('[HubGate] COMPLETE')


if __name__ == '__main__':
    main()
