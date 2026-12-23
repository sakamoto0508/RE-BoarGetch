"""Finds faces that sit on top of each other closely enough to flicker (z-fighting) in exported static meshes.
blender -b --factory-startup --python SourceArt/Tools/check_coplanar.py -- [--gap 0.5] [--json out.json] <fbx or folder> ...

Two faces are reported when they face the same way, lie in parallel planes less than --gap cm apart (default 0.5 cm,
0 = exactly coplanar), overlap by more than 1 cm^2 seen along their normal, and are not the same face. Pairs with
the same material that are exactly coplanar are skipped (they cannot show a colour fight). Decals laid over a
surface should sit at least 1 cm above it; distant pixels cannot tell 2-4 mm apart, so the faces flicker.
Prints one line per mesh with the number of fighting face pairs and a few examples (world cm, material names), and
exits 1 when any mesh has fights, so it can guard a build script or a test run."""
import bpy, bmesh, os, sys, json, math
from mathutils import Vector

argv = sys.argv[sys.argv.index('--') + 1:] if '--' in sys.argv else []
GAP, OUT, paths = 0.5, None, []
i = 0
while i < len(argv):
    if argv[i] == '--gap':
        GAP = float(argv[i + 1]); i += 2
    elif argv[i] == '--json':
        OUT = argv[i + 1]; i += 2
    else:
        paths.append(argv[i]); i += 1
files = []
for p in paths:
    if os.path.isdir(p):
        files += sorted(os.path.join(p, f) for f in os.listdir(p) if f.lower().endswith('.fbx'))
    else:
        files.append(p)


def basis(n):
    a = Vector((1, 0, 0)) if abs(n.x) < 0.9 else Vector((0, 1, 0))
    u = n.cross(a).normalized()
    return u, n.cross(u).normalized()


def poly2d(pts, u, v):
    return [(p.dot(u), p.dot(v)) for p in pts]


def clip(subject, clipper):
    """Sutherland-Hodgman: convex clipper (counter-clockwise)."""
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


def area(poly):
    s = 0.0
    for j in range(len(poly)):
        x0, y0 = poly[j]; x1, y1 = poly[(j + 1) % len(poly)]
        s += x0 * y1 - x1 * y0
    return s / 2


def ccw(poly):
    return poly if area(poly) >= 0 else poly[::-1]


def check(ob):
    me = ob.data
    bm = bmesh.new()
    bm.from_mesh(me)
    bm.transform(ob.matrix_world)
    bmesh.ops.triangulate(bm, faces=bm.faces)
    mats = [m.name if m else '?' for m in me.materials] or ['?']
    faces = []
    for f in bm.faces:
        if f.calc_area() < 1e-8:
            continue
        n = f.normal.normalized()
        pts = [l.vert.co * 100.0 for l in f.loops]  # cm
        faces.append((n, n.dot(pts[0]), pts, mats[f.material_index] if f.material_index < len(mats) else '?'))
    bm.free()
    # bucket by quantised normal
    buckets = {}
    for idx, (n, d, pts, m) in enumerate(faces):
        key = (round(n.x * 50), round(n.y * 50), round(n.z * 50))
        buckets.setdefault(key, []).append(idx)
    hits = []
    for key, ids in buckets.items():
        ids.sort(key=lambda k: faces[k][1])
        for a_i in range(len(ids)):
            na, da, pa, ma = faces[ids[a_i]]
            u, v = basis(na)
            A = None
            for b_i in range(a_i + 1, len(ids)):
                nb, db, pb, mb_ = faces[ids[b_i]]
                gap = db - da
                if gap > GAP:
                    break
                if gap < 0.01 and ma == mb_:  # same colour, same plane (allowing FBX rounding): nothing to see
                    continue
                if A is None:
                    A = ccw(poly2d(pa, u, v))
                B = ccw(poly2d(pb, u, v))
                if max(p[0] for p in A) < min(p[0] for p in B) or max(p[0] for p in B) < min(p[0] for p in A) or \
                   max(p[1] for p in A) < min(p[1] for p in B) or max(p[1] for p in B) < min(p[1] for p in A):
                    continue
                inter = clip(A, B)
                if len(inter) >= 3 and abs(area(inter)) > 1.0:
                    c = sum(pa, Vector()) / len(pa)
                    hits.append({'gap_cm': round(gap, 3), 'mats': [ma, mb_], 'at_cm': [round(c.x), round(c.y), round(c.z)],
                                 'normal': [round(na.x, 2), round(na.y, 2), round(na.z, 2)], 'overlap_cm2': round(abs(area(inter)), 1)})
    return hits


report, bad = {}, 0
for f in files:
    bpy.ops.wm.read_factory_settings(use_empty=True)
    try:
        bpy.ops.import_scene.fbx(filepath=f)
    except Exception as ex:
        report[os.path.basename(f)] = {'error': str(ex)}
        continue
    for ob in [o for o in bpy.data.objects if o.type == 'MESH' and not o.name.startswith(('UCX_', 'UBX_', 'USP_', 'UCP_'))]:
        hits = check(ob)
        name = os.path.basename(f) + ':' + ob.name
        report[name] = {'pairs': len(hits), 'examples': sorted(hits, key=lambda h: -h['overlap_cm2'])[:6], 'all': hits}
        if hits:
            bad += 1
            print('[coplanar] %-60s %4d pairs  e.g. %s' % (name, len(hits), report[name]['examples'][:2]))
        else:
            print('[coplanar] %-60s ok' % name)
if OUT:
    json.dump(report, open(OUT, 'w'), indent=1)
print('[coplanar] meshes with fights: %d / %d' % (bad, len(report)))
sys.exit(1 if bad else 0)
