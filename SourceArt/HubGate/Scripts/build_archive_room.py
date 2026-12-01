"""Archive room shell for L_Archive_Redesign_ArtPass (Blender 5.x, background).
blender -b --factory-startup --python build_archive_room.py

Visual-only meshes in UE world space (placed at the origin, no collision). The blockout's walls and ceilings keep
their collision and stay visible behind these as closed backing; every new face sits at least 1 cm in front of them.
Measured from the level:
  nave   x -780 .. -20, y +-950, ceiling underside z 700 (walls N y -950, S y +950, W x -780)
  arch   proscenium x -20 .. 20: opening to the apse z 0 .. 530, lintel 530 .. 700 (nave side), header up to 1000
  apse   half 24-gon around (0, 0): 12 facets, apothem 950, facet i at angle -82.5 + 15 i deg, ceiling z 1000,
         the ramp and its rails run along the facets up to z 246 and r ~930; the old oculus sits at (440, 0)
SM_ArchWall     nave walls (pilasters, skirting, white panels, two archive screens, yellow band, fascia, cornice),
                the return-portal surround on the west wall, the proscenium (pillars, lintel bands, soffit) and the
                apse facets (navy pilasters with neon channels at the joints, archive cabinets lit from behind with
                shelves of data cartridges on every other facet, white panels with label plates on the rest).
SM_ArchCeiling  nave: white panel grid, navy seams, three chamfered beams, luminous modules in navy frames;
                apse: radial ribs from a halo around the oculus (luminous ring, navy rim with a neon ring, centre hub)
                to every facet joint, white panels and a ring of luminous coffers.
SM_ArchFloorTrim  navy floor border with a neon line along the nave walls.
Material slots: White, PanelWhite, Navy, NeonBlue, Yellow, BluePanel, Frost, CeilLight, ScreenUI.
Writes FBX/SM_ArchWall.fbx, FBX/SM_ArchCeiling.fbx, FBX/SM_ArchFloorTrim.fbx, Blend/ArchiveRoom.blend."""
import bpy, os, sys, math

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import build_gate as G
import build_walls as BW

G.COLORS.update({'Frost': (0.62, 0.80, 1.0), 'CeilLight': (0.96, 0.98, 1.0)})

NAVE_X = (-780.0, -20.0)
NAVE_Y = 950.0
NAVE_TOP = 700.0
OPEN_TOP, HEADER_TOP = 530.0, 1000.0
APOTHEM, HALF = 950.0, 950.0 * math.tan(math.radians(7.5))
VERT_R = 950.0 / math.cos(math.radians(7.5))
OCULUS = (440.0, 0.0)
PORTAL_HALF = 370.0
CABINETS = {1, 3, 5, 6, 8, 10}  # mirror pairs i <-> 11 - i; the end facets stay clear of the arch pillars
CARTS = ['BluePanel', 'White', 'Yellow', 'BluePanel', 'Navy', 'White', 'BluePanel', 'Yellow', 'White']


class Facet(BW.Wall):
    """Wall on an arbitrary vertical plane: origin o (u = 0, d = 0), unit tangent t, unit inward normal n."""

    def __init__(self, mb, o, t, n):
        self.mb, self.o, self.t, self.n = mb, o, t, n

    def p(self, u, d, z):
        return (self.o[0] + self.t[0] * u + self.n[0] * d, self.o[1] + self.t[1] * u + self.n[1] * d, z)


def facet(mb, i):
    a = math.radians(-82.5 + 15 * i)
    return Facet(mb, (APOTHEM * math.cos(a), APOTHEM * math.sin(a)), (-math.sin(a), math.cos(a)), (-math.cos(a), -math.sin(a)))


def joint(mb, k):
    a = math.radians(-90 + 15 * k)
    return Facet(mb, (VERT_R * math.cos(a), VERT_R * math.sin(a)), (-math.sin(a), math.cos(a)), (-math.cos(a), -math.sin(a)))


# ---------------------------------------------------------------- shared wall pieces
def band_stack(W, a, b, band, fascia_top, top, label=False):
    """Yellow band, white fascia with a navy seam and a neon line, navy cornice up to the ceiling."""
    W.cbox(a, b, 0, 12, band, band + 15, 'Yellow', 3)
    W.cbox(a, b, 0, 8, band + 19, fascia_top, 'PanelWhite', 3)
    W.box(a + 8, b - 8, 7.6, 8.4, band + 30, band + 34, 'NeonBlue')
    W.cbox(a, b, 0, 20, fascia_top, top - 1, 'Navy', 3)
    if label:
        c = (a + b) / 2
        mid = (band + 40 + fascia_top) / 2
        W.cbox(c - 70, c + 70, 8, 11, mid - 18, mid + 18, 'BluePanel', 2)
        for j, m in enumerate(('NeonBlue', 'NeonBlue', 'Yellow')):
            u = c + 18 + j * 16
            W.cbox(u - 5, u + 5, 11, 13, mid - 5, mid + 5, m, 1)
        W.cbox(c - 60, c - 8, 11, 12, mid - 8, mid + 8, 'White', 1)


def kick(W, a, b):
    W.cbox(a, b, 0, 12, 0, 24, 'Navy', 3)
    W.box(a + 4, b - 4, 6, 8, 24, 28, 'NeonBlue')
    W.cbox(a, b, 0, 6, 28, 36, 'White', 1.5)


def screen(W, c, z0, z1, hw):
    """Wall screen: navy back plate, white shell, navy bezel, ScreenUI face and a boar record read-out."""
    W.cbox(c - hw - 18, c + hw + 18, 0, 12, z0 - 18, z1 + 18, 'White', 6)
    W.cbox(c - hw - 8, c + hw + 8, 12, 18, z0 - 8, z1 + 8, 'Navy', 3)
    d = 18.4
    W.flat([(c - hw, z0), (c + hw, z0), (c + hw, z1), (c - hw, z1)], d, 'ScreenUI')
    hx, hz = c - hw * 0.45, (z0 + z1) / 2 + 20
    # the record's subject: the whole boar in side view, snout to the left
    G.boar_icon(lambda pts, mat, layer: W.flat([(hx + u, hz + v) for u, v in pts], d + 0.3 + 0.1 * layer, mat), 0.65,
                {'body': 'NeonBlue', 'snout': 'PanelWhite', 'ear': 'Navy', 'eye': 'Navy', 'nostril': 'Navy', 'tusk': 'Yellow'})
    W.flat([(c - hw + 20, z0 + 26), (c - 10, z0 + 26), (c - 10, z0 + 31), (c - hw + 20, z0 + 31)], d + 0.3, 'NeonBlue')
    W.flat([(c - hw + 20, z0 + 26), (c - hw + 80, z0 + 26), (c - hw + 80, z0 + 31), (c - hw + 20, z0 + 31)], d + 0.5, 'Yellow')
    for j, h in enumerate((50, 80, 64, 104, 88)):
        x = c + 20 + j * (hw - 30) / 5
        W.flat([(x, z0 + 26), (x + 10, z0 + 26), (x + 10, z0 + 26 + h), (x, z0 + 26 + h)], d + 0.3, 'NeonBlue')
    for j, w in enumerate((70, 44, 56)):
        z = z1 - 22 - j * 12
        W.flat([(c + 20, z), (c + 20 + w, z), (c + 20 + w, z + 5), (c + 20, z + 5)], d + 0.3, 'NeonBlue')
    W.cbox(c + hw - 70, c + hw - 10, 18, 19.5, z0 - 6, z0 - 2, 'Yellow', 0.8)


def tall_panel(W, u0, u1, z0, z1, plate=True):
    W.cbox(u0, u1, 0, 8, z0, z1, 'PanelWhite', 4)
    zs = z0 + (z1 - z0) * 0.62
    W.box(u0 + 12, u1 - 12, 7.6, 8.4, zs - 3, zs + 3, 'Navy')
    for u in (u0 + 16, u1 - 16):
        for z in (z0 + 16, z1 - 16):
            W.cbox(u - 4, u + 4, 7.5, 9.5, z - 4, z + 4, 'Navy', 1)
    if plate:
        c = (u0 + u1) / 2
        W.cbox(c - 50, c + 50, 8, 10, zs + 30, zs + 66, 'BluePanel', 2)
        W.cbox(c - 42, c - 30, 10, 11.5, zs + 42, zs + 54, 'Yellow', 1)
        W.cbox(c - 22, c + 40, 10, 11, zs + 44, zs + 52, 'White', 1)


# ---------------------------------------------------------------- nave
def nave_pilaster(W, u, hw=30, d=30):
    W.prism(BW.chamfered(hw, d, 8, u), 0, NAVE_TOP - 1, 'White')
    W.prism(BW.chamfered(hw, d, 10, u, 5), 0, 110, 'Navy')
    W.prism(BW.chamfered(hw, d, 8, u, 3), 110, 120, 'Yellow')
    W.cbox(u - 12, u + 12, d - 3, d + 1, 180, 490, 'Navy', 2)
    W.cbox(u - 5, u + 5, d + 1, d + 3, 194, 476, 'NeonBlue', 1)
    W.prism(BW.chamfered(hw, d, 8, u, 5), 520, 535, 'Yellow')
    W.prism(BW.chamfered(hw, d, 8, u, 4), 640, NAVE_TOP - 1, 'Navy')


def nave_bay(W, a, b, kind):
    kick(W, a, b)
    if kind == 'screen':
        screen(W, (a + b) / 2, 220, 430, (b - a) / 2 - 50)
        W.cbox(a + 10, b - 10, 0, 8, 60, 170, 'PanelWhite', 3)
        vent_u = (a + b) / 2
        BW.vent(W, vent_u - 80, vent_u + 80, 76, 156, 8)
    else:
        span = (b - a - 20) / 2
        tall_panel(W, a + 6, a + 6 + span, 50, 500, plate=True)
        tall_panel(W, b - 6 - span, b - 6, 50, 500, plate=False)
    band_stack(W, a, b, 520, 675, NAVE_TOP, label=(kind != 'screen'))


def nave_walls(mb):
    for plane in (('y', -NAVE_Y, 1), ('y', NAVE_Y, -1)):
        W = BW.Wall(mb, plane)
        nave_pilaster(W, -760, 20)
        nave_pilaster(W, -400)
        nave_bay(W, -740, -430, 'screen')
        nave_bay(W, -370, -50, 'panels')
    W = BW.Wall(mb, ('x', NAVE_X[0], 1))
    for s in (-1, 1):
        nave_pilaster(W, s * PORTAL_HALF)
        a, b = sorted((s * 930, s * (PORTAL_HALF + 30)))
        kick(W, a, b)
        span = (b - a - 20) / 2
        tall_panel(W, a + 6, a + 6 + span, 50, 500, plate=(s < 0))
        tall_panel(W, b - 6 - span, b - 6, 50, 500, plate=(s > 0))
        band_stack(W, a, b, 520, 675, NAVE_TOP, label=False)
    portal_surround(W)


def portal_surround(W):
    """Frame around the return portal (centre y 0): navy jambs and head with a neon inner line, a blue backdrop with
    a grid, a white sign plate with yellow tabs above."""
    h, top = PORTAL_HALF - 30, 590
    W.flat([(-h, 30), (h, 30), (h, top - 30), (-h, top - 30)], 1.5, 'BluePanel')
    for k in range(1, 6):
        u = -h + k * (2 * h) / 6
        W.box(u - 1.5, u + 1.5, 1.6, 2.2, 30, top - 30, 'Navy')
    for z in (180, 330, 480):
        W.box(-h, h, 1.6, 2.2, z - 1.5, z + 1.5, 'Navy')
    for s in (-1, 1):
        W.cbox(s * h - 22 if s > 0 else -h - 8, s * h + 8 if s > 0 else -h + 22, 0, 22, 0, top, 'Navy', 4)
        W.box(s * h - (5 if s > 0 else -1), s * h - (1 if s > 0 else -5), 22, 24, 40, top - 40, 'NeonBlue')
    W.cbox(-h - 8, h + 8, 0, 22, top - 30, top, 'Navy', 4)
    W.box(-h + 20, h - 20, 22, 24, top - 26, top - 22, 'NeonBlue')
    W.cbox(-h - 8, h + 8, 0, 10, 0, 30, 'Navy', 3)
    W.cbox(-h - 8, h + 8, 0, 8, top + 4, 671, 'PanelWhite', 3)
    W.cbox(-h - 8, h + 8, 0, 20, 675, NAVE_TOP - 1, 'Navy', 3)
    W.cbox(-170, 170, 8, 14, 608, 666, 'White', 3)
    W.cbox(-150, 150, 14, 16, 622, 652, 'BluePanel', 2)
    for s in (-1, 1):
        W.cbox(s * 170 - (30 if s > 0 else -0), s * 170 + (0 if s > 0 else 30), 14, 17, 608, 618, 'Yellow', 1.5)


# ---------------------------------------------------------------- proscenium
def proscenium(mb):
    for s in (-1, 1):  # pillars framing the opening, against the nave side walls
        y0, y1 = (-NAVE_Y, -NAVE_Y + 30) if s < 0 else (NAVE_Y - 30, NAVE_Y)
        G.box(mb, (0, (y0 + y1) / 2, OPEN_TOP / 2), (90, y1 - y0, OPEN_TOP - 1), 'White')
        G.box(mb, (0, (y0 + y1) / 2 - s * 2, 60), (100, y1 - y0 + 4, 120), 'Navy')
        G.box(mb, (0, (y0 + y1) / 2 - s * 2, 125), (100, y1 - y0 + 4, 10), 'Yellow')
        G.box(mb, (0, (y0 + y1) / 2 - s * 1, 340), (20, y1 - y0 + 3, 380), 'NeonBlue')
    Wn = BW.Wall(mb, ('x', -20, -1))  # lintel, nave side
    Wn.cbox(-NAVE_Y + 30, NAVE_Y - 30, 0, 14, OPEN_TOP + 1, OPEN_TOP + 32, 'Navy', 3)
    Wn.box(-NAVE_Y + 40, NAVE_Y - 40, 14, 16, OPEN_TOP + 6, OPEN_TOP + 12, 'NeonBlue')
    Wn.cbox(-NAVE_Y + 30, NAVE_Y - 30, 0, 8, OPEN_TOP + 36, 672, 'PanelWhite', 3)
    Wn.cbox(-260, 260, 8, 11, 572, 636, 'BluePanel', 3)
    for j in range(6):  # stylised lettering bars on the sign
        u = -200 + j * 70
        Wn.cbox(u - 22, u + 22, 11, 12.5, 592, 616, 'White', 1)
    for s in (-1, 1):
        Wn.cbox(s * 260 - (40 if s > 0 else 0), s * 260 + (0 if s > 0 else 40), 11, 13, 572, 582, 'Yellow', 1.5)
    Wn.cbox(-NAVE_Y + 30, NAVE_Y - 30, 0, 20, 675, NAVE_TOP - 1, 'Navy', 3)
    Wa = BW.Wall(mb, ('x', 20, 1))  # lintel + header, apse side
    Wa.cbox(-NAVE_Y + 30, NAVE_Y - 30, 0, 14, OPEN_TOP + 1, OPEN_TOP + 32, 'Navy', 3)
    Wa.box(-NAVE_Y + 40, NAVE_Y - 40, 14, 16, OPEN_TOP + 6, OPEN_TOP + 12, 'NeonBlue')
    n = 6
    w = (2 * NAVE_Y - 60) / n
    for j in range(n):
        u0 = -NAVE_Y + 30 + j * w
        tall_panel(Wa, u0 + 6, u0 + w - 6, 580, 850, plate=(j in (1, 4)))
    band_stack(Wa, -NAVE_Y + 30, NAVE_Y - 30, 860, 975, HEADER_TOP, label=True)
    # soffit of the opening
    G.box(mb, (0, 0, OPEN_TOP - 3), (44, 2 * NAVE_Y - 60, 6), 'Navy')
    G.box(mb, (0, 0, OPEN_TOP - 6.5), (8, 2 * NAVE_Y - 100, 1), 'NeonBlue')


# ---------------------------------------------------------------- apse
def cabinet(W, a, b, z0, z1):
    """Archive cabinet: navy frame, frosted back glowing from behind, white shelves holding data cartridges."""
    d = 26
    W.cbox(a, b, 0, d, z0, z0 + 22, 'Navy', 4)
    W.cbox(a, b, 0, d, z1 - 22, z1, 'Navy', 4)
    W.cbox(a, a + 16, 0, d, z0 + 22, z1 - 22, 'Navy', 3)
    W.cbox(b - 16, b, 0, d, z0 + 22, z1 - 22, 'Navy', 3)
    W.flat([(a + 16, z0 + 22), (b - 16, z0 + 22), (b - 16, z1 - 22), (a + 16, z1 - 22)], 2, 'Frost')
    shelves = 3
    step = (z1 - z0 - 44) / shelves
    for s in range(shelves):
        zb = z0 + 22 + s * step
        if s:
            W.cbox(a + 16, b - 16, 2, d - 4, zb - 3, zb + 3, 'White', 1)
        u = a + 26
        k = 0
        while u + 14 < b - 26:
            h = step * (0.55 + 0.25 * ((k * 7 + s * 3) % 4) / 3)
            m = CARTS[(k + s * 4 + int(a)) % len(CARTS)]
            W.cbox(u, u + 13, 4, d - 8, zb + 3, zb + 3 + h, m, 1.5)
            if m in ('BluePanel', 'Navy'):
                W.box(u + 3, u + 10, d - 8, d - 7.5, zb + 3 + h - 14, zb + 3 + h - 10, 'NeonBlue')
            u += 17 + (6 if k % 4 == 3 else 0)
            k += 1
    W.cbox((a + b) / 2 - 40, (a + b) / 2 + 40, d, d + 2, z0 + 4, z0 + 16, 'Yellow', 1.5)


def apse(mb):
    for i in range(12):
        W = facet(mb, i)
        a, b = -HALF + 22, HALF - 22
        W.cbox(a, b, 0, 6, 0, 250, 'PanelWhite', 3)
        W.box(a + 10, b - 10, 5.6, 6.4, 120, 124, 'Navy')
        W.cbox(a, b, 0, 9, 250, 262, 'Navy', 2)
        if i in CABINETS:
            W.cbox(a, b, 0, 6, 266, 360, 'PanelWhite', 2)
            cabinet(W, a + 4, b - 4, 380, 830)
        else:
            tall_panel(W, a + 4, b - 4, 270, 830, plate=True)
        band_stack(W, -HALF - 2, HALF + 2, 860, 975, HEADER_TOP, label=(i not in CABINETS))
    for k in range(1, 12):
        J = joint(mb, k)
        J.prism(BW.chamfered(14, 10, 3), 0, 262, 'Navy')
        J.prism(BW.chamfered(20, 36, 8), 262, HEADER_TOP - 1, 'White')
        J.prism(BW.chamfered(20, 36, 8, 0, 4), 262, 300, 'Navy')
        J.prism(BW.chamfered(20, 36, 8, 0, 3), 300, 310, 'Yellow')
        J.cbox(-10, 10, 34, 38, 330, 840, 'Navy', 2)
        J.cbox(-4, 4, 38, 40, 342, 828, 'NeonBlue', 1)
        J.prism(BW.chamfered(20, 36, 8, 0, 5), 860, 875, 'Yellow')
        J.prism(BW.chamfered(20, 36, 8, 0, 4), 930, HEADER_TOP - 1, 'Navy')


def build_wall():
    mb = G.MB('SM_ArchWall')
    nave_walls(mb)
    proscenium(mb)
    apse(mb)
    ob = mb.finish()
    BW.screen_uvs(ob)
    return ob


# ---------------------------------------------------------------- ceilings
DOWN = (0, 0, -1)


def down(mb, pts, z, mat):
    mb.face([(p[0], p[1], z) for p in pts], mat, DOWN)


def nave_ceiling(mb):
    z = NAVE_TOP
    XE = [-780, -590, -400, -210, -20]
    YE = [-950 + 237.5 * j for j in range(9)]
    down(mb, [(-780, -950), (-20, -950), (-20, 950), (-780, 950)], z - 1, 'Navy')
    for i in range(4):
        for j in range(8):
            x0, x1, y0, y1 = XE[i], XE[i + 1], YE[j], YE[j + 1]
            down(mb, [(x0 + 2, y0 + 2), (x1 - 2, y0 + 2), (x1 - 2, y1 - 2), (x0 + 2, y1 - 2)], z - 2, 'White')
    for i in range(4):  # luminous strip down the middle of every bay, plus a square module to each side
        x0, x1 = XE[i] + 30, XE[i + 1] - 30
        for y0, y1 in ((-205, -4), (4, 205)):
            G.box(mb, ((x0 + x1) / 2, (y0 + y1) / 2, z - 9), (x1 - x0, y1 - y0, 14), 'Navy')
            down(mb, [(x0 + 7, y0 + 7), (x1 - 7, y0 + 7), (x1 - 7, y1 - 7), (x0 + 7, y1 - 7)], z - 16.3, 'CeilLight')
        for yc in (-593.75, 593.75):
            cx = (XE[i] + XE[i + 1]) / 2
            G.box(mb, (cx, yc, z - 9), (110, 110, 14), 'Navy')
            down(mb, [(cx - 48, yc - 48), (cx + 48, yc - 48), (cx + 48, yc + 48), (cx - 48, yc + 48)], z - 16.3, 'CeilLight')
    prof = [(-16, 0), (16, 0), (16, -20), (8, -28), (-8, -28), (-16, -20)]
    for x in XE[1:-1]:  # beams across the nave: white, navy underside with a neon line, yellow end collars
        P = lambda u, a, b, x=x: (x + a, u, z - 2 + b)
        G.extrude(mb, prof, P, -NAVE_Y + 2, NAVE_Y - 2, ['White', 'White', 'White', 'Navy', 'White', 'White'], 'White')
        G.box(mb, (x, 0, z - 30.6), (4, 2 * NAVE_Y - 60, 1), 'NeonBlue')
        for s in (-1, 1):
            G.box(mb, (x, s * (NAVE_Y - 30), z - 16), (38, 28, 30), 'Yellow')


def ray_point(c, v, r):
    dx, dy = v[0] - c[0], v[1] - c[1]
    L = math.hypot(dx, dy)
    return (c[0] + dx / L * r, c[1] + dy / L * r)


def lerp(p, q, t):
    return (p[0] + (q[0] - p[0]) * t, p[1] + (q[1] - p[1]) * t)


def apse_ceiling(mb):
    z = HEADER_TOP
    C = OCULUS
    verts = [(VERT_R * math.cos(math.radians(-90 + 15 * k)), VERT_R * math.sin(math.radians(-90 + 15 * k))) for k in range(13)]
    verts[0], verts[12] = (21, -VERT_R + 1), (21, VERT_R - 1)
    back = [(21, 479), (21, 0), (21, -479)]
    bound = verts + back  # closed loop around the apse ceiling
    R_IN = 255
    n = len(bound)
    for k in range(n):
        a, b = bound[k], bound[(k + 1) % n]
        pa, pb = ray_point(C, a, R_IN), ray_point(C, b, R_IN)
        down(mb, [pa, a, b, pb], z - 2, 'White')
        if k < 12:  # luminous coffer in the facet wedges
            q = [lerp(lerp(pa, a, 0.42), lerp(pb, b, 0.42), 0.18), lerp(lerp(pa, a, 0.42), lerp(pb, b, 0.42), 0.82),
                 lerp(lerp(pa, a, 0.70), lerp(pb, b, 0.70), 0.82), lerp(lerp(pa, a, 0.70), lerp(pb, b, 0.70), 0.18)]
            G.hexa(mb, [(p[0], p[1], z - 14) for p in q], [(p[0], p[1], z - 2.5) for p in q], 'Navy')
            ctr = (sum(p[0] for p in q) / 4, sum(p[1] for p in q) / 4)
            down(mb, [lerp(ctr, p, 0.85) for p in q], z - 14.3, 'CeilLight')
    for v in bound:  # ribs from the halo rim to the facet joints
        pa, pb = ray_point(C, v, R_IN - 5), v
        dx, dy = pb[0] - pa[0], pb[1] - pa[1]
        L = math.hypot(dx, dy)
        nx, ny = -dy / L * 12, dx / L * 12
        bot = [(pa[0] + nx, pa[1] + ny, z - 26), (pb[0] + nx, pb[1] + ny, z - 26), (pb[0] - nx, pb[1] - ny, z - 26), (pa[0] - nx, pa[1] - ny, z - 26)]
        G.hexa(mb, bot, [(p[0], p[1], z - 2.5) for p in bot], 'Navy', None)
    seg = 48
    for k in range(seg):  # halo: navy rim with a neon ring, luminous ring, white deck and a hub
        t0, t1 = 2 * math.pi * k / seg, 2 * math.pi * (k + 1) / seg
        P = lambda r, t: (C[0] + r * math.cos(t), C[1] + r * math.sin(t))
        bot = [P(212, t0), P(258, t0), P(258, t1), P(212, t1)]
        G.hexa(mb, [(p[0], p[1], z - 30) for p in bot], [(p[0], p[1], z - 2.5) for p in bot], 'Navy')
        down(mb, [P(228, t0), P(242, t0), P(242, t1), P(228, t1)], z - 30.4, 'NeonBlue')
        down(mb, [P(165, t0), P(212, t0), P(212, t1), P(165, t1)], z - 4, 'CeilLight')
        down(mb, [P(0, t0), P(165, t0), P(165, t1)], z - 3, 'PanelWhite')
    cyl(mb, C, 52, z - 70, z - 3.5, 'White')
    cyl(mb, C, 56, z - 46, z - 38, 'Yellow')
    down(mb, [(C[0] + 30 * math.cos(2 * math.pi * k / 24), C[1] + 30 * math.sin(2 * math.pi * k / 24)) for k in range(24)], z - 70.4, 'NeonBlue')


def cyl(mb, c, r, z0, z1, mat, seg=24):
    ring = [(c[0] + r * math.cos(2 * math.pi * k / seg), c[1] + r * math.sin(2 * math.pi * k / seg)) for k in range(seg)]
    mid = (c[0], c[1], (z0 + z1) / 2)
    mb.poly([(p[0], p[1], z0) for p in ring], mat, mid)
    mb.poly([(p[0], p[1], z1) for p in ring], mat, mid)
    for k in range(seg):
        a, b = ring[k], ring[(k + 1) % seg]
        mb.poly([(a[0], a[1], z0), (b[0], b[1], z0), (b[0], b[1], z1), (a[0], a[1], z1)], mat, mid)


def build_ceiling():
    mb = G.MB('SM_ArchCeiling')
    nave_ceiling(mb)
    apse_ceiling(mb)
    return mb.finish()


def build_floor_trim():
    mb = G.MB('SM_ArchFloorTrim')
    x0, x1 = NAVE_X[0] + 12, -45
    runs = [(x0, x1, -NAVE_Y + 12, -NAVE_Y + 36), (x0, x1, NAVE_Y - 36, NAVE_Y - 12),
            (x0, x0 + 24, -NAVE_Y + 12, -PORTAL_HALF - 10), (x0, x0 + 24, PORTAL_HALF + 10, NAVE_Y - 12)]
    for a0, a1, b0, b1 in runs:
        G.box(mb, ((a0 + a1) / 2, (b0 + b1) / 2, 0.6), (a1 - a0, b1 - b0, 1.2), 'Navy')
    for a0, a1, b0, b1 in ((x0 + 30, x1, -NAVE_Y + 40, -NAVE_Y + 44), (x0 + 30, x1, NAVE_Y - 44, NAVE_Y - 40),
                           (x0 + 28, x0 + 32, -NAVE_Y + 44, -PORTAL_HALF - 10), (x0 + 28, x0 + 32, PORTAL_HALF + 10, NAVE_Y - 44)):
        G.box(mb, ((a0 + a1) / 2, (b0 + b1) / 2, 0.4), (a1 - a0, b1 - b0, 0.8), 'NeonBlue')
    return mb.finish()


def main():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    G.setup_render()
    for ob in (build_wall(), build_ceiling(), build_floor_trim()):
        G.export_fbx(ob)
        tris = sum(len(p.vertices) - 2 for p in ob.data.polygons)
        print('[ArchRoom] exported %s tris=%d mats=%s dims_cm=%s' % (ob.name, tris, [m.name for m in ob.data.materials],
              [round(d * 100) for d in ob.dimensions]))
    bpy.ops.wm.save_as_mainfile(filepath=os.path.join(G.ROOT, 'Blend', 'ArchiveRoom.blend'))
    print('[ArchRoom] COMPLETE')


if __name__ == '__main__':
    main()
