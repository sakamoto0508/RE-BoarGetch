"""Athletic jump course for L_Lobby_Redesign (Blender 5.x, background); replaces the four-block practice course.
blender -b --factory-startup --python build_athletic.py

Built for a single jump: the lobby turns the double jump off (BP_PC_Lobby.MaxJumpCountLimit = 1). From the
BP_PlayerCharacter movement (JumpZVelocity 1180, GravityScale 2.5 -> 2450 cm/s^2, AirControl 0.7, walk 500,
capsule r 21 / half height 88) one jump lifts the feet 1180^2 / (2 * 2450) = 284 cm; landing 160 cm higher leaves
about 0.8 s in the air, ~400 cm of travel at walking speed.
Rules the layout keeps:
  - every piece is 160 cm above the one before (one jump with margin), so the piece two ahead is +320 cm: out of
    reach, so no piece can be skipped, and from the floor (or the 130 cm parapets, the 232 cm boundary post) only
    piece 1 can be reached: the course cannot be entered half way;
  - nothing needs the double jump; the difficulty comes from small landings (round posts r 45 / r 40, a 30 cm beam)
    and gaps of 150 .. 250 cm.
Route (world, cm; laid out in ue_apply_athletic.py to the right of the player start):
  1 step   140 x 140, top 160      2 post  r 45, top 320      3 deck  120 x 120, top 480
  4 beam   30 x 300, top 640       5 post  r 40, top 800      6 goal  160 x 160, top 960 (beacons, boar emblem)
Every piece has its pivot at its bottom centre and exports UCX hulls (boxes, 16-sided posts) for exact simple
collision; import with collision on.
Material slots: White, Navy, Yellow, NeonBlue, PanelWhite, BluePanel. Writes FBX/SM_HubAthletic_*.fbx, Blend/HubAthletic.blend."""
import bpy, bmesh, os, sys, math

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import build_gate as G
import build_practice as P
import build_archive_room as AR

P.SEG.update({5: 'afgcd', 6: 'afgedc', 7: 'abc'})
# Stacked faces (top markings over a top slab, a digit over its plate, the goal's ring and emblem) sit at least this
# far apart: 1-4 mm gaps fought each other in the depth buffer at a distance and flickered.
LIFT = 1.0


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
        G.box(mb, (0, -hy - 0.5, zc), (size * 0.9, 1.0, size * 1.25), 'Navy')
    else:
        G.box(mb, (-hx - 0.5, 0, zc), (1.0, size * 0.9, size * 1.25), 'Navy')
    P.digit_on_face(mb, n, face, hx + 1.4, hy + 1.4, zc, size, 'Yellow')


def block_body(mb, wx, wy, h, ribs=()):
    """Plinth, chamfered white body, navy top slab with a hazard border, neon band; optional navy / neon ribs."""
    hx, hy = wx / 2, wy / 2
    P.cbox(mb, -hx + 4, hx - 4, -hy + 4, hy - 4, 0, 12, 'Navy', 6)
    P.cbox(mb, -hx, hx, -hy, hy, 12, h - 10, 'White', 10)
    P.cbox(mb, -hx - 2, hx + 2, -hy - 2, hy + 2, h - 10, h, 'Navy', 11)
    hazard_top(mb, -hx, hx, -hy, hy, h + LIFT)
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
        zt = h + LIFT
        for sx in (-1, 1):
            for sy in (-1, 1):
                cx, cy = sx * (hx - 8), sy * (hy - 8)
                P.cbox(mb, cx - 5, cx + 5, cy - 5, cy + 5, h, h + 40, 'White', 2)
                P.cbox(mb, cx - 7, cx + 7, cy - 7, cy + 7, h + 40, h + 50, 'Yellow', 3)
        r0, r1 = min(hx, hy) * 0.55, min(hx, hy) * 0.62
        for i in range(24):
            a0, a1 = 2 * math.pi * i / 24, 2 * math.pi * (i + 1) / 24
            P.flat_top(mb, [(r0 * math.cos(a0), r0 * math.sin(a0)), (r1 * math.cos(a0), r1 * math.sin(a0)),
                            (r1 * math.cos(a1), r1 * math.sin(a1)), (r0 * math.cos(a1), r0 * math.sin(a1))], zt + LIFT, 'White')
        G.boar_icon(lambda pts, mat, layer: P.flat_top(mb, pts, zt + 2 * LIFT + LIFT * layer, mat), 0.95,
                    {'body': 'Yellow', 'snout': 'White', 'ear': 'Navy', 'eye': 'Navy', 'nostril': 'Navy', 'tusk': 'White'})
    ob = mb.finish()
    return ob, hull(name, [box_pts(-hx - 2, hx + 2, -hy - 2, hy + 2, 0, h)])


def build_post(h, n, r):
    name = 'SM_HubAthletic_Post%d' % h
    mb = G.MB(name)
    ring = lambda rr, z0, z1, m: AR.cyl(mb, (0, 0), rr, z0, z1, m, 16)
    ring(r + 6, 0, 14, 'Navy')
    ring(r, 14, h - 10, 'White')
    for k, z in enumerate(range(40, int(h) - 30, 40)):  # yellow / navy hazard bands
        ring(r + 1.5, z, z + 14, 'Yellow' if k % 2 == 0 else 'Navy')
    ring(r + 3, h - 10, h, 'Navy')
    top = [(r * 0.98 * math.cos(2 * math.pi * k / 16), r * 0.98 * math.sin(2 * math.pi * k / 16)) for k in range(16)]
    P.flat_top(mb, top, h + LIFT, 'BluePanel')
    for i in range(16):
        if i % 2:
            continue
        a0, a1 = 2 * math.pi * i / 16, 2 * math.pi * (i + 1) / 16
        r0, r1 = r * 0.80, r * 0.98
        P.flat_top(mb, [(r0 * math.cos(a0), r0 * math.sin(a0)), (r1 * math.cos(a0), r1 * math.sin(a0)),
                        (r1 * math.cos(a1), r1 * math.sin(a1)), (r0 * math.cos(a1), r0 * math.sin(a1))], h + 2 * LIFT, 'Yellow')
    ring(r + 1.2, h - 22, h - 17, 'NeonBlue')
    # number plate facing -X (towards the start)
    G.box(mb, (-r - 1.5, 0, 26 + 25), (1.0, 48, 50), 'Navy')
    P.digit_on_face(mb, n, '-X', r + 2.4, r, 26 + 25, 40, 'Yellow')
    ob = mb.finish()
    pts = [((r + 3) * math.cos(2 * math.pi * k / 16), (r + 3) * math.sin(2 * math.pi * k / 16), z) for k in range(16) for z in (0, h)]
    return ob, hull(name, [pts])


def build_beam(n, length, width, top):
    """Balance beam along +Y (pivot at its middle) on three striped legs."""
    name = 'SM_HubAthletic_Beam'
    mb = G.MB(name)
    hl, hw, T = length / 2, width / 2, top
    P.cbox(mb, -hw, hw, -hl, hl, T - 16, T, 'Navy', 3)
    P.flat_top(mb, [(-hw + 3, -hl), (hw - 3, -hl), (hw - 3, hl), (-hw + 3, hl)], T + LIFT, 'PanelWhite')
    for s in (-1, 1):
        P.flat_top(mb, [(s * hw - (5 if s > 0 else -5), -hl), (s * hw, -hl), (s * hw, hl), (s * hw - (5 if s > 0 else -5), hl)], T + 2 * LIFT, 'Yellow')
        G.box(mb, (s * (hw + 0.4), 0, T - 8), (0.8, length - 16, 4), 'NeonBlue')
    legs = []
    for y in (-hl + 30, 0.0, hl - 30):
        P.cbox(mb, -14, 14, y - 14, y + 14, 0, 12, 'Navy', 4)
        P.cbox(mb, -9, 9, y - 9, y + 9, 12, T - 16, 'White', 3)
        for k, z in enumerate(range(40, int(T) - 40, 40)):
            P.cbox(mb, -9.8, 9.8, y - 9.8, y + 9.8, z, z + 12, 'Yellow' if k % 2 == 0 else 'Navy', 3)
        legs.append(box_pts(-14, 14, y - 14, y + 14, 0, T - 16))
    G.box(mb, (-hw - 0.5, 0, T - 40), (1.0, 46, 56), 'Navy')
    P.digit_on_face(mb, n, '-X', hw + 1.4, hl, T - 40, 44, 'Yellow')
    ob = mb.finish()
    return ob, hull(name, [box_pts(-hw, hw, -hl, hl, T - 16, T)] + legs)


def build_start_mat():
    mb = G.MB('SM_HubAthletic_StartMat')
    P.flat_top(mb, [(-60, -60), (60, -60), (60, 60), (-60, 60)], LIFT, 'Navy')
    P.flat_top(mb, [(-53, -53), (53, -53), (53, 53), (-53, 53)], 2 * LIFT, 'BluePanel')
    for i in range(3):  # chevrons pointing +X (towards step 1)
        x = -30 + i * 22
        for s in (-1, 1):
            P.flat_top(mb, [(x + 12, 0), (x - 3, s * 30), (x - 12, s * 30), (x + 3, 0)], 3 * LIFT, 'Yellow')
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
    made = [build_start_mat(),
            build_deck('SM_HubAthletic_Step1', 140, 140, 160, 1, faces=('-X', '-Y')),
            build_post(320, 2, 45.0),
            build_deck('SM_HubAthletic_Deck3', 120, 120, 480, 3, faces=('-X', '-Y'), ribs=(160, 320)),
            build_beam(4, 300.0, 30.0, 640.0),
            build_post(800, 5, 40.0),
            build_deck('SM_HubAthletic_Goal', 160, 160, 960, 6, faces=('-X', '-Y'), ribs=(200, 420, 640, 840), goal=True)]
    for ob, ucx in made:
        export(ob, ucx)
        tris = sum(len(p.vertices) - 2 for p in ob.data.polygons)
        print('[HubAthletic] exported %s tris=%d ucx=%d dims_cm=%s' % (ob.name, tris, len(ucx), [round(d * 100) for d in ob.dimensions]))
    bpy.ops.wm.save_as_mainfile(filepath=os.path.join(G.ROOT, 'Blend', 'HubAthletic.blend'))
    print('[HubAthletic] COMPLETE')


if __name__ == '__main__':
    main()
