"""Jump practice course for L_Lobby_Redesign (Blender 5.x, background).
blender -b --factory-startup --python build_practice.py

Sized for BP_PlayerCharacter (capsule r 21 / half height 88, JumpZVelocity 700, gravity 980, 2 jumps, step height 45):
one jump lifts the feet ~250 cm (700^2 / 2 / 980), a double jump ~500 cm.
  SM_HubPractice_Step1   150 x 150 x  80  over the 45 cm step height: needs a jump
  SM_HubPractice_Step2   150 x 150 x 200  +120 from step 1: one jump with margin under the 250 cm reach
  SM_HubPractice_Step3   160 x 160 x 200  same height as step 2, ~165 cm away: a long jump
  SM_HubPractice_Goal    180 x 180 x 480  +280 from step 3: beyond one jump, needs the double jump
  SM_HubPractice_StartMat 150 x 150 floor mat (1 cm, no collision)
Local axes (UE cm): pivot at the bottom centre; -Y and -X faces carry the step number (they face the plaza / start).
Each block exports a UCX_ box matching its body so UE gets exact simple collision (import with collision on).
Material slots: White, Navy, Yellow, NeonBlue, PanelWhite, BluePanel. Writes FBX/SM_HubPractice_*.fbx, Blend/HubPractice.blend.
"""
import bpy, bmesh, os, sys, math

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import build_gate as G

G.COLORS.update({'PanelWhite': (0.72, 0.77, 0.84), 'BluePanel': (0.04, 0.22, 0.70)})
BLOCKS = {  # name: (width x, width y, height, step number)
    'SM_HubPractice_Step1': (150, 150, 80, 1),
    'SM_HubPractice_Step2': (150, 150, 200, 2),
    'SM_HubPractice_Step3': (160, 160, 200, 3),
    'SM_HubPractice_Goal': (180, 180, 480, 4),
}
# 7-segment digits: segments a b c d e f g
SEG = {1: 'bc', 2: 'abged', 3: 'abgcd', 4: 'fgbc'}


def cbox(mb, x0, x1, y0, y1, z0, z1, mat, ch=0.0, top=None):
    """Box with its four vertical edges chamfered by ch (all faces closed)."""
    if ch > 0:
        q = [(x0 + ch, y0), (x1 - ch, y0), (x1, y0 + ch), (x1, y1 - ch), (x1 - ch, y1), (x0 + ch, y1), (x0, y1 - ch), (x0, y0 + ch)]
    else:
        q = [(x0, y0), (x1, y0), (x1, y1), (x0, y1)]
    c = ((x0 + x1) / 2, (y0 + y1) / 2, (z0 + z1) / 2)
    for i in range(len(q)):
        a, b = q[i], q[(i + 1) % len(q)]
        mb.poly([(a[0], a[1], z0), (b[0], b[1], z0), (b[0], b[1], z1), (a[0], a[1], z1)], mat, c)
    mb.poly([(p[0], p[1], z1) for p in q], top or mat, c)
    mb.poly([(p[0], p[1], z0) for p in q], mat, c)


def flat_top(mb, pts, z, mat):
    mb.face([(p[0], p[1], z) for p in pts], mat, (0, 0, 1))


def digit_on_face(mb, n, face, hx, hy, zc, size, mat):
    """7-segment digit on the -X or -Y side face, 0.6 cm proud."""
    w, h, t = size * 0.55, size, size * 0.16
    segs = {'a': (-w / 2, w / 2, h / 2 - t, h / 2), 'g': (-w / 2, w / 2, -t / 2, t / 2), 'd': (-w / 2, w / 2, -h / 2, -h / 2 + t),
            'f': (-w / 2, -w / 2 + t, 0, h / 2), 'b': (w / 2 - t, w / 2, 0, h / 2),
            'e': (-w / 2, -w / 2 + t, -h / 2, 0), 'c': (w / 2 - t, w / 2, -h / 2, 0)}
    for s in SEG[n]:
        u0, u1, v0, v1 = segs[s]
        # u runs to the viewer's right (checked against the UE capture)
        if face == '-Y':  # viewer stands at -Y looking along +Y: screen right = -X
            y = -hy - 0.6
            pts = [(-u0, y, zc + v0), (-u1, y, zc + v0), (-u1, y, zc + v1), (-u0, y, zc + v1)]
            out = (0, -1, 0)
        else:  # '-X', viewer stands at -X looking along +X: screen right = +Y
            x = -hx - 0.6
            pts = [(x, u0, zc + v0), (x, u1, zc + v0), (x, u1, zc + v1), (x, u0, zc + v1)]
            out = (-1, 0, 0)
        mb.face(pts, mat, out)


def build_block(name, wx, wy, h, n):
    mb = G.MB(name)
    hx, hy = wx / 2, wy / 2
    # navy plinth with a neon strip, chamfered white body
    cbox(mb, -hx + 4, hx - 4, -hy + 4, hy - 4, 0, 12, 'Navy', 6)
    for (x0, x1, y0, y1) in ((-hx + 3, hx - 3, -hy + 2.5, -hy + 3.5), (-hx + 3, hx - 3, hy - 3.5, hy - 2.5),
                             (-hx + 2.5, -hx + 3.5, -hy + 3, hy - 3), (hx - 3.5, hx - 2.5, -hy + 3, hy - 3)):
        G.box(mb, ((x0 + x1) / 2, (y0 + y1) / 2, 6), (x1 - x0, y1 - y0, 4), 'NeonBlue')
    cbox(mb, -hx, hx, -hy, hy, 12, h - 10, 'White', 10)
    # top slab: navy, yellow / navy hazard border, blue landing field with a white target ring
    cbox(mb, -hx - 2, hx + 2, -hy - 2, hy + 2, h - 10, h, 'Navy', 11)
    zt = h + 0.3
    k = 10
    seg = 30
    for side in range(4):
        L = (wx if side % 2 == 0 else wy)
        cnt = max(2, int(L / seg))
        for i in range(cnt):
            a, b = -L / 2 + i * L / cnt, -L / 2 + (i + 1) * L / cnt
            if i % 2:
                continue
            if side == 0:
                pts = [(a, -hy, ), (b, -hy), (b, -hy + k), (a, -hy + k)]
            elif side == 1:
                pts = [(hx - k, a), (hx, a), (hx, b), (hx - k, b)]
            elif side == 2:
                pts = [(a, hy - k), (b, hy - k), (b, hy), (a, hy)]
            else:
                pts = [(-hx, a), (-hx + k, a), (-hx + k, b), (-hx, b)]
            flat_top(mb, pts, zt, 'Yellow')
    flat_top(mb, [(-hx + k + 4, -hy + k + 4), (hx - k - 4, -hy + k + 4), (hx - k - 4, hy - k - 4), (-hx + k + 4, hy - k - 4)], zt, 'BluePanel')
    r0, r1 = min(hx, hy) * 0.42, min(hx, hy) * 0.50
    for i in range(16):
        a0, a1 = 2 * math.pi * i / 16, 2 * math.pi * (i + 1) / 16
        flat_top(mb, [(r0 * math.cos(a0), r0 * math.sin(a0)), (r1 * math.cos(a0), r1 * math.sin(a0)),
                      (r1 * math.cos(a1), r1 * math.sin(a1)), (r0 * math.cos(a1), r0 * math.sin(a1))], zt + 0.1, 'White')
    # neon band under the top slab, step number on the two faces that look at the plaza / start
    for (x0, x1, y0, y1) in ((-hx + 12, hx - 12, -hy - 0.8, -hy), (-hx + 12, hx - 12, hy, hy + 0.8),
                             (-hx - 0.8, -hx, -hy + 12, hy - 12), (hx, hx + 0.8, -hy + 12, hy - 12)):
        G.box(mb, ((x0 + x1) / 2, (y0 + y1) / 2, h - 18), (x1 - x0, y1 - y0, 5), 'NeonBlue')
    size = min(70.0, h * 0.45) if n < 4 else 90.0
    zc = min(h - 30 - size / 2, max(12 + size / 2 + 8, h * 0.5)) if n < 4 else 300
    for face in ('-Y', '-X'):
        hw = (hy if face == '-Y' else hx)
        # navy number plate, digit in yellow
        p = size * 0.42
        if face == '-Y':
            G.box(mb, (0, -hy - 0.3, zc), (size * 0.9, 0.6, size * 1.25), 'Navy')
        else:
            G.box(mb, (-hx - 0.3, 0, zc), (0.6, size * 0.9, size * 1.25), 'Navy')
        digit_on_face(mb, n, face, hx + 0.4, hy + 0.4, zc, size, 'Yellow')
    if n == 4:  # goal tower: navy ribs, neon rings, corner beacons
        for z in (120, 220, 380):
            cbox(mb, -hx - 3, hx + 3, -hy - 3, hy + 3, z, z + 8, 'Navy', 12)
            cbox(mb, -hx - 1.5, hx + 1.5, -hy - 1.5, hy + 1.5, z + 8, z + 12, 'NeonBlue', 11)
        for sx in (-1, 1):
            for sy in (-1, 1):
                cx, cy = sx * (hx - 8), sy * (hy - 8)
                cbox(mb, cx - 5, cx + 5, cy - 5, cy + 5, h, h + 34, 'White', 2)
                cbox(mb, cx - 7, cx + 7, cy - 7, cy + 7, h + 34, h + 44, 'Yellow', 3)
        # boar emblem inside the target ring: the whole boar in side view
        G.boar_icon(lambda pts, mat, layer: flat_top(mb, pts, zt + 0.2 + 0.15 * layer, mat), 0.9,
                    {'body': 'Yellow', 'snout': 'White', 'ear': 'Navy', 'eye': 'Navy', 'nostril': 'Navy', 'tusk': 'White'})
    ob = mb.finish()
    # exact simple collision for the walkable body (plinth to top slab)
    me = bpy.data.meshes.new('UCX_' + name)
    bm = bmesh.new()
    bmesh.ops.create_cube(bm, size=1.0)
    for v in bm.verts:
        v.co.x, v.co.y, v.co.z = v.co.x * (wx + 4) / 100.0, v.co.y * (wy + 4) / 100.0, (v.co.z + 0.5) * h / 100.0
    bm.to_mesh(me)
    bm.free()
    ucx = bpy.data.objects.new('UCX_' + name, me)
    bpy.context.scene.collection.objects.link(ucx)
    return ob, ucx


def build_start_mat():
    mb = G.MB('SM_HubPractice_StartMat')
    flat_top(mb, [(-75, -75), (75, -75), (75, 75), (-75, 75)], 0.6, 'Navy')
    flat_top(mb, [(-68, -68), (68, -68), (68, 68), (-68, 68)], 0.8, 'BluePanel')
    for i in range(3):  # chevrons pointing +X (towards step 1)
        x = -40 + i * 30
        for s in (-1, 1):
            flat_top(mb, [(x + 16, 0), (x - 4, s * 40), (x - 16, s * 40), (x + 4, 0)], 1.0, 'Yellow')
    return mb.finish(), None


def export(ob, ucx):
    bpy.ops.object.select_all(action='DESELECT')
    ob.select_set(True)
    if ucx:
        ucx.select_set(True)
    bpy.context.view_layer.objects.active = ob
    bpy.ops.export_scene.fbx(filepath=os.path.join(G.ROOT, 'FBX', ob.name + '.fbx'), use_selection=True,
                             object_types={'MESH'}, mesh_smooth_type='FACE', add_leaf_bones=False, bake_anim=False, path_mode='STRIP')


def main():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    G.setup_render()
    os.makedirs(os.path.join(G.ROOT, 'FBX'), exist_ok=True)
    made = [build_block(n, *v) for n, v in BLOCKS.items()] + [build_start_mat()]
    for ob, ucx in made:
        export(ob, ucx)
        tris = sum(len(p.vertices) - 2 for p in ob.data.polygons)
        print('[HubPractice] exported %s tris=%d ucx=%s dims_cm=%s' % (ob.name, tris, bool(ucx), [round(d * 100) for d in ob.dimensions]))
    bpy.ops.wm.save_as_mainfile(filepath=os.path.join(G.ROOT, 'Blend', 'HubPractice.blend'))
    print('[HubPractice] COMPLETE')


if __name__ == '__main__':
    main()
