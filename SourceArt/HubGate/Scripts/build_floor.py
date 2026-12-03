"""Lobby floor pieces for L_Lobby_Redesign (Blender 5.x, background).
blender -b --factory-startup --python build_floor.py

The four sunken equipment beds (former gardens, 6 cm below the z 22 floor) become hologram projector pads.
Local UE axes, pivot on the floor at the pad centre (the actor sits at the bed centre, z 0):
  SM_HubFloor_ProjectorPad   octagonal deck, circumradius 300 cm, top z 30: white chamfered rim, navy deck with glowing
                             radial lines and an inner ring, yellow corner markers (scale per bed in UE)
  SM_HubFloor_HoloEmitter    emitter on the deck centre: navy base, white collar, glowing lens, yellow bolts (keep unscaled)
  SM_HubFloor_HoloBoar       what the pad projects: the game's own boar (SourceArt/Boar/UEExport/Boar_Mesh.fbx, rest
                             pose, decimated) 130 cm long, snout to +X, floating from z 90 inside the beam — slot Holo
  SM_HubFloor_HoloBeam       open 16-sided light cone from the lens (r 48, z 48) to r 125 at z 235; UV0 U around,
                             V along the height (V 0 at the top in UE after the importer's flip) — slot Holo
Material slots: White, Navy, Yellow, NeonBlue, PanelWhite, Holo. Writes FBX/SM_HubFloor_*.fbx, Blend/HubFloor.blend.
"""
import bpy, os, sys, math

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import build_gate as G

G.COLORS.update({'PanelWhite': (0.72, 0.77, 0.84), 'Holo': (0.05, 0.55, 1.0)})
R = 300.0
ROT = 22.5  # flat octagon sides face the axes


def octa(r, z):
    return [(x, y, z) for x, y in G.octagon(r, rot=ROT)]


def lathe(mb, prof, mats):
    """Octagonal surface of revolution through the (r, z) profile; mats[i] colours segment i."""
    rings = [octa(r, z) for r, z in prof]
    for s in range(len(prof) - 1):
        a, b = rings[s], rings[s + 1]
        for i in range(8):
            j = (i + 1) % 8
            pts = [a[i], a[j], b[j], b[i]]
            if all(abs(p[0]) < 1e-6 and abs(p[1]) < 1e-6 for p in (a[i], b[i])):
                continue
            # outward = away from the axis for walls, up for flat tops (profile runs outside -> inside, bottom -> top)
            mx, my = sum(p[0] for p in pts) / 4, sum(p[1] for p in pts) / 4
            dr, dz = prof[s + 1][0] - prof[s][0], prof[s + 1][1] - prof[s][1]
            n_r, n_z = dz, -dr  # left normal of the profile direction in (r, z)
            L = math.hypot(mx, my) or 1.0
            out = (mx / L * n_r, my / L * n_r, n_z)
            if abs(dr) < 1e-6 and abs(dz) < 1e-6:
                continue
            if len({tuple(round(c, 4) for c in p) for p in pts}) < 3:
                continue
            mb.face(list(dict.fromkeys(pts)), mats[s], out)


def disc(mb, r, z, mat, rot=ROT, n=8):
    pts = [(r * math.cos(math.radians(rot + 360.0 * i / n)), r * math.sin(math.radians(rot + 360.0 * i / n)), z) for i in range(n)]
    mb.face(pts, mat, (0, 0, 1))


def strip(mb, a, b, w, z, mat):
    """Flat glowing line on the deck from point a to b (x, y), width w."""
    dx, dy = b[0] - a[0], b[1] - a[1]
    L = math.hypot(dx, dy)
    nx, ny = -dy / L * w / 2, dx / L * w / 2
    mb.face([(a[0] + nx, a[1] + ny, z), (b[0] + nx, b[1] + ny, z), (b[0] - nx, b[1] - ny, z), (a[0] - nx, a[1] - ny, z)], mat, (0, 0, 1))


def build_pad():
    mb = G.MB('SM_HubFloor_ProjectorPad')
    # profile from the outer foot inwards: chamfered white rim, navy inner wall, navy deck
    lathe(mb, [(R, 0), (R, 22), (R - 8, 30), (R - 38, 30), (R - 42, 26), (90, 26)],
          ['White', 'White', 'White', 'Navy', 'Navy'])
    zl = 26.3
    ring_in, ring_out = 0.52 * R - 3, 0.52 * R + 3
    oi, oo = G.octagon(ring_in, rot=ROT), G.octagon(ring_out, rot=ROT)
    for i in range(8):
        j = (i + 1) % 8
        mb.face([(oo[i][0], oo[i][1], zl), (oo[j][0], oo[j][1], zl), (oi[j][0], oi[j][1], zl), (oi[i][0], oi[i][1], zl)], 'NeonBlue', (0, 0, 1))
    # radial light lines on the octagon corners, seams between them
    for i in range(8):
        a = math.radians(ROT + 45 * i)
        c, s = math.cos(a), math.sin(a)
        strip(mb, (c * 100, s * 100), (c * (R - 48), s * (R - 48)), 5 if i % 2 == 0 else 3, zl, 'NeonBlue' if i % 2 == 0 else 'PanelWhite')
        a2 = math.radians(ROT + 45 * i + 22.5)
        strip(mb, (math.cos(a2) * (0.52 * R + 14), math.sin(a2) * (0.52 * R + 14)), (math.cos(a2) * (R - 52), math.sin(a2) * (R - 52)), 2, zl, 'PanelWhite')
    # yellow corner chevrons on the rim top at the four diagonal corners
    for i in range(1, 8, 2):
        a = math.radians(ROT + 45 * i)
        c, s = math.cos(a), math.sin(a)
        tx, ty = -s, c
        rr, zt = R - 22, 30.3
        tip = (c * (rr + 9), s * (rr + 9))
        mb.face([(tip[0], tip[1], zt), (c * (rr - 9) + tx * 14, s * (rr - 9) + ty * 14, zt),
                 (c * (rr - 9) - tx * 14, s * (rr - 9) - ty * 14, zt)], 'Yellow', (0, 0, 1))
    # navy inner floor under the emitter
    disc(mb, 90, 26, 'Navy')
    return mb.finish()


def build_emitter():
    mb = G.MB('SM_HubFloor_HoloEmitter')
    lathe(mb, [(86, 26), (86, 34), (78, 40), (66, 40), (66, 46), (58, 50), (48, 50), (48, 47)],
          ['Navy', 'Navy', 'Navy', 'White', 'White', 'White', 'NeonBlue'])
    disc(mb, 48, 47, 'NeonBlue', n=8)
    for i in range(4):  # yellow bolts on the base shoulder
        a = math.radians(45 + 90 * i)
        G.box(mb, (math.cos(a) * 80, math.sin(a) * 80, 38), (10, 10, 6), 'Yellow')
    return mb.finish()


BOAR_FBX = os.path.join(os.path.dirname(G.ROOT), 'Boar', 'UEExport', 'Boar_Mesh.fbx')
HOLO_LEN, HOLO_Z0, HOLO_KEEP = 130.0, 90.0, 0.3


def build_holo_boar():
    """The game's boar as a hologram figure: rest pose baked, decimated, snout to UE +X, one Holo slot."""
    from mathutils import Matrix, Vector
    before = set(bpy.data.objects)
    bpy.ops.import_scene.fbx(filepath=BOAR_FBX)
    new = [o for o in bpy.data.objects if o not in before]
    dg = bpy.context.evaluated_depsgraph_get()
    me = bpy.data.meshes.new('SM_HubFloor_HoloBoar')
    import bmesh
    bm = bmesh.new()
    for o in new:
        if o.type == 'MESH':
            ev = o.evaluated_get(dg)
            tmp = ev.to_mesh()
            tmp.transform(o.matrix_world)
            bm.from_mesh(tmp)
            ev.to_mesh_clear()
    for o in new:
        bpy.data.objects.remove(o, do_unlink=True)
    lo = Vector([min(v.co[i] for v in bm.verts) for i in range(3)])
    hi = Vector([max(v.co[i] for v in bm.verts) for i in range(3)])
    s = HOLO_LEN / 100.0 / max(hi.x - lo.x, hi.y - lo.y)
    centre = Vector(((lo.x + hi.x) / 2, (lo.y + hi.y) / 2, lo.z))
    # the source faces Blender -Y; +90 degrees about Z turns the snout to Blender +X (= UE +X)
    M = Matrix.Translation((0, 0, HOLO_Z0 / 100.0)) @ Matrix.Rotation(math.radians(90), 4, 'Z') @ Matrix.Scale(s, 4) @ Matrix.Translation(-centre)
    bmesh.ops.transform(bm, matrix=M, verts=bm.verts)
    bm.to_mesh(me)
    bm.free()
    ob = bpy.data.objects.new('SM_HubFloor_HoloBoar', me)
    bpy.context.scene.collection.objects.link(ob)
    dec = ob.modifiers.new('Dec', 'DECIMATE')
    dec.ratio = HOLO_KEEP
    bpy.context.view_layer.objects.active = ob
    bpy.ops.object.modifier_apply(modifier='Dec')
    me = ob.data
    me.materials.clear()
    me.materials.append(G.material('Holo'))
    for p in me.polygons:
        p.material_index = 0
    while me.uv_layers:
        me.uv_layers.remove(me.uv_layers[0])
    uv = me.uv_layers.new(name='UVMap')
    for loop in me.loops:  # planar: U along the body, V up (the material works in world space)
        co = me.vertices[loop.vertex_index].co
        uv.data[loop.index].uv = (co.x / (HOLO_LEN / 100.0) + 0.5, co.z)
    return ob


def build_beam():
    import bmesh
    from mathutils import Vector
    n, r0, z0, r1, z1 = 16, 48.0, 48.0, 125.0, 235.0
    bm = bmesh.new()
    uv = bm.loops.layers.uv.new('UVMap')
    lo = [bm.verts.new(G.MB.v((r0 * math.cos(2 * math.pi * i / n), r0 * math.sin(2 * math.pi * i / n), z0))) for i in range(n)]
    hi = [bm.verts.new(G.MB.v((r1 * math.cos(2 * math.pi * i / n), r1 * math.sin(2 * math.pi * i / n), z1))) for i in range(n)]
    for i in range(n):
        j = (i + 1) % n
        f = bm.faces.new([lo[i], lo[j], hi[j], hi[i]])
        f.normal_update()
        mid = (lo[i].co + hi[j].co) / 2
        if f.normal.dot(Vector((mid.x, mid.y, 0))) < 0:
            f.normal_flip()
        for loop in f.loops:
            k = (lo + hi).index(loop.vert)
            idx, top = k % n, k >= n
            u = idx / n if not (idx == 0 and (i == n - 1)) else 1.0
            loop[uv].uv = (u, 1.0 if top else 0.0)  # V = height fraction in Blender -> V 0 at the top in UE
    me = bpy.data.meshes.new('SM_HubFloor_HoloBeam')
    bm.to_mesh(me)
    bm.free()
    me.materials.append(G.material('Holo'))
    ob = bpy.data.objects.new('SM_HubFloor_HoloBeam', me)
    bpy.context.scene.collection.objects.link(ob)
    return ob


def main():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    G.setup_render()
    for fn in (build_pad, build_emitter, build_beam, build_holo_boar):
        ob = fn()
        G.export_fbx(ob)
        tris = sum(len(p.vertices) - 2 for p in ob.data.polygons)
        print('[HubFloor] exported %s tris=%d mats=%s dims_cm=%s' % (ob.name, tris, [m.name for m in ob.data.materials],
              [round(d * 100) for d in ob.dimensions]))
    os.makedirs(os.path.join(G.ROOT, 'Blend'), exist_ok=True)
    bpy.ops.wm.save_as_mainfile(filepath=os.path.join(G.ROOT, 'Blend', 'HubFloor.blend'))
    print('[HubFloor] COMPLETE')


if __name__ == '__main__':
    main()
