"""Athletic jump course for L_Lobby_Redesign (Blender 5.x, background); replaces the four-block practice course.
blender -b --factory-startup --python build_athletic.py

Sized for BP_PlayerCharacter as it plays now (CharacterMovement overrides read from the BP: JumpZVelocity 1180,
GravityScale 2.5 -> 2450 cm/s^2, AirControl 0.7, 2 jumps, walk 500 / dash 900, capsule r 21 / half height 88, step 45):
  one jump lifts the feet 1180^2 / (2 * 2450) = 284 cm in 0.48 s; a double jump at the apex reaches ~568 cm;
  a flat single jump carries ~480 cm walking, ~870 cm dashing.
Route (world, cm; the course sits in the lobby's open north-east quarter, x 420 .. 1270, y 640 .. 1450):
  0 start mat (420, 700)
  1 ramp deck   ramp 35 deg up +X to a deck, top 120              (walk up; under the 44.7 deg walkable limit)
  2 posts       three round posts, tops 160 / 200 / 240, edge gaps ~100 (hop, hop, hop)
  3 beam        balance beam 36 cm wide, top 240, 290 long along +Y
  4 deck        180 x 180, top 240 (end of the beam)
  5 deck        180 x 180, top 240, 180 cm gap from deck 4 (a running jump)
  6 block       160 x 160, top 540: +300 over deck 5, beyond one jump (284) -> double jump
  7 goal        200 x 200, top 740, in the middle of the course (800, 1060): +200 from block 6 (one jump),
                beacons and the boar emblem on top
Every piece has its pivot at its own bottom centre (the deck of piece 1 starts at the ramp foot) and exports UCX hulls
(boxes, a wedge, 16-sided posts) for exact simple collision; import with collision on.
Material slots: White, Navy, Yellow, NeonBlue, PanelWhite, BluePanel. Writes FBX/SM_HubAthletic_*.fbx, Blend/HubAthletic.blend."""
import bpy, bmesh, os, sys, math

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import build_gate as G
import build_practice as P
import build_archive_room as AR

P.SEG.update({5: 'afgcd', 6: 'afgedc', 7: 'abc'})
RAMP_LEN, RAMP_TOP, DECK_LEN, RAMP_W = 170.0, 120.0, 150.0, 140.0
POST_R = 50.0
BEAM_LEN, BEAM_W, BEAM_TOP = 290.0, 36.0, 240.0


def hull(name, pts_list):
    """UCX convex hulls: one object per point list (each list is the corner points of a convex solid, cm)."""
    out = []
    for i, pts in enumerate(pts_list):
        me = bpy.data.meshes.new('UCX_%s_%02d' % (name, i))
        bm = bmesh.new()
        for p in pts:
            bm.verts.new(G.MB.v(p))
        bmesh.ops.convex_hull(bm, input=bm.verts)
        bm.to_mesh(me)
        bm.free()
        ob = bpy.data.objects.new('UCX_%s_%02d' % (name, i), me)
        bpy.context.scene.collection.objects.link(ob)
        out.append(ob)
    return out


def box_pts(x0, x1, y0, y1, z0, z1):
    return [(x, y, z) for x in (x0, x1) for y in (y0, y1) for z in (z0, z1)]


def hazard_top(mb, x0, x1, y0, y1, z, k=10, seg=30):
    """Yellow dashes round the edge of a top face, a blue field inside."""
    for side in range(4):
        L = (x1 - x0) if side % 2 == 0 else (y1 - y0)
        cnt = max(2, int(L / seg))
        for i in range(0, cnt, 2):
            a, b = i * L / cnt, (i + 1) * L / cnt
            if side == 0:
                pts = [(x0 + a, y0), (x0 + b, y0), (x0 + b, y0 + k), (x0 + a, y0 + k)]
            elif side == 1:
                pts = [(x1 - k, y0 + a), (x1, y0 + a), (x1, y0 + b), (x1 - k, y0 + b)]
            elif side == 2:
                pts = [(x0 + a, y1 - k), (x0 + b, y1 - k), (x0 + b, y1), (x0 + a, y1)]
            else:
                pts = [(x0, y0 + a), (x0 + k, y0 + a), (x0 + k, y0 + b), (x0, y0 + b)]
            P.flat_top(mb, pts, z, 'Yellow')
    P.flat_top(mb, [(x0 + k + 4, y0 + k + 4), (x1 - k - 4, y0 + k + 4), (x1 - k - 4, y1 - k - 4), (x0 + k + 4, y1 - k - 4)], z, 'BluePanel')


def number_plate(mb, n, face, hx, hy, zc, size):
    if face == '-Y':
        G.box(mb, (0, -hy - 0.3, zc), (size * 0.9, 0.6, size * 1.25), 'Navy')
    else:
        G.box(mb, (-hx - 0.3, 0, zc), (0.6, size * 0.9, size * 1.25), 'Navy')
    P.digit_on_face(mb, n, face, hx + 0.4, hy + 0.4, zc, size, 'Yellow')


def block_body(mb, wx, wy, h, ribs=()):
    """Plinth, chamfered white body, navy top slab with a hazard border, neon band; optional navy / neon ribs."""
    hx, hy = wx / 2, wy / 2
    P.cbox(mb, -hx + 4, hx - 4, -hy + 4, hy - 4, 0, 12, 'Navy', 6)
    P.cbox(mb, -hx, hx, -hy, hy, 12, h - 10, 'White', 10)
    P.cbox(mb, -hx - 2, hx + 2, -hy - 2, hy + 2, h - 10, h, 'Navy', 11)
    hazard_top(mb, -hx, hx, -hy, hy, h + 0.3)
    for (x0, x1, y0, y1) in ((-hx + 12, hx - 12, -hy - 0.8, -hy), (-hx + 12, hx - 12, hy, hy + 0.8),
                             (-hx - 0.8, -hx, -hy + 12, hy - 12), (hx, hx + 0.8, -hy + 12, hy - 12)):
        G.box(mb, ((x0 + x1) / 2, (y0 + y1) / 2, h - 18), (x1 - x0, y1 - y0, 5), 'NeonBlue')
    for z in ribs:
        P.cbox(mb, -hx - 3, hx + 3, -hy - 3, hy + 3, z, z + 8, 'Navy', 12)
        P.cbox(mb, -hx - 1.5, hx + 1.5, -hy - 1.5, hy + 1.5, z + 8, z + 12, 'NeonBlue', 11)


def build_deck(name, wx, wy, h, n, faces=('-X', '-Y'), ribs=(), goal=False):
    mb = G.MB(name)
    block_body(mb, wx, wy, h, ribs)
    hx, hy = wx / 2, wy / 2
    size = 60.0 if h < 400 else 90.0
    zc = min(h - 30 - size / 2, max(40 + size / 2, h * 0.5))
    for f in faces:
        number_plate(mb, n, f, hx, hy, zc, size)
    if goal:
        zt = h + 0.3
        for sx in (-1, 1):
            for sy in (-1, 1):
                cx, cy = sx * (hx - 8), sy * (hy - 8)
                P.cbox(mb, cx - 5, cx + 5, cy - 5, cy + 5, h, h + 40, 'White', 2)
                P.cbox(mb, cx - 7, cx + 7, cy - 7, cy + 7, h + 40, h + 50, 'Yellow', 3)
        r0, r1 = min(hx, hy) * 0.55, min(hx, hy) * 0.62
        for i in range(24):
            a0, a1 = 2 * math.pi * i / 24, 2 * math.pi * (i + 1) / 24
            P.flat_top(mb, [(r0 * math.cos(a0), r0 * math.sin(a0)), (r1 * math.cos(a0), r1 * math.sin(a0)),
                            (r1 * math.cos(a1), r1 * math.sin(a1)), (r0 * math.cos(a1), r0 * math.sin(a1))], zt + 0.1, 'White')
        G.boar_icon(lambda pts, mat, layer: P.flat_top(mb, pts, zt + 0.25 + 0.15 * layer, mat), 0.95,
                    {'body': 'Yellow', 'snout': 'White', 'ear': 'Navy', 'eye': 'Navy', 'nostril': 'Navy', 'tusk': 'White'})
    ob = mb.finish()
    return ob, hull(name, [box_pts(-hx - 2, hx + 2, -hy - 2, hy + 2, 0, h)])


def build_ramp_deck(n):
    """Ramp from x 0 (floor) up +X to x RAMP_LEN at RAMP_TOP, then a deck to RAMP_LEN + DECK_LEN."""
    name = 'SM_HubAthletic_RampDeck'
    mb = G.MB(name)
    hw, L, T, D = RAMP_W / 2, RAMP_LEN, RAMP_TOP, DECK_LEN
    # ramp: navy sides, a pale surface with yellow chevrons pointing up the slope, white side caps
    for s in (-1, 1):
        mb.face([(0, s * hw, 0), (L, s * hw, 0), (L, s * hw, T)], 'Navy', (0, s, 0))
    up = (-T, 0, L)
    mb.face([(0, -hw, 0), (L, -hw, T), (L, hw, T), (0, hw, 0)], 'PanelWhite', up)
    nrm = math.hypot(L, T)
    lift = lambda x, y, d=0.6: (x - d * T / nrm, y, x * T / L + d * L / nrm)
    for i in range(3):
        x0 = 30 + i * 45
        for s in (-1, 1):
            q = [(x0 + 18, 0), (x0, s * 44), (x0 - 12, s * 44), (x0 + 6, 0)]
            mb.face([lift(x, y) for x, y in q], 'Yellow', up)
    for s in (-1, 1):  # yellow edge strips along both ramp edges
        mb.face([lift(0, s * (hw - 1)), lift(L, s * (hw - 1)), lift(L, s * (hw - 9)), lift(0, s * (hw - 9))], 'Yellow', up)
    # deck
    P.cbox(mb, L, L + D, -hw, hw, 0, T - 10, 'White', 0)
    P.cbox(mb, L - 1, L + D + 2, -hw - 2, hw + 2, T - 10, T, 'Navy', 0)
    hazard_top(mb, L, L + D, -hw, hw, T + 0.3)
    G.box(mb, (L + D + 0.4, 0, T - 18), (0.8, 2 * hw - 24, 5), 'NeonBlue')
    for s in (-1, 1):
        G.box(mb, (L + D / 2, s * (hw + 0.4), T - 18), (D - 24, 0.8, 5), 'NeonBlue')
    G.box(mb, (L + D / 2, -hw - 0.3, 60), (54, 0.6, 75), 'Navy')
    # number on the -Y side of the deck (seen from the plaza); digit 1 only needs segments b and c
    w_, h_, t_ = 60 * 0.55, 60, 60 * 0.16
    segs = {'a': (-w_ / 2, w_ / 2, h_ / 2 - t_, h_ / 2), 'b': (w_ / 2 - t_, w_ / 2, 0, h_ / 2), 'c': (w_ / 2 - t_, w_ / 2, -h_ / 2, 0)}
    for sname in P.SEG[n]:
        u0, u1, v0, v1 = segs[sname]
        y = -hw - 0.7
        cx = L + D / 2
        mb.face([(cx - u0, y, 60 + v0), (cx - u1, y, 60 + v0), (cx - u1, y, 60 + v1), (cx - u0, y, 60 + v1)], 'Yellow', (0, -1, 0))
    ob = mb.finish()
    wedge = [(0, -hw, 0), (0, hw, 0), (L, -hw, 0), (L, hw, 0), (L, -hw, T), (L, hw, T)]
    return ob, hull(name, [wedge, box_pts(L - 1, L + D + 2, -hw - 2, hw + 2, 0, T)])


def build_post(h, n):
    name = 'SM_HubAthletic_Post%d' % h
    mb = G.MB(name)
    r = POST_R
    ring = lambda rr, z0, z1, m: AR.cyl(mb, (0, 0), rr, z0, z1, m, 16)
    ring(r + 6, 0, 14, 'Navy')
    ring(r, 14, h - 10, 'White')
    for k, z in enumerate(range(40, int(h) - 30, 40)):  # yellow / navy hazard bands
        ring(r + 0.8, z, z + 14, 'Yellow' if k % 2 == 0 else 'Navy')
    ring(r + 3, h - 10, h, 'Navy')
    top = [(r * 0.98 * math.cos(2 * math.pi * k / 16), r * 0.98 * math.sin(2 * math.pi * k / 16)) for k in range(16)]
    P.flat_top(mb, top, h + 0.3, 'BluePanel')
    for i in range(16):
        if i % 2:
            continue
        a0, a1 = 2 * math.pi * i / 16, 2 * math.pi * (i + 1) / 16
        r0, r1 = r * 0.80, r * 0.98
        P.flat_top(mb, [(r0 * math.cos(a0), r0 * math.sin(a0)), (r1 * math.cos(a0), r1 * math.sin(a0)),
                        (r1 * math.cos(a1), r1 * math.sin(a1)), (r0 * math.cos(a1), r0 * math.sin(a1))], h + 0.5, 'Yellow')
    ring(r + 1.2, h - 22, h - 17, 'NeonBlue')
    # number plate facing -X (towards the start)
    G.box(mb, (-r - 1.5, 0, 26 + 25), (0.6, 48, 50), 'Navy')
    P.digit_on_face(mb, n, '-X', r + 1.4, r, 26 + 25, 40, 'Yellow')
    ob = mb.finish()
    pts = [((r + 3) * math.cos(2 * math.pi * k / 16), (r + 3) * math.sin(2 * math.pi * k / 16), z) for k in range(16) for z in (0, h)]
    return ob, hull(name, [pts])


def build_beam(n):
    """Balance beam along +Y (pivot at its middle), two A-frame legs and a middle post."""
    name = 'SM_HubAthletic_Beam'
    mb = G.MB(name)
    hl, hw, T = BEAM_LEN / 2, BEAM_W / 2, BEAM_TOP
    P.cbox(mb, -hw, hw, -hl, hl, T - 16, T, 'Navy', 3)
    P.flat_top(mb, [(-hw + 3, -hl), (hw - 3, -hl), (hw - 3, hl), (-hw + 3, hl)], T + 0.3, 'PanelWhite')
    for s in (-1, 1):
        P.flat_top(mb, [(s * hw - (5 if s > 0 else -5), -hl), (s * hw, -hl), (s * hw, hl), (s * hw - (5 if s > 0 else -5), hl)], T + 0.5, 'Yellow')
        G.box(mb, (s * (hw + 0.4), 0, T - 8), (0.8, BEAM_LEN - 16, 4), 'NeonBlue')
    legs = []
    for y in (-hl + 30, 0.0, hl - 30):
        P.cbox(mb, -14, 14, y - 14, y + 14, 0, 12, 'Navy', 4)
        P.cbox(mb, -9, 9, y - 9, y + 9, 12, T - 16, 'White', 3)
        for k, z in enumerate(range(40, int(T) - 40, 40)):
            P.cbox(mb, -9.8, 9.8, y - 9.8, y + 9.8, z, z + 12, 'Yellow' if k % 2 == 0 else 'Navy', 3)
        legs.append(box_pts(-14, 14, y - 14, y + 14, 0, T - 16))
    G.box(mb, (-hw - 0.3, 0, T - 40), (0.6, 46, 56), 'Navy')
    P.digit_on_face(mb, n, '-X', hw + 0.6, hl, T - 40, 44, 'Yellow')
    ob = mb.finish()
    return ob, hull(name, [box_pts(-hw, hw, -hl, hl, T - 16, T)] + legs)


def build_start_mat():
    mb = G.MB('SM_HubAthletic_StartMat')
    P.flat_top(mb, [(-80, -80), (80, -80), (80, 80), (-80, 80)], 0.6, 'Navy')
    P.flat_top(mb, [(-72, -72), (72, -72), (72, 72), (-72, 72)], 0.8, 'BluePanel')
    for i in range(3):  # chevrons pointing +X (towards the ramp)
        x = -40 + i * 30
        for s in (-1, 1):
            P.flat_top(mb, [(x + 16, 0), (x - 4, s * 40), (x - 16, s * 40), (x + 4, 0)], 1.0, 'Yellow')
    return mb.finish(), []


def export(ob, ucx):
    bpy.ops.object.select_all(action='DESELECT')
    ob.select_set(True)
    for u in ucx:
        u.select_set(True)
    bpy.context.view_layer.objects.active = ob
    bpy.ops.export_scene.fbx(filepath=os.path.join(G.ROOT, 'FBX', ob.name + '.fbx'), use_selection=True,
                             object_types={'MESH'}, mesh_smooth_type='FACE', add_leaf_bones=False, bake_anim=False, path_mode='STRIP')


def main():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    G.setup_render()
    os.makedirs(os.path.join(G.ROOT, 'FBX'), exist_ok=True)
    made = [build_start_mat(), build_ramp_deck(1), build_post(160, 2), build_post(200, 2), build_post(240, 2),
            build_beam(3), build_deck('SM_HubAthletic_Deck4', 180, 180, 240, 4, faces=('-X', '-Y')),
            build_deck('SM_HubAthletic_Deck5', 180, 180, 240, 5, faces=('-Y', '-X')),
            build_deck('SM_HubAthletic_Block6', 160, 160, 540, 6, faces=('-Y', '-X'), ribs=(150, 330)),
            build_deck('SM_HubAthletic_Goal', 200, 200, 740, 7, faces=('-X', '-Y'), ribs=(160, 360, 560), goal=True)]
    for ob, ucx in made:
        export(ob, ucx)
        tris = sum(len(p.vertices) - 2 for p in ob.data.polygons)
        print('[HubAthletic] exported %s tris=%d ucx=%d dims_cm=%s' % (ob.name, tris, len(ucx), [round(d * 100) for d in ob.dimensions]))
    bpy.ops.wm.save_as_mainfile(filepath=os.path.join(G.ROOT, 'Blend', 'HubAthletic.blend'))
    print('[HubAthletic] COMPLETE')


if __name__ == '__main__':
    main()
