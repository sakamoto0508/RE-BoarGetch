"""Shared modelling kit for the lobby gate series (Blender 5.x, bmesh only).

Geometry is authored in UE component space (cm): X = depth (-X is the gate front, the side the player walks in
from), Y = width (+Y = right when looking at the front... from the player's side +Y is the player's right),
Z = up, origin on the floor. Part.finish() converts once to Blender (x, -y, z) / 100 and flips the winding the
mirror reverses, so the default FBX export lands in UE with the same numbers.

Every primitive is a closed shell. Hard edges come from a chamfer (bmesh bevel, 1 segment) plus split edges
above SHARP_DEG, so the low-poly faceting survives any normal import mode.
"""
import bpy, bmesh, math
from mathutils import Vector, Matrix

PALETTE = ['White', 'Navy', 'Blue', 'Yellow', 'Cyan', 'Glass']
MI = {n: i for i, n in enumerate(PALETTE)}
COLORS = {'White': (0.86, 0.89, 0.93, 1.0), 'Navy': (0.035, 0.06, 0.2, 1.0), 'Blue': (0.05, 0.28, 0.82, 1.0),
          'Yellow': (0.98, 0.66, 0.04, 1.0), 'Cyan': (0.1, 0.86, 1.0, 1.0), 'Glass': (0.62, 0.86, 1.0, 0.28)}
SHARP_DEG = 35.0
C_UE2B = Matrix.Diagonal((0.01, -0.01, 0.01, 1.0))
C_B2UE = Matrix.Diagonal((100.0, -100.0, 100.0, 1.0))


# ---------------------------------------------------------------- transforms (UE space, right-handed algebra)
def T(x=0.0, y=0.0, z=0.0):
    return Matrix.Translation((x, y, z))


def Rx(deg):
    return Matrix.Rotation(math.radians(deg), 4, 'X')


def Ry(deg):
    return Matrix.Rotation(math.radians(deg), 4, 'Y')


def Rz(deg):
    return Matrix.Rotation(math.radians(deg), 4, 'Z')


def S(x, y=None, z=None):
    return Matrix.Diagonal((x, x if y is None else y, x if z is None else z, 1.0))


def ue_to_blender_matrix(m_ue):
    """Object matrix in Blender for a part whose local UE-space geometry is placed by m_ue."""
    return C_UE2B @ m_ue @ C_B2UE


def ue_rotator(m):
    """FRotationMatrix -> FRotator (pitch, yaw, roll) in degrees, same formulas as FMatrix::Rotator()."""
    X, Y, Z = m.col[0].xyz, m.col[1].xyz, m.col[2].xyz
    pitch = math.atan2(X.z, math.hypot(X.x, X.y))
    yaw = math.atan2(X.y, X.x)
    sy = Vector((-math.sin(yaw), math.cos(yaw), 0.0))
    roll = math.atan2(Z.dot(sy), Y.dot(sy))
    return [round(math.degrees(pitch), 2), round(math.degrees(yaw), 2), round(math.degrees(roll), 2)]


# ---------------------------------------------------------------- primitives (return a fresh closed bmesh, local cm)
def _finish_prim(bm):
    bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=0.01)
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    return bm


def box(sx, sy, sz, c=(0, 0, 0)):
    bm = bmesh.new()
    bmesh.ops.create_cube(bm, size=1.0, matrix=T(*c) @ S(sx, sy, sz))
    return _finish_prim(bm)


def box_span(x0, x1, y0, y1, z0, z1):
    return box(abs(x1 - x0), abs(y1 - y0), abs(z1 - z0), ((x0 + x1) / 2, (y0 + y1) / 2, (z0 + z1) / 2))


def lathe(profile, segs=24, rot=0.0):
    """Solid of revolution round local Z. profile = [(r, z), ...] bottom to top, every r > 0; both ends capped."""
    bm = bmesh.new()
    rings = []
    for r, z in profile:
        rings.append([bm.verts.new((r * math.cos(math.radians(rot) + 2 * math.pi * i / segs),
                                    r * math.sin(math.radians(rot) + 2 * math.pi * i / segs), z)) for i in range(segs)])
    for a, b in zip(rings, rings[1:]):
        for i in range(segs):
            j = (i + 1) % segs
            bm.faces.new((a[i], a[j], b[j], b[i]))
    bm.faces.new(rings[0])
    bm.faces.new(rings[-1])
    return _finish_prim(bm)


def cyl(r, h, segs=24, z0=None, rot=0.0):
    z0 = -h / 2 if z0 is None else z0
    return lathe([(r, z0), (r, z0 + h)], segs, rot)


def annulus(r0, r1, z0, z1, segs=32):
    """Flat ring (washer) round Z."""
    bm = bmesh.new()
    def ring(r, z):
        return [bm.verts.new((r * math.cos(2 * math.pi * i / segs), r * math.sin(2 * math.pi * i / segs), z)) for i in range(segs)]
    a0, a1, b0, b1 = ring(r0, z0), ring(r0, z1), ring(r1, z0), ring(r1, z1)
    for i in range(segs):
        j = (i + 1) % segs
        for p, q in ((a0, a1), (b0, b1), (a0, b0), (a1, b1)):
            bm.faces.new((p[i], p[j], q[j], q[i]))
    return _finish_prim(bm)


def torus(R, r, segs=32, rsegs=10, arc=360.0, a0=0.0):
    bm = bmesh.new()
    closed = arc >= 359.999
    n = segs if closed else segs + 1
    rings = []
    for i in range(n):
        a = math.radians(a0 + arc * i / segs)
        c = Vector((R * math.cos(a), R * math.sin(a), 0.0))
        d = Vector((math.cos(a), math.sin(a), 0.0))
        rings.append([bm.verts.new(c + d * (r * math.cos(2 * math.pi * k / rsegs)) +
                                   Vector((0, 0, r * math.sin(2 * math.pi * k / rsegs)))) for k in range(rsegs)])
    pairs = list(zip(rings, rings[1:])) + ([(rings[-1], rings[0])] if closed else [])
    for a, b in pairs:
        for k in range(rsegs):
            m = (k + 1) % rsegs
            bm.faces.new((a[k], a[m], b[m], b[k]))
    if not closed:
        bm.faces.new(rings[0])
        bm.faces.new(rings[-1])
    return _finish_prim(bm)


def sphere(r, sub=2):
    bm = bmesh.new()
    bmesh.ops.create_icosphere(bm, subdivisions=sub, radius=r)
    return _finish_prim(bm)


def prism(poly_yz, x0, x1):
    """Polygon in the YZ plane extruded along X from x0 to x1 (front faces -X when x0 < x1)."""
    bm = bmesh.new()
    a = [bm.verts.new((x0, y, z)) for y, z in poly_yz]
    b = [bm.verts.new((x1, y, z)) for y, z in poly_yz]
    n = len(poly_yz)
    for i in range(n):
        j = (i + 1) % n
        bm.faces.new((a[i], a[j], b[j], b[i]))
    bm.faces.new(a)
    bm.faces.new(b)
    return _finish_prim(bm)


def band(inner, outer, x0, x1):
    """Open band between two (y, z) polylines of equal length, extruded along X; both ends capped."""
    bm = bmesh.new()
    fi = [bm.verts.new((x0, y, z)) for y, z in inner]
    fo = [bm.verts.new((x0, y, z)) for y, z in outer]
    bi = [bm.verts.new((x1, y, z)) for y, z in inner]
    bo = [bm.verts.new((x1, y, z)) for y, z in outer]
    for i in range(len(inner) - 1):
        j = i + 1
        for p, q in ((fi, fo), (bi, bo), (fi, bi), (fo, bo)):
            bm.faces.new((p[i], p[j], q[j], q[i]))
    for k in (0, len(inner) - 1):
        bm.faces.new((fi[k], fo[k], bo[k], bi[k]))
    return _finish_prim(bm)


def rod(p0, p1, r, segs=12):
    """Cylinder between two UE-space points."""
    p0, p1 = Vector(p0), Vector(p1)
    d = p1 - p0
    bm = cyl(r, d.length, segs, z0=0.0)
    rot = Vector((0, 0, 1)).rotation_difference(d.normalized()).to_matrix().to_4x4()
    bmesh.ops.transform(bm, matrix=T(*p0) @ rot, verts=bm.verts)
    return bm


def star_poly(r_out, r_in, n=5, rot=90.0):
    pts = []
    for i in range(2 * n):
        a = math.radians(rot + 180.0 * i / n)
        r = r_out if i % 2 == 0 else r_in
        pts.append((r * math.cos(a), r * math.sin(a)))
    return pts


def gear_poly(r_root, r_tip, teeth=12, tip_frac=0.42):
    pts = []
    step = 2 * math.pi / teeth
    for i in range(teeth):
        a = i * step
        for frac, r in ((0.0, r_root), (0.5 - tip_frac / 2 - 0.06, r_root), (0.5 - tip_frac / 2, r_tip),
                        (0.5 + tip_frac / 2, r_tip), (0.5 + tip_frac / 2 + 0.06, r_root)):
            b = a + frac * step
            pts.append((r * math.cos(b), r * math.sin(b)))
    return pts


def circle_poly(r, n=16, rot=0.0, cy=0.0, cz=0.0):
    return [(cy + r * math.cos(math.radians(rot) + 2 * math.pi * i / n), cz + r * math.sin(math.radians(rot) + 2 * math.pi * i / n))
            for i in range(n)]


# ---------------------------------------------------------------- face helpers
def inset_face(bm, direction, mat, thickness, depth):
    """Inset the largest face looking along `direction` (local) and recess it by `depth`; returns the face."""
    d = Vector(direction).normalized()
    cands = [f for f in bm.faces if f.normal.dot(d) > 0.98]
    if not cands:
        return None
    f = max(cands, key=lambda x: x.calc_area())
    bmesh.ops.inset_region(bm, faces=[f], thickness=thickness, depth=-depth, use_even_offset=True)
    f.material_index = MI[mat]
    return f


def by_normal(**rules):
    """Material chooser: by_normal(default='White', top='Yellow', front='Navy', ...) on local face normals."""
    def pick(f):
        n = f.normal
        if 'top' in rules and n.z > 0.7:
            return rules['top']
        if 'bottom' in rules and n.z < -0.7:
            return rules['bottom']
        if 'front' in rules and n.x < -0.7:
            return rules['front']
        if 'back' in rules and n.x > 0.7:
            return rules['back']
        if 'side' in rules and abs(n.y) > 0.7:
            return rules['side']
        return rules['default']
    return pick


def bevel_sharp(bm, off, angle=40.0):
    if off <= 0:
        return
    edges = [e for e in bm.edges if len(e.link_faces) == 2 and math.degrees(e.calc_face_angle(0.0)) > angle]
    if edges:
        res = bmesh.ops.bevel(bm, geom=edges, offset=off, offset_type='OFFSET', segments=1, profile=0.5,
                              affect='EDGES', clamp_overlap=True)
        # chamfer faces take the material of the bordering original faces (bevel may leave index 0 = White)
        todo = set(res['faces'])
        for _ in range(4):              # corner triangles only touch other chamfer faces: propagate in passes
            done = set()
            for f in todo:
                mats = [g.material_index for e in f.edges for g in e.link_faces if g not in todo]
                if mats:
                    f.material_index = max(set(mats), key=mats.count)
                    done.add(f)
            todo -= done
            if not todo:
                break


# ---------------------------------------------------------------- materials
def material(name):
    m = bpy.data.materials.get(name)
    if not m:
        m = bpy.data.materials.new(name)
        m.diffuse_color = COLORS[name]
    return m


# ---------------------------------------------------------------- part = one exported static mesh
class Part:
    def __init__(self, name):
        self.name = name
        self.bm = bmesh.new()
        self.sockets = []   # (name, matrix_ue)
        self.ucx = []       # list of (x0,x1,y0,y1,z0,z1) boxes or point lists (convex)
        self.check = {'chunks': 0, 'flipped': 0, 'nonmanifold': 0}

    def add(self, src, mat, M=None, bevel=0.0, angle=40.0, keep_mats=False):
        """Merge a primitive. mat: palette name or chooser(face)->name; keep_mats keeps indices already set."""
        if not keep_mats:
            for f in src.faces:
                f.material_index = MI[mat(f) if callable(mat) else mat]
        bevel_sharp(src, bevel, angle)
        if M is not None:
            bmesh.ops.transform(src, matrix=M, verts=src.verts)
        bmesh.ops.remove_doubles(src, verts=src.verts, dist=0.01)
        # validation on the closed shell: a recalculated normal that disagrees means a flipped / open shell
        src.normal_update()
        before = [f.normal.copy() for f in src.faces]
        bmesh.ops.recalc_face_normals(src, faces=src.faces)
        src.normal_update()
        self.check['flipped'] += sum(1 for f, n in zip(src.faces, before) if f.normal.dot(n) < 0)
        self.check['nonmanifold'] += sum(1 for e in src.edges if not e.is_manifold)
        self.check['chunks'] += 1
        me = bpy.data.meshes.new('_tmp')
        src.to_mesh(me)
        src.free()
        self.bm.from_mesh(me)
        bpy.data.meshes.remove(me)

    def socket(self, name, M):
        self.sockets.append((name, M))

    def collide_box(self, x0, x1, y0, y1, z0, z1):
        self.ucx.append(('box', (x0, x1, y0, y1, z0, z1)))

    def collide_hull(self, pts):
        self.ucx.append(('hull', pts))

    def finish(self, collection):
        bm = self.bm
        bmesh.ops.transform(bm, matrix=C_UE2B, verts=bm.verts)
        bmesh.ops.reverse_faces(bm, faces=bm.faces[:])          # the Y mirror reverses the winding
        ngons = [f for f in bm.faces if len(f.verts) > 4]
        if ngons:
            mat_of = {f: f.material_index for f in ngons}
            res = bmesh.ops.triangulate(bm, faces=ngons, quad_method='BEAUTY', ngon_method='EAR_CLIP')
            for new, old in res['face_map'].items():
                new.material_index = mat_of.get(old, new.material_index)
        bm.normal_update()
        degenerate = sum(1 for f in bm.faces if f.calc_area() < 1e-8)
        for f in bm.faces:
            f.smooth = True
        sharp = [e for e in bm.edges if not e.is_manifold or e.calc_face_angle(math.pi) > math.radians(SHARP_DEG)]
        bmesh.ops.split_edges(bm, edges=sharp)
        used = sorted({f.material_index for f in bm.faces})
        remap = {old: new for new, old in enumerate(used)}
        for f in bm.faces:
            f.material_index = remap[f.material_index]
        uv = bm.loops.layers.uv.new('UVMap')
        for f in bm.faces:
            ax = max(range(3), key=lambda i: abs(f.normal[i]))
            for loop in f.loops:
                co = loop.vert.co
                loop[uv].uv = [(co.y, co.z), (co.x, co.z), (co.x, co.y)][ax]
        me = bpy.data.meshes.new(self.name)
        bm.to_mesh(me)
        bm.free()
        for i in used:
            me.materials.append(material(PALETTE[i]))
        ob = bpy.data.objects.new(self.name, me)
        collection.objects.link(ob)
        self.check['degenerate'] = degenerate
        self.obj = ob
        for name, M in self.sockets:
            e = bpy.data.objects.new('SOCKET_%s__%s' % (name, self.name), None)
            e['socket_name'] = name
            e.empty_display_type, e.empty_display_size = 'ARROWS', 0.3
            collection.objects.link(e)
            e.parent = ob
            e.matrix_parent_inverse = Matrix.Identity(4)
            e.matrix_basis = ue_to_blender_matrix(M)
        self.ucx_objs = []
        for k, (kind, data) in enumerate(self.ucx):
            if kind == 'box':
                x0, x1, y0, y1, z0, z1 = data
                pts = [(x, y, z) for x in (x0, x1) for y in (y0, y1) for z in (z0, z1)]
            else:
                pts = data
            cb = bmesh.new()
            for p in pts:
                cb.verts.new(C_UE2B @ Vector(p))
            bmesh.ops.convex_hull(cb, input=cb.verts[:])
            cme = bpy.data.meshes.new('UCX_%s_%02d' % (self.name, k))
            cb.to_mesh(cme)
            cb.free()
            co = bpy.data.objects.new(cme.name, cme)
            co.display_type = 'WIRE'
            co.hide_render = True
            collection.objects.link(co)
            co.parent = ob
            co.matrix_parent_inverse = Matrix.Identity(4)
            self.ucx_objs.append(co)
        return ob


def stats(ob):
    me = ob.data
    tris = sum(len(p.vertices) - 2 for p in me.polygons)
    xs = [v.co.x * 100 for v in me.vertices]
    ys = [-v.co.y * 100 for v in me.vertices]
    zs = [v.co.z * 100 for v in me.vertices]
    return {'tris': tris, 'verts': len(me.vertices), 'material_slots': [m.name for m in me.materials],
            'bounds_ue_cm': [[round(min(xs), 1), round(min(ys), 1), round(min(zs), 1)],
                             [round(max(xs), 1), round(max(ys), 1), round(max(zs), 1)]],
            'size_ue_cm': [round(max(xs) - min(xs), 1), round(max(ys) - min(ys), 1), round(max(zs) - min(zs), 1)]}
