"""Boar Radar test hall art meshes (Blender 5.x, background).
blender -b --factory-startup --python build_radartest.py

Visual-only meshes in UE world space (placed at the origin with no collision). The blockout boxes from
ue_build_level.py keep the collision hidden underneath, so where the player and the boar can go never changes.
Everything is measured from rt_layout.py. Reuses the Hub / Gadget Lab art kit (HubGate/Scripts) so the hall reads as
part of the same research facility: white panels, navy structure, yellow joints and caution marks, neon / cyan lines.
  SM_RadarTest_Room       four walls: navy kick with a neon line, white panels between navy posts, a navy mid band
                          with a yellow joint strip, upper white band with a neon line, navy cornice. The back wall
                          leaves the return portal clear; the portal stands on a raised deck (tiled top, navy fascia,
                          yellow / navy hazard edge) with stairs down into the hall. Nothing stands more than 12 cm
                          off a wall (the wall props stand 14 cm off it).
  SM_RadarTest_Ceiling    white tiles on a navy backing, three beams with neon lines, light modules over every
                          ceiling rect light.
  SM_RadarTest_Covers     A: analyzer bank (navy plinth, white chamfered body, waveform monitors on both faces,
                          vents, navy cap with yellow corner tabs). B: radar calibration bay (two specimen capsules with glass
                          tubes, navy ribs, a cyan core and neon coils on a vented plinth; chamfered corner posts,
                          guard rails, a centre console with radar sweep screens, a ducted top housing). C: back-to-back server racks (navy cabinets,
                          white frames, LED rows, vents). Each stays inside its blockout box (within 2 cm).
  SM_RadarTest_FloorTrim  navy border with a neon line round the hall, yellow / navy hazard frame round the test cage,
                          neon start ring on the portal deck, yellow caution corners round each cover.
Material slots: White, PanelWhite, Navy, NeonBlue, Cyan, Yellow, BluePanel, Glass, CeilLight, ScreenUI, Floor.
Writes FBX/SM_RadarTest_*.fbx and Blend/RadarTest.blend."""
import bpy, math, os, sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
KIT = os.path.join(os.path.dirname(ROOT), 'HubGate', 'Scripts')
sys.path.insert(0, KIT)
sys.path.insert(0, HERE)
import build_gate as G
import build_walls as BW
import build_archive_room as AR
from build_gadget_gallery import solid
import rt_layout as L

G.COLORS.update({'Floor': (0.85, 0.88, 0.92), 'PanelWhite': (0.82, 0.86, 0.92), 'BluePanel': (0.08, 0.3, 0.75), 'Cyan': (0.1, 0.9, 1.0),
                 'Glass': (0.6, 0.85, 1.0), 'CeilLight': (1, 1, 1), 'ScreenUI': (0.05, 0.2, 0.35)})

X0, X1, Y0, Y1, CEIL = L.X0, L.X1, L.Y0, L.Y1, L.CEIL
PORTAL_HALF = 330.0
# Faces laid over other faces (floor trim over the floor, a hazard bar over its band, a band round a box) sit at
# least this far apart: 2-4 mm gaps fought each other in the depth buffer at a distance and flickered.
LIFT = 1.0
MID_Z = (560.0, 600.0)


# ---------------------------------------------------------------- walls
def kick(W, a, b):
    W.cbox(a, b, 0, 12, 0, 24, 'Navy', 3)
    W.box(a + 4, b - 4, 6, 8, 24, 28, 'NeonBlue')
    W.cbox(a, b, 0, 6, 28, 36, 'White', 1.5)


def post(W, u):
    W.cbox(u - 18, u + 18, 0, 12, 36, MID_Z[0], 'Navy', 3)
    W.cbox(u - 4, u + 4, 12, 12.6, 120, MID_Z[0] - 60, 'NeonBlue', 1)
    W.cbox(u - 20, u + 20, 0, 12, 60, 72, 'Yellow', 2)


def bands(W, a, b):
    W.cbox(a, b, 0, 12, MID_Z[0], MID_Z[1], 'Navy', 3)
    W.box(a + 6, b - 6, 11.6, 12.4, 578, 582, 'NeonBlue')
    W.cbox(a, b, 0, 8, 600, 610, 'Yellow', 2)
    W.cbox(a, b, 0, 6, 614, 760, 'PanelWhite', 2)
    W.box(a + 4, b - 4, 5.6, 6.4, 680, 684, 'NeonBlue')
    W.cbox(a, b, 0, 12, 764, CEIL - 1, 'Navy', 3)


def panel_run(W, a, b, step=420.0):
    """Posts at both ends and every `step` cm, white panels between them (every third one a blue plate panel)."""
    n = max(1, round((b - a) / step))
    us = [a + (b - a) * i / n for i in range(n + 1)]
    for i in range(n):
        u0, u1 = us[i] + 22, us[i + 1] - 22
        if u1 - u0 > 80:
            if i % 3 == 1:
                W.cbox(u0, u1, 0, 8, 50, MID_Z[0] - 14, 'Navy', 4)
                W.cbox(u0 + 16, u1 - 16, 8, 10, 260, MID_Z[0] - 40, 'BluePanel', 3)
                BW.vent(W, u0 + 24, u1 - 24, 70, 230, 8)
            else:
                AR.tall_panel(W, u0, u1, 50, MID_Z[0] - 14, plate=(i % 3 == 2))
    for u in us:
        post(W, u)


def wall(mb, plane, a, b, gaps=()):
    """One wall from u = a to b; gaps: (u0, u1) spans kept clear of the panels (the portal)."""
    W = BW.Wall(mb, plane)
    runs, u = [], a
    for g0, g1 in sorted(gaps):
        runs.append((u, g0))
        u = g1
    runs.append((u, b))
    for r0, r1 in runs:
        if r1 - r0 > 60:
            kick(W, r0, r1)
            panel_run(W, r0, r1)
    for g0, g1 in gaps:  # portal bay: navy jambs, plain white back panel above the portal
        W.cbox(g0 - 4, g0 + 30, 0, 12, 0, MID_Z[0], 'Navy', 3)
        W.cbox(g1 - 30, g1 + 4, 0, 12, 0, MID_Z[0], 'Navy', 3)
        W.cbox(g0 + 6, g0 + 14, 12, 12.6, 40, MID_Z[0] - 20, 'NeonBlue', 1)
        W.cbox(g1 - 14, g1 - 6, 12, 12.6, 40, MID_Z[0] - 20, 'NeonBlue', 1)
    bands(W, a, b)


# ---------------------------------------------------------------- portal deck and stairs
def deck(mb):
    """Raised portal deck (the lab's entry deck look): tiled top, navy fascia with a neon line, yellow nosing and a
    hazard strip along the front edge, white side panels; stairs with navy risers, neon lines and yellow nosings."""
    dx0, dx1, hw, top = L.DECK
    solid(mb, dx0, dx1, -hw, hw, 0, top, 'White', 'Floor', 'Navy', '+x')
    for s in (-1, 1):                                                            # side faces
        W = face(mb, 'y', s * hw, s)
        W.cbox(dx0 + 20, dx1 - 4, 0, 6, 0, 24, 'Navy', 2)
        W.box(dx0 + 24, dx1 - 8, 6, 7, 24, 28, 'NeonBlue')
        for a, b in ((dx0 + 30, (dx0 + dx1) / 2 - 10), ((dx0 + dx1) / 2 + 10, dx1 - 20)):
            W.cbox(a, b, 0, 4, 40, top - 22, 'PanelWhite', 3)
            W.cbox(a + 14, a + 54, 4, 5, top - 50, top - 38, 'Yellow', 1)
        W.cbox(dx0 + 4, dx1, 0, 6, top - 14, top - 2, 'Navy', 2)
    W = face(mb, 'x', dx1, 1)                                                    # front fascia beside the stairs
    for a, b in ((-hw, -L.STAIRS[1]), (L.STAIRS[1], hw)):
        W.cbox(a + 4, b - 2, 0, 6, 0, top - 2, 'Navy', 2)
        W.box(a + 10, b - 8, 6, 7, top - 30, top - 26, 'NeonBlue')
    G.box(mb, (dx1 - 5, 0, top + 0.3), (10, 2 * hw, 0.6), 'Yellow')            # nosing and hazard strip
    G.box(mb, (dx1 - 26, 0, top + 0.4), (24, 2 * hw - 24, 0.8), 'Navy')
    y = -hw + 20
    while y + 20 < hw - 12:
        mb.face([(dx1 - 36, y, top + 0.9), (dx1 - 36, y + 14, top + 0.9), (dx1 - 16, y + 24, top + 0.9), (dx1 - 16, y + 10, top + 0.9)],
                'Yellow', (0, 0, 1))
        y += 36
    for s in (-1, 1):                                                            # navy border along the deck sides
        G.box(mb, ((dx0 + dx1 - 40) / 2, s * (hw - 14), top + 0.4), (dx1 - dx0 - 60, 20, 0.8), 'Navy')
    sx, shw, n = L.STAIRS
    for k in range(n):
        a, b, t = sx + 50 * k, sx + 50 * (k + 1), top - 25 * (k + 1)
        solid(mb, a, b, -shw, shw, 0, t, 'White', 'PanelWhite', 'Navy', '+x')
        G.box(mb, (b - 4, 0, t + 0.3), (8, 2 * shw - 8, 0.6), 'Yellow')
        G.box(mb, (b + 0.4, 0, t - 10), (0.8, 2 * shw - 30, 4), 'NeonBlue')
        for s in (-1, 1):                                                        # navy stringers
            G.box(mb, ((a + b) / 2, s * (shw - 3), t / 2), (50, 6.6, t), 'Navy')


def build_room():
    mb = G.MB('SM_RadarTest_Room')
    wall(mb, ('x', X0, 1), Y0, Y1, gaps=[(-PORTAL_HALF, PORTAL_HALF)])
    wall(mb, ('x', X1, -1), Y0, Y1)
    wall(mb, ('y', Y0, 1), X0, X1)
    wall(mb, ('y', Y1, -1), X0, X1)
    deck(mb)
    return mb.finish()


# ---------------------------------------------------------------- ceiling
def build_ceiling():
    mb = G.MB('SM_RadarTest_Ceiling')
    z = CEIL
    AR.down(mb, [(X0, Y0), (X1, Y0), (X1, Y1), (X0, Y1)], z - 1, 'Navy')
    nx, ny = 12, 10
    for i in range(nx):
        for j in range(ny):
            x0, x1 = X0 + (X1 - X0) * i / nx, X0 + (X1 - X0) * (i + 1) / nx
            y0, y1 = Y0 + (Y1 - Y0) * j / ny, Y0 + (Y1 - Y0) * (j + 1) / ny
            AR.down(mb, [(x0 + 2, y0 + 2), (x1 - 2, y0 + 2), (x1 - 2, y1 - 2), (x0 + 2, y1 - 2)], z - 2, 'White')
    for x, y in L.LIGHTS:  # light modules matching the rect lights (400 x 120)
        G.box(mb, (x, y, z - 10), (150, 430, 16), 'Navy')
        AR.down(mb, [(x - 60, y - 200), (x + 60, y - 200), (x + 60, y + 200), (x - 60, y + 200)], z - 18.3, 'CeilLight')
    prof = [(-26, 0), (26, 0), (26, -50), (12, -64), (-12, -64), (-26, -50)]
    for x in (-600.0, 0.0, 600.0):
        P = lambda u, a, b, x=x: (x + a, u, z - 2 + b)
        G.extrude(mb, prof, P, Y0 + 2, Y1 - 2, ['White', 'White', 'White', 'Navy', 'White', 'White'], 'White')
        G.box(mb, (x, 0, z - 66.6), (5, Y1 - Y0 - 120, 1), 'NeonBlue')
        for s in (-1, 1):
            G.box(mb, (x, s * (Y1 - 50), z - 36), (60, 26, 70), 'Yellow')
    return mb.finish()


# ---------------------------------------------------------------- covers
def face(mb, axis, w0, outward):
    """A BW.Wall on a cover face: d grows outwards from the face."""
    return BW.Wall(mb, (axis, w0, outward))


def waveform(W, c, z0, z1, hw, d):
    """Radar waveform monitor: white shell, navy bezel, dark screen with a cyan sweep curve and a yellow marker."""
    W.cbox(c - hw - 16, c + hw + 16, d, d + 4, z0 - 16, z1 + 16, 'White', 4)
    W.cbox(c - hw - 6, c + hw + 6, d + 4, d + 7, z0 - 6, z1 + 6, 'Navy', 2)
    W.flat([(c - hw, z0), (c + hw, z0), (c + hw, z1), (c - hw, z1)], d + 7.2, 'ScreenUI')
    zm, amp, n = (z0 + z1) / 2, (z1 - z0) * 0.3, 24
    for k in range(n):
        u0 = c - hw + 12 + (2 * hw - 24) * k / n
        u1 = c - hw + 12 + (2 * hw - 24) * (k + 1) / n
        za = zm + amp * math.sin(k * 0.9) * math.exp(-((k - n * 0.6) / 6.0) ** 2)
        zb = zm + amp * math.sin((k + 1) * 0.9) * math.exp(-((k + 1 - n * 0.6) / 6.0) ** 2)
        W.flat([(u0, za - 2), (u1, zb - 2), (u1, zb + 2), (u0, za + 2)], d + 7.5, 'Cyan')
    W.flat([(c - hw + 12, z0 + 10), (c + hw - 12, z0 + 10), (c + hw - 12, z0 + 13), (c - hw + 12, z0 + 13)], d + 7.5, 'NeonBlue')
    um = c - hw + 12 + (2 * hw - 24) * 0.6
    W.flat([(um - 3, z0 + 8), (um + 3, z0 + 8), (um + 3, z1 - 8), (um - 3, z1 - 8)], d + 7.6, 'Yellow')


def analyzer(mb, x0, x1, y0, y1, h):
    """Cover A: analyzer bank. Body inset 10 cm; dressing on the faces reaches the blockout outline."""
    I = 10.0
    solid(mb, x0, x1, y0, y1, 0, 40, 'Navy')                                  # plinth
    G.box(mb, ((x0 + x1) / 2, (y0 + y1) / 2, 30), (x1 - x0 + 2 * LIFT, y1 - y0 + 2 * LIFT, 6), 'Yellow')
    solid(mb, x0 + I, x1 - I, y0 + I, y1 - I, 40, h - 60, 'White')
    solid(mb, x0, x1, y0, y1, h - 60, h - 46, 'Navy')
    solid(mb, x0 + 4, x1 - 4, y0 + 4, y1 - 4, h - 46, h, 'White', 'Navy')
    G.box(mb, ((x0 + x1) / 2, (y0 + y1) / 2, h - 30), (x1 - x0 - 6, y1 - y0 - 6, 4), 'NeonBlue')
    for sx in (x0, x1):
        for sy in (y0, y1):
            G.box(mb, (sx + (14 if sx == x0 else -14), sy + (14 if sy == y0 else -14), h - 53), (28, 28, 16), 'Yellow')
    for xf, out in ((x0 + I, -1), (x1 - I, 1)):                               # long faces: monitors and vents
        W = face(mb, 'x', xf, out)
        cy = (y0 + y1) / 2
        waveform(W, cy - 160, 200, 340, 110, 0)
        waveform(W, cy + 160, 200, 340, 110, 0)
        W.cbox(cy - 300, cy + 300, 0, 6, 60, 160, 'Navy', 3)
        BW.vent(W, cy - 280, cy - 20, 72, 148, 6)
        BW.vent(W, cy + 20, cy + 280, 72, 148, 6)
        W.cbox(cy - 30, cy + 30, 0, 9, 372, 392, 'Yellow', 2)
    for yf, out in ((y0 + I, -1), (y1 - I, 1)):                               # ends: navy column with a neon channel
        W = face(mb, 'y', yf, out)
        cx = (x0 + x1) / 2
        W.cbox(cx - 70, cx + 70, 0, 9, 40, h - 60, 'Navy', 3)
        W.cbox(cx - 8, cx + 8, 9, 10, 80, h - 100, 'Cyan', 1)


def frustum(mb, c, r0, r1, z0, z1, mat, seg=20, caps=True, cap_mat=None):
    """Truncated cone (r0 at z0, r1 at z1) round c = (x, y); caps close both ends."""
    def ring(r):
        return [(c[0] + r * math.cos(2 * math.pi * (k + 0.5) / seg), c[1] + r * math.sin(2 * math.pi * (k + 0.5) / seg)) for k in range(seg)]
    a, b = ring(r0), ring(r1)
    mid = (c[0], c[1], (z0 + z1) / 2)
    for k in range(seg):
        j = (k + 1) % seg
        mb.poly([(a[k][0], a[k][1], z0), (a[j][0], a[j][1], z0), (b[j][0], b[j][1], z1), (b[k][0], b[k][1], z1)], mat, mid)
    if caps:
        mb.poly([(p[0], p[1], z0) for p in a], cap_mat or mat, mid)
        mb.poly([(p[0], p[1], z1) for p in b], cap_mat or mat, mid)


def pipe_y(mb, x, z, r, y0, y1, mat, seg=12):
    prof = [(r * math.cos(2 * math.pi * k / seg), r * math.sin(2 * math.pi * k / seg)) for k in range(seg)]
    G.extrude(mb, prof, lambda u, a, b: (x + a, u, z + b), y0, y1, mat, mat)


def pipe_z(mb, c, r, z0, z1, mat, seg=12):
    frustum(mb, c, r, r, z0, z1, mat, seg)


def capsule(mb, c, h):
    """Specimen capsule: navy foot, white collar, glass tube with navy ribs, a cyan resonance core with neon coils,
    yellow joint rings, white crown and a navy cap with a vent ring."""
    frustum(mb, c, 112, 108, 70, 86, 'Navy')
    frustum(mb, c, 106, 96, 86, 128, 'White')
    frustum(mb, c, 100, 100, 128, 138, 'Yellow')
    frustum(mb, c, 92, 92, 138, h - 112, 'Glass', 24, caps=False)
    for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1)):                       # navy ribs round the glass
        G.box(mb, (c[0] + dx * 93, c[1] + dy * 93, (138 + h - 112) / 2), (8 if dx else 10, 10 if dx else 8, h - 250), 'Navy')
    for z in (200.0, 270.0):                                                 # thin hoops
        frustum(mb, c, 95, 95, z - 2, z + 2, 'Navy', 24, caps=False)
    frustum(mb, c, 46, 40, 138, 150, 'Navy')                                 # core socket and core
    frustum(mb, c, 26, 26, 150, h - 124, 'Cyan', 16)
    for z in (175.0, 215.0, 255.0, 295.0):                                   # neon resonance coils
        frustum(mb, c, 44, 44, z - 3, z + 3, 'NeonBlue', 20)
        frustum(mb, c, 30, 30, z - 4, z + 4, 'Navy', 16)
    frustum(mb, c, 40, 46, h - 124, h - 112, 'Navy')
    frustum(mb, c, 100, 100, h - 112, h - 104, 'Yellow')
    frustum(mb, c, 96, 106, h - 104, h - 70, 'White')
    frustum(mb, c, 108, 108, h - 70, h - 62, 'Navy')
    frustum(mb, c, 104, 74, h - 62, h - 46, 'White')
    frustum(mb, c, 74, 74, h - 46, h - 40, 'NeonBlue')
    for k in range(8):                                                       # bolts on the collar
        a = 2 * math.pi * k / 8
        G.box(mb, (c[0] + 103 * math.cos(a), c[1] + 103 * math.sin(a), 108), (6, 6, 6), 'Navy')


def tanks(mb, x0, x1, y0, y1, h):
    """Cover B: radar calibration bay holding two specimen capsules. A plinth, chamfered corner posts, guard rails,
    a top housing and a centre console fill the blockout outline, so the whole unit reads as solid like its box."""
    cx, cy = (x0 + x1) / 2, (y0 + y1) / 2
    # plinth: navy base, white deck with vents on the long faces, yellow / navy hazard edge
    solid(mb, x0, x1, y0, y1, 0, 46, 'Navy')
    solid(mb, x0 + 4, x1 - 4, y0 + 4, y1 - 4, 46, 70, 'White', 'PanelWhite')
    for xf, out in ((x0, -1), (x1, 1)):
        W = face(mb, 'x', xf, out)
        for a, b in ((y0 + 30, cy - 70), (cy + 70, y1 - 30)):
            BW.vent(W, a, b, 8, 40, 0)
        W.cbox(cy - 50, cy + 50, 0, 3, 10, 38, 'Yellow', 1.5)
    G.box(mb, (cx, cy, 70.4), (x1 - x0 - 8, y1 - y0 - 8, 0.8), 'Navy')
    G.box(mb, (cx, cy, 70.8), (x1 - x0 - 24, y1 - y0 - 24, 0.8), 'PanelWhite')
    # chamfered corner posts with yellow collars and neon channels
    for px in (x0, x1):
        for py in (y0, y1):
            sx, sy = (1 if px == x0 else -1), (1 if py == y0 else -1)
            c = (px + sx * 16, py + sy * 16)
            G.extrude(mb, [(-16, -10), (-10, -16), (10, -16), (16, -10), (16, 10), (10, 16), (-10, 16), (-16, 10)],
                      lambda u, a, b, c=c: (c[0] + a, c[1] + b, u), 70, h - 44, 'Navy', 'Navy')
            for z in (96.0, h - 72):
                G.box(mb, (c[0], c[1], z), (36, 36, 12), 'Yellow')
            G.box(mb, (c[0] - sx * 16.5, c[1], (130 + h - 110) / 2), (1.2, 8, h - 240), 'Cyan')
            G.box(mb, (c[0], c[1] - sy * 16.5, (130 + h - 110) / 2), (8, 1.2, h - 240), 'Cyan')
    # guard rails between the posts (all four sides): low kick panel and two navy rails with yellow tabs
    for (a0, a1, fixed, along_x) in ((x0 + 32, x1 - 32, y0 + 8, True), (x0 + 32, x1 - 32, y1 - 8, True),
                                     (y0 + 32, y1 - 32, x0 + 8, False), (y0 + 32, y1 - 32, x1 - 8, False)):
        for z0, z1, mat in ((70, 100, 'Navy'), (150, 158, 'Navy'), (h - 120, h - 112, 'Navy')):
            if along_x:
                G.box(mb, ((a0 + a1) / 2, fixed, (z0 + z1) / 2), (a1 - a0, 10, z1 - z0), mat)
            else:
                G.box(mb, (fixed, (a0 + a1) / 2, (z0 + z1) / 2), (10, a1 - a0, z1 - z0), mat)
        mid = (a0 + a1) / 2
        for t in (a0 + 30, a1 - 30):
            G.box(mb, ((t, fixed, 85) if along_x else (fixed, t, 85)), (24, 11, 14) if along_x else (11, 24, 14), 'Yellow')
    # two specimen capsules
    for k, py in enumerate((y0 + (y1 - y0) / 4, y1 - (y1 - y0) / 4)):
        capsule(mb, (cx, py), h)
    # centre console between the capsules: radar sweep screens on both long faces
    solid(mb, cx - 46, cx + 46, cy - 26, cy + 26, 70, h - 44, 'White')
    solid(mb, cx - 50, cx + 50, cy - 30, cy + 30, 70, 96, 'Navy')
    for xf, out in ((cx - 46, -1), (cx + 46, 1)):
        W = face(mb, 'x', xf, out)
        W.cbox(cy - 24, cy + 24, 0, 4, 190, 320, 'Navy', 3)
        W.flat([(cy - 18, 196), (cy + 18, 196), (cy + 18, 314), (cy - 18, 314)], 4.2, 'ScreenUI')
        for r in (8.0, 14.0):                                                # sweep rings and a yellow blip
            W.ring(cy, 255, r, r + 1.5, 4.4, 'Cyan', seg=20)
        W.flat([(cy - 0.8, 255), (cy + 0.8, 255), (cy + 12, 268), (cy + 10.6, 269.4)], 4.5, 'Cyan')
        W.flat([(cy + 6, 244), (cy + 10, 244), (cy + 10, 248), (cy + 6, 248)], 4.6, 'Yellow')
        for i, m in enumerate(('Cyan', 'Yellow', 'NeonBlue')):
            W.cbox(cy - 16 + i * 12, cy - 8 + i * 12, 0, 6, 160, 170, m, 1)
        W.cbox(cy - 20, cy + 20, 0, 3, 120, 140, 'BluePanel', 1.5)
    # top housing: navy frame, white lid, neon line, ducts feeding both capsules
    solid(mb, x0, x1, y0, y1, h - 44, h - 30, 'Navy')
    solid(mb, x0 + 4, x1 - 4, y0 + 4, y1 - 4, h - 30, h, 'White', 'PanelWhite')
    G.box(mb, (cx, cy, h - 37), (x1 - x0 + 0.6, y1 - y0 - 60, 3), 'NeonBlue')
    for py in (y0 + (y1 - y0) / 4, y1 - (y1 - y0) / 4):
        frustum(mb, (cx, py), 30, 30, h - 0.2, h + 0.4, 'Navy', 16)
        frustum(mb, (cx, py), 20, 20, h + 0.4, h + 1.0, 'Cyan', 16)
    pipe_y(mb, cx + 70, h + 10, 9, y0 + 40, y1 - 40, 'Yellow')
    pipe_y(mb, cx - 70, h + 10, 9, y0 + 40, y1 - 40, 'White')


def racks(mb, x0, x1, y0, y1, h):
    """Cover C: three back-to-back server rack pairs. Fills the blockout outline."""
    n = 3
    solid(mb, x0, x1, y0, y1, 0, 24, 'Navy')
    G.box(mb, ((x0 + x1) / 2, (y0 + y1) / 2, 20), (x1 - x0 + 2 * LIFT, y1 - y0 + 2 * LIFT, 4), 'Yellow')
    w = (y1 - y0) / n
    for i in range(n):
        ya, yb = y0 + i * w, y0 + (i + 1) * w
        solid(mb, x0 + 4, x1 - 4, ya + 3, yb - 3, 24, h - 24, 'Navy')
        for xf, out in ((x0 + 4, -1), (x1 - 4, 1)):
            W = face(mb, 'x', xf, out)
            W.cbox(ya + 6, yb - 6, 0, 4, 30, h - 30, 'White', 3)             # frame
            W.cbox(ya + 18, yb - 18, 0, 5, 44, h - 44, 'Navy', 2)
            for k in range(7):                                                # rack units with LED rows
                z = 70 + k * 46
                W.cbox(ya + 24, yb - 24, 5, 7, z, z + 34, 'BluePanel', 1.5)
                for j in range(4):
                    u = ya + 34 + j * 14
                    W.cbox(u, u + 8, 7, 8.5, z + 22, z + 28, ('Cyan', 'NeonBlue', 'Yellow', 'Cyan')[(j + k + i) % 4], 0.8)
                BW.vent(W, yb - 74, yb - 32, z + 6, z + 28, 7)
    solid(mb, x0, x1, y0, y1, h - 24, h, 'White', 'Navy')
    G.box(mb, ((x0 + x1) / 2, (y0 + y1) / 2, h - 12), (x1 - x0 + 2 * LIFT, y1 - y0 - 20, 3), 'NeonBlue')
    for s in (y0, y1):                                                         # yellow end caps
        W = face(mb, 'y', s, -1 if s == y0 else 1)
        cx = (x0 + x1) / 2
        W.cbox(cx - 100, cx + 100, 0, 1.5, 60, 80, 'Yellow', 1)
        W.cbox(cx - 100, cx + 100, 0, 1.5, h - 80, h - 60, 'Yellow', 1)


def build_covers():
    mb = G.MB('SM_RadarTest_Covers')
    analyzer(mb, *L.COVERS['A_Analyzer'])
    tanks(mb, *L.COVERS['B_Tank'])
    racks(mb, *L.COVERS['C_Racks'])
    return mb.finish()


# ---------------------------------------------------------------- floor trim
def border(mb, x0, x1, y0, y1, z, mat, t=1.2):
    G.box(mb, ((x0 + x1) / 2, (y0 + y1) / 2, z + t / 2), (x1 - x0, y1 - y0, t), mat)


def frame(mb, x0, x1, y0, y1, w, z, mat, t=1.2):
    border(mb, x0, x1, y0, y0 + w, z, mat, t)
    border(mb, x0, x1, y1 - w, y1, z, mat, t)
    border(mb, x0, x0 + w, y0 + w, y1 - w, z, mat, t)
    border(mb, x1 - w, x1, y0 + w, y1 - w, z, mat, t)


def hazard_frame(mb, x0, x1, y0, y1, w=30):
    """Navy band with yellow slanted bars all round a rectangle (caution zone)."""
    frame(mb, x0, x1, y0, y1, w, 0, 'Navy', LIFT)
    for (a, b, fixed, horiz) in ((x0, x1, y0, True), (x0, x1, y1 - w, True), (y0, y1, x0, False), (y0, y1, x1 - w, False)):
        u = a + 10
        while u + 26 < b - 10:
            if horiz:
                pts = [(u, fixed + 4), (u + 12, fixed + 4), (u + 26, fixed + w - 4), (u + 14, fixed + w - 4)]
            else:
                pts = [(fixed + 4, u), (fixed + 4, u + 12), (fixed + w - 4, u + 26), (fixed + w - 4, u + 14)]
            mb.face([(p[0], p[1], 2 * LIFT) for p in pts], 'Yellow', (0, 0, 1))
            u += 34


def build_floor_trim():
    mb = G.MB('SM_RadarTest_FloorTrim')
    frame(mb, X0 + 14, X1 - 14, Y0 + 14, Y1 - 14, 22, 0, 'Navy', LIFT)
    frame(mb, X0 + 42, X1 - 42, Y0 + 42, Y1 - 42, 4, 0, 'NeonBlue', LIFT)
    cx, cy = L.CAGE[0], L.CAGE[1]                                               # cage zone (cage about 560 square)
    hazard_frame(mb, cx - 310, cx + 310, cy - 310, cy + 310)
    sx, sy = L.START[0], L.START[1]                                             # start ring
    for r0, r1, m, z in ((70, 82, 'NeonBlue', L.START_Z + LIFT), (90, 96, 'Navy', L.START_Z + LIFT)):
        for k in range(32):
            a0, a1 = 2 * math.pi * k / 32, 2 * math.pi * (k + 1) / 32
            mb.face([(sx + r0 * math.cos(a0), sy + r0 * math.sin(a0), z), (sx + r1 * math.cos(a0), sy + r1 * math.sin(a0), z),
                     (sx + r1 * math.cos(a1), sy + r1 * math.sin(a1), z), (sx + r0 * math.cos(a1), sy + r0 * math.sin(a1), z)],
                    m, (0, 0, 1))
    for name, (x0, x1, y0, y1, h) in L.COVERS.items():                         # caution corners round the covers
        for ax, bx in ((x0 - 30, x0 - 10), (x1 + 10, x1 + 30)):
            for ay, by in ((y0 - 30, y0 - 10), (y1 + 10, y1 + 30)):
                lx = (ax, ax + 70) if ax < x0 else (bx - 70, bx)
                ly = (ay, ay + 70) if ay < y0 else (by - 70, by)
                border(mb, lx[0], lx[1], ay, by, 0, 'Yellow', LIFT)
                border(mb, ax, bx, ly[0], ly[1], 0, 'Yellow', 2 * LIFT)
    return mb.finish()


def main():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    obs = [build_room(), build_ceiling(), build_covers(), build_floor_trim()]
    out = os.path.join(ROOT, 'FBX')
    os.makedirs(out, exist_ok=True)
    for ob in obs:
        bpy.ops.object.select_all(action='DESELECT')
        ob.select_set(True)
        bpy.context.view_layer.objects.active = ob
        bpy.ops.export_scene.fbx(filepath=os.path.join(out, ob.name + '.fbx'), use_selection=True, object_types={'MESH'},
                                 mesh_smooth_type='FACE', add_leaf_bones=False, bake_anim=False, path_mode='STRIP')
        print('[RadarTestArt] %s faces=%d mats=%s' % (ob.name, len(ob.data.polygons), [m.name for m in ob.data.materials]))
    os.makedirs(os.path.join(ROOT, 'Blend'), exist_ok=True)
    bpy.ops.wm.save_as_mainfile(filepath=os.path.join(ROOT, 'Blend', 'RadarTest.blend'))


main()
