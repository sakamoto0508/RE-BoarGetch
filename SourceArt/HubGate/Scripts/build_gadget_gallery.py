"""Gadget Lab galleries and pod shelves for L_GadgetLab_Redesign_ArtPass (Blender 5.x, background).
blender -b --factory-startup --python build_gadget_gallery.py

Visual-only meshes in UE world space (placed at the origin, no collision). The blockout pieces they replace keep their
collision (hidden in the level), so where the player can walk and stand does not change. Measured from the level:
  galleries  x -1000 .. 600, y +-(650 .. 1100), top z 150; front face y +-650, the entry deck's face x -1000 for
             |y| 400 .. 650; railings on both edges (z 150 .. 255)
  stairs     gallery stairs x 600 .. 850 (5 steps of 50 cm, tops 125 .. 25) over y +-(650 .. 1100);
             central stairs x -1000 .. -750 over y -400 .. 400, same steps
  pod bays   posts x -950 .. 550 every 300 (r 25 at 25 cm from the wall), z 150 .. 600, header z 600 .. 640 (80 deep);
             pods on 250 cm plates centred at x -800 .. 400, y +-986 (the two large ones on the north side at -960)
  pipes      yellow r 40 at 50 cm from the long walls, z 680; white r 25 at 28 cm, z 840 (removed: it crossed the
             clerestory)
  columns    round, r 45 at x -1000 and 1100, 10 cm from the long walls, full height, base r 65 up to z 60
SM_GadGallery  gallery fronts (navy kick with a neon line, white fascia with blue inset panels and vents, navy band
               with a neon line, yellow nosing), glass railings (navy curb, white posts, glass, yellow handrail with
               a neon line), stairs (white blocks, navy risers with a neon line, yellow nosings, pale treads) and a
               navy pad with a neon border under every pod.
SM_GadPodBay   pod alcoves (white posts with neon channels, frosted backlit back panels in navy frames, a hood with a
               downlight over each pod, the navy header with a neon line and label plates), the yellow pipe with
               navy flanges and wall brackets, and the two pairs of corner columns (white, navy base and capital,
               yellow collars, the neon header line wrapping round, neon strips facing the room).
Material slots: White, PanelWhite, Navy, NeonBlue, Yellow, BluePanel, Glass, Frost, CeilLight.
Writes FBX/SM_GadGallery.fbx, FBX/SM_GadPodBay.fbx, Blend/GadgetGallery.blend."""
import bpy, os, sys, math

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import build_gate as G
import build_walls as BW
import build_archive_room as AR

G.COLORS.update({'Glass': (0.70, 0.85, 1.0)})

GAL_X = (-1000.0, 600.0)
EDGE, WALL = 650.0, 1100.0
TOP = 150.0
DECK_EDGE = (400.0, 650.0)
POSTS = (-950.0, -650.0, -350.0, -50.0, 250.0, 550.0)
PODS = {1: [(-800, 986), (-500, 986), (-200, 986), (100, 986), (400, 986)],
        -1: [(-800, -986), (-500, -986), (-200, -986), (100, -960), (400, -960)]}
COLUMNS = (-1000.0, 1100.0)
COL_D = 10.0
PIPE_D, PIPE_Z, PIPE_R = 50.0, 680.0, 40.0


# ---------------------------------------------------------------- helpers
def solid(mb, x0, x1, y0, y1, z0, z1, side='White', top=None, front=None, front_dir='+x'):
    """Axis-aligned box with its own top and front (+x / -x / +y / -y) materials."""
    c = ((x0 + x1) / 2, (y0 + y1) / 2, (z0 + z1) / 2)
    faces = {'-z': [(x0, y0, z0), (x1, y0, z0), (x1, y1, z0), (x0, y1, z0)],
             '+z': [(x0, y0, z1), (x1, y0, z1), (x1, y1, z1), (x0, y1, z1)],
             '-x': [(x0, y0, z0), (x0, y1, z0), (x0, y1, z1), (x0, y0, z1)],
             '+x': [(x1, y0, z0), (x1, y1, z0), (x1, y1, z1), (x1, y0, z1)],
             '-y': [(x0, y0, z0), (x1, y0, z0), (x1, y0, z1), (x0, y0, z1)],
             '+y': [(x0, y1, z0), (x1, y1, z0), (x1, y1, z1), (x0, y1, z1)]}
    for k, pts in faces.items():
        m = side
        if k == '+z' and top:
            m = top
        elif k == front_dir and front:
            m = front
        mb.poly(pts, m, c)


def ring(n, r, cx=0.0, cy=0.0, rot=0.0):
    return [(cx + r * math.cos(2 * math.pi * k / n + rot), cy + r * math.sin(2 * math.pi * k / n + rot)) for k in range(n)]


def column(mb, c, r, z0, z1, mat, seg=20):
    AR.cyl(mb, c, r, z0, z1, mat, seg)


def pipe_x(mb, y, z, r, x0, x1, mat, caps=None, seg=16):
    prof = ring(seg, r)
    G.extrude(mb, prof, lambda u, a, b: (u, y + a, z + b), x0, x1, mat, caps)


# ---------------------------------------------------------------- gallery fronts
def fascia(W, a, b, modules=True):
    W.cbox(a, b, 0, 10, 0, 26, 'Navy', 3)
    W.box(a + 4, b - 4, 5, 7, 26, 30, 'NeonBlue')
    W.cbox(a, b, 0, 6, 30, 122, 'White', 2)
    if modules:
        n = max(1, round((b - a) / 200))
        w = (b - a) / n
        for i in range(n):
            u0, u1 = a + i * w + 14, a + (i + 1) * w - 14
            if n >= 3 and i % 4 == 2:
                BW.vent(W, u0 + 10, u1 - 10, 44, 108, 6)
            else:
                W.cbox(u0, u1, 6, 9, 44, 108, 'BluePanel', 3)
                W.cbox(u0 + 10, u0 + 40, 9, 10.5, 94, 100, 'Yellow', 1)
                W.cbox(u1 - 50, u1 - 10, 9, 10, 52, 56, 'NeonBlue', 0.8)
    W.cbox(a, b, 0, 10, 122, 144, 'Navy', 3)
    W.box(a + 4, b - 4, 9.6, 10.6, 131, 135, 'NeonBlue')
    W.cbox(a, b, 0, 12, 144, 152, 'Yellow', 2)


def gallery_fronts(mb):
    for s in (-1, 1):
        fascia(BW.Wall(mb, ('y', s * EDGE, -s)), GAL_X[0], GAL_X[1])
        a, b = sorted((s * DECK_EDGE[0], s * DECK_EDGE[1]))
        fascia(BW.Wall(mb, ('x', GAL_X[0], 1)), a, b, modules=False)


# ---------------------------------------------------------------- railings
def railing(mb, p0, p1):
    """Glass railing on the floor at z 150 from p0 to p1 (axis aligned), centred on the old rail line."""
    (x0, y0), (x1, y1) = p0, p1
    along_x = abs(x1 - x0) > abs(y1 - y0)
    L = abs(x1 - x0) if along_x else abs(y1 - y0)
    def box(u0, u1, h, z0, z1, mat):
        # u along the run (from p0), h half thickness across it
        if along_x:
            a, b = sorted((x0 + math.copysign(u0, x1 - x0), x0 + math.copysign(u1, x1 - x0)))
            G.box(mb, ((a + b) / 2, y0, (z0 + z1) / 2), (b - a, 2 * h, z1 - z0), mat)
        else:
            a, b = sorted((y0 + math.copysign(u0, y1 - y0), y0 + math.copysign(u1, y1 - y0)))
            G.box(mb, (x0, (a + b) / 2, (z0 + z1) / 2), (2 * h, b - a, z1 - z0), mat)
    box(0, L, 7, TOP, TOP + 10, 'Navy')
    n = max(1, round(L / 200))
    for i in range(n + 1):
        u = min(max(L * i / n, 5), L - 5)
        box(u - 5, u + 5, 5, TOP + 10, 246, 'White')
        box(u - 6, u + 6, 6, 236, 244, 'Navy')
    for i in range(n):
        box(L * i / n + 7, L * (i + 1) / n - 7, 1, TOP + 14, 236, 'Glass')
    box(0, L, 8, 246, 256, 'Yellow')
    box(0, L, 3, 243, 246, 'NeonBlue')


def railings(mb):
    for s in (-1, 1):
        railing(mb, (GAL_X[0], s * EDGE), (GAL_X[1], s * EDGE))
        railing(mb, (GAL_X[0], s * DECK_EDGE[0]), (GAL_X[0], s * EDGE))


# ---------------------------------------------------------------- stairs
def stairs(mb, x0, y0, y1):
    for k in range(5):
        a, b, top = x0 + 50 * k, x0 + 50 * (k + 1), 125.0 - 25 * k
        solid(mb, a, b, y0, y1, 0, top, 'White', 'PanelWhite', 'Navy', '+x')
        G.box(mb, (b - 4, (y0 + y1) / 2, top + 0.3), (8, y1 - y0 - 8, 0.6), 'Yellow')
        G.box(mb, (b + 0.4, (y0 + y1) / 2, top - 10), (0.8, y1 - y0 - 30, 4), 'NeonBlue')


def all_stairs(mb):
    for s in (-1, 1):
        ya, yb = sorted((s * EDGE, s * WALL))
        stairs(mb, GAL_X[1], ya, yb)
    stairs(mb, GAL_X[0], -400.0, 400.0)


# ---------------------------------------------------------------- pod pads
def pads(mb):
    for s in (-1, 1):
        for x, y in PODS[s]:
            G.box(mb, (x, y, TOP + 0.6), (240, 240, 1.2), 'Navy')
            for (cx, cy, sx, sy) in ((x, y - 104, 200, 4), (x, y + 104, 200, 4), (x - 104, y, 4, 200), (x + 104, y, 4, 200)):
                G.box(mb, (cx, cy, TOP + 1.4), (sx, sy, 0.6), 'NeonBlue')
            for dx in (-1, 1):
                for dy in (-1, 1):
                    G.box(mb, (x + dx * 108, y + dy * 108, TOP + 1.4), (14, 14, 0.6), 'Yellow')


def build_gallery():
    mb = G.MB('SM_GadGallery')
    gallery_fronts(mb)
    railings(mb)
    all_stairs(mb)
    pads(mb)
    return mb.finish()


# ---------------------------------------------------------------- pod bays
def post(W, u):
    W.prism(BW.chamfered(26, 54, 8, u), TOP, 600, 'White')
    W.prism(BW.chamfered(26, 54, 8, u, 5), TOP, TOP + 40, 'Navy')
    W.prism(BW.chamfered(26, 54, 8, u, 3), TOP + 40, TOP + 48, 'Yellow')
    W.cbox(u - 10, u + 10, 52, 56, 220, 540, 'Navy', 2)
    W.cbox(u - 4, u + 4, 56, 58, 230, 530, 'NeonBlue', 1)
    W.prism(BW.chamfered(26, 54, 8, u, 4), 566, 600, 'Navy')


def alcove(W, a, b, k):
    W.cbox(a, b, 0, 4, TOP, 600, 'PanelWhite', 1)
    fx0, fx1, fz0, fz1 = a + 22, b - 22, 196, 548
    W.cbox(fx0 - 10, fx1 + 10, 4, 10, fz0 - 10, fz1 + 10, 'Navy', 2)
    W.flat([(fx0, fz0), (fx1, fz0), (fx1, fz1), (fx0, fz1)], 10.4, 'Frost')
    for z in (fz0 + (fz1 - fz0) / 3, fz0 + 2 * (fz1 - fz0) / 3):
        W.box(fx0, fx1, 10.4, 11.4, z - 1.5, z + 1.5, 'Navy')
    W.cbox(a - 1, b + 1, 0, 82, 562, 600, 'Navy', 3)                          # hood (1 cm past the panel's sides)
    W.mb.face([W.p(a + 16, 18, 561.6), W.p(b - 16, 18, 561.6), W.p(b - 16, 70, 561.6), W.p(a + 16, 70, 561.6)],
              'CeilLight', (0, 0, -1))


def header(W):
    a, b = GAL_X[0], GAL_X[1]
    W.cbox(a, b, 0, 86, 600, 640, 'Navy', 4)
    W.box(a + 6, b - 6, 85.6, 86.6, 606, 610, 'NeonBlue')
    for k, (u0, u1) in enumerate(zip(POSTS[:-1], POSTS[1:])):
        c = (u0 + u1) / 2
        W.cbox(c - 70, c + 70, 86, 89, 614, 634, 'White', 2)
        W.cbox(c - 66, c - 50, 89, 90.5, 618, 630, 'Yellow', 1)
        for j in range(k + 1):  # bay number as dots
            u = c - 38 + j * 12
            W.cbox(u - 4, u + 4, 89, 90.5, 620, 628, 'NeonBlue', 1)
        W.cbox(c + 10, c + 62, 89, 90, 621, 627, 'Navy', 1)


def pod_bays(mb):
    for s in (-1, 1):
        W = BW.Wall(mb, ('y', s * WALL, -s))
        for k, (u0, u1) in enumerate(zip(POSTS[:-1], POSTS[1:])):
            alcove(W, u0 + 26, u1 - 26, k)
        for u in POSTS:
            post(W, u)
        header(W)


def pipes(mb):
    for s in (-1, 1):
        y = s * (WALL - PIPE_D)
        W = BW.Wall(mb, ('y', s * WALL, -s))
        cuts = [-1500.0] + [-1350.0 + 300 * k for k in range(10)] + [1500.0]
        for k in range(len(cuts) - 1):
            pipe_x(mb, y, PIPE_Z, PIPE_R, cuts[k], cuts[k + 1], 'Yellow')
        for x in cuts[1:-1]:
            pipe_x(mb, y, PIPE_Z, PIPE_R + 6, x - 7, x + 7, 'Navy', 'Navy')
            pipe_x(mb, y, PIPE_Z, PIPE_R + 6.6, x - 2, x + 2, 'NeonBlue')
            W.cbox(x - 9, x + 9, 0, 14, PIPE_Z - 50, PIPE_Z + 50, 'Navy', 2)


def columns(mb):
    for s in (-1, 1):
        for x in COLUMNS:
            c = (x, s * (WALL - COL_D))
            column(mb, c, 48, 0, 1099, 'White')
            column(mb, c, 68, 0, 64, 'Navy')
            column(mb, c, 56, 64, 72, 'Yellow')
            column(mb, c, 53, 600, 640, 'Navy')
            column(mb, c, 53.8, 617, 623, 'NeonBlue')
            column(mb, c, 53, 1000, 1014, 'Yellow')
            column(mb, c, 56, 1018, 1099, 'Navy')
            # neon strip facing the room
            y = c[1] - s * 48
            for z0, z1 in ((200, 570), (740, 990)):
                G.box(mb, (x, y - s * 1.5, (z0 + z1) / 2), (12, 4, z1 - z0), 'Navy')
                G.box(mb, (x, y - s * 3.8, (z0 + z1) / 2), (5, 1, z1 - z0 - 16), 'NeonBlue')


def build_podbay():
    mb = G.MB('SM_GadPodBay')
    pod_bays(mb)
    pipes(mb)
    columns(mb)
    return mb.finish()


def main():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    G.setup_render()
    for ob in (build_gallery(), build_podbay()):
        G.export_fbx(ob)
        tris = sum(len(p.vertices) - 2 for p in ob.data.polygons)
        print('[GadGallery] exported %s tris=%d mats=%s dims_cm=%s' % (ob.name, tris, [m.name for m in ob.data.materials],
              [round(d * 100) for d in ob.dimensions]))
    bpy.ops.wm.save_as_mainfile(filepath=os.path.join(G.ROOT, 'Blend', 'GadgetGallery.blend'))
    print('[GadGallery] COMPLETE')


if __name__ == '__main__':
    main()
