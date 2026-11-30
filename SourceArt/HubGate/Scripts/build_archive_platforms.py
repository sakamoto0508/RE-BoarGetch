"""Archive ramp, terrace and grand pedestal for L_Archive_Redesign_ArtPass (Blender 5.x, background).
blender -b --factory-startup --python build_archive_platforms.py

SM_ArchPlatforms: one visual mesh in UE world space (placed at the origin, no collision). The blockout primitives keep
their collision with their visuals hidden (ue_apply_archive_platforms.py), so every walkable surface here sits exactly
on the collision it covers. Measured from the level:
  ramp      18 tilted boxes on a half ring around (0, 0): centre radius 810, deck r 720 .. 900, rails r 710 .. 720 and
            900 .. 910, 90 cm high. Deck height h(phi) = clamp((phi + 90) * 1.875, 0, 150) for phi in -90 .. 0 (deg),
            mirrored for 0 .. 90: it rises 7.5 deg from the floor at both ends (x ~ 0) to 150 at the back.
  terrace   half 24-gon, r 680 (corners 686), z 0 .. 60; its front runs from (-93, +-12) to (-5, +-687); front step
            x -60 .. 0, y +-500, z 0 .. 30.
  pedestal  centre (440, 0): step r 220 z 60 .. 90, top r 180 z 90 .. 120, rim r 186 z 110 .. 116.
Ramp: one smooth deck (floor tiles, neon guide lines, yellow lip at the top landing), the inner rail as a full-height
balustrade wall from the floor (white panels, navy kick, navy posts every 10 deg, a neon line under a chamfered yellow
cap), the outer rail as a white wall with the same cap, navy end posts at both entrances.
Terrace: floor-tile top with a navy border and a neon inlay ring, white fascia with navy kick, neon strip and yellow
nosing; the front step in the same dress. Pedestal: navy step with neon slots and a white top ring, white drum with a
yellow rim band, panel top with a navy ring and a neon ring.
Material slots: Floor, White, PanelWhite, Navy, Yellow, NeonBlue.
Writes FBX/SM_ArchPlatforms.fbx, Blend/ArchivePlatforms.blend."""
import bpy, os, sys, math

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import build_gate as G

G.COLORS.update({'PanelWhite': (0.72, 0.77, 0.84), 'Floor': (0.80, 0.85, 0.92)})
STEP = 2.5                      # deg per ramp slice
PHI_END = 92.0                  # the collision boxes reach ~2 deg past the floor line
DECK = (720.0, 900.0)
RAIL_IN, RAIL_OUT = (708.0, 720.0), (900.0, 912.0)
RAIL_H, CAP = 90.0, 6.0
TERR_R, TERR_H = 686.0, 60.0
PED = (440.0, 0.0)


def h(phi):
    return max(0.0, min(150.0, (90.0 - abs(phi)) * 1.875))


def P(r, phi, z):
    a = math.radians(phi)
    return (r * math.cos(a), r * math.sin(a), z)


def slices():
    n = int(round(2 * PHI_END / STEP))
    return [(-PHI_END + i * STEP, -PHI_END + (i + 1) * STEP) for i in range(n)]


def ring_block(mb, r0, r1, a, b, za0, za1, zb0, zb1, mat, top=None):
    """Closed block between radii r0..r1 and angles a..b; bottom / top heights may differ at a and b."""
    bot = [P(r0, a, za0), P(r1, a, za0), P(r1, b, zb0), P(r0, b, zb0)]
    tp = [P(r0, a, za1), P(r1, a, za1), P(r1, b, zb1), P(r0, b, zb1)]
    G.hexa(mb, bot, tp, mat, top)


def face_in(mb, r, a, b, za0, za1, zb0, zb1, mat):
    """Quad on the cylinder of radius r facing the centre."""
    m = (a + b) / 2
    mb.face([P(r, a, za0), P(r, b, zb0), P(r, b, zb1), P(r, a, za1)], mat, (-math.cos(math.radians(m)), -math.sin(math.radians(m)), 0))


def face_up(mb, r0, r1, a, b, za, zb, mat):
    mb.face([P(r0, a, za), P(r1, a, za), P(r1, b, zb), P(r0, b, zb)], mat, (0, 0, 1))


def ramp(mb):
    for a, b in slices():
        ha, hb = h(a), h(b)
        ring_block(mb, DECK[0], DECK[1], a, b, 0, ha, 0, hb, 'PanelWhite', 'Floor')
        for r0, r1 in ((742, 746), (874, 878)):
            face_up(mb, r0, r1, a, b, ha + 0.3, hb + 0.3, 'NeonBlue')
        # inner balustrade wall from the floor, outer wall, chamfered caps
        ring_block(mb, RAIL_IN[0], RAIL_IN[1], a, b, 0, ha + RAIL_H, 0, hb + RAIL_H, 'White')
        ring_block(mb, RAIL_OUT[0], RAIL_OUT[1], a, b, 0, ha + RAIL_H, 0, hb + RAIL_H, 'White')
        for r0, r1 in ((RAIL_IN[0] - 5, RAIL_IN[1] + 4), (RAIL_OUT[0] - 4, RAIL_OUT[1] + 5)):
            ring_block(mb, r0, r1, a, b, ha + RAIL_H, ha + RAIL_H + CAP, hb + RAIL_H, hb + RAIL_H + CAP, 'Yellow')
        ri = RAIL_IN[0] - 0.6
        ring_block(mb, RAIL_IN[0] - 3, RAIL_IN[0], a, b, 0, min(14, ha + RAIL_H), 0, min(14, hb + RAIL_H), 'Navy')
        face_in(mb, ri, a, b, ha + RAIL_H - 16, ha + RAIL_H - 12, hb + RAIL_H - 16, hb + RAIL_H - 12, 'NeonBlue')
        if ha > 30 and hb > 30:  # under-deck panel seam along the slope
            face_in(mb, ri, a, b, ha * 0.5 + 8, ha * 0.5 + 11, hb * 0.5 + 8, hb * 0.5 + 11, 'Navy')
    for phi in range(-80, 81, 10):  # navy posts on the inner wall
        z1 = h(phi) + RAIL_H
        ring_block(mb, RAIL_IN[0] - 4, RAIL_IN[0], phi - 0.6, phi + 0.6, 0, z1, 0, z1, 'Navy')
    for s in (-1, 1):  # landing lips at the two ends of the flat top, end posts at the entrances
        phi = s * 10.0
        ring_block(mb, DECK[0], DECK[1], phi - 0.25, phi + 0.25, 150, 150.6, 150, 150.6, 'Yellow')
        e = s * PHI_END
        for r0, r1 in ((RAIL_IN[0] - 8, RAIL_IN[1] + 6), (RAIL_OUT[0] - 6, RAIL_OUT[1] + 4)):
            a, b = sorted((e, e - s * 1.6))
            ring_block(mb, r0, r1, a, b, 0, RAIL_H + 14, 0, RAIL_H + 14, 'Navy')
            ring_block(mb, r0 - 1, r1 + 1, a - 0.1, b + 0.1, RAIL_H + 14, RAIL_H + 20, RAIL_H + 14, RAIL_H + 20, 'Yellow')


def terrace_outline():
    pts = [(-93.0, -12.0), (-5.0, -687.0)]
    pts += [P(TERR_R, phi, 0)[:2] for phi in range(-75, 76, 15)]
    pts += [(-5.0, 687.0), (-93.0, 12.0)]
    return pts


def prism(mb, pts, z0, z1, side, top, bottom=None):
    c = (sum(p[0] for p in pts) / len(pts), sum(p[1] for p in pts) / len(pts), (z0 + z1) / 2)
    mb.poly([(x, y, z1) for x, y in pts], top, c)
    mb.poly([(x, y, z0) for x, y in pts], bottom or side, c)
    for i in range(len(pts)):
        a, b = pts[i], pts[(i + 1) % len(pts)]
        mb.poly([(a[0], a[1], z0), (b[0], b[1], z0), (b[0], b[1], z1), (a[0], a[1], z1)], side, c)


def offset_strip(mb, pts, d, z0, z1, mat, closed=True):
    """Bands d cm outside each outline edge (outline is convex, counter-clockwise or not)."""
    cx, cy = sum(p[0] for p in pts) / len(pts), sum(p[1] for p in pts) / len(pts)
    n = len(pts)
    for i in range(n if closed else n - 1):
        a, b = pts[i], pts[(i + 1) % n]
        ex, ey = b[0] - a[0], b[1] - a[1]
        L = math.hypot(ex, ey)
        nx, ny = ey / L, -ex / L
        mx, my = (a[0] + b[0]) / 2, (a[1] + b[1]) / 2
        if nx * (mx - cx) + ny * (my - cy) < 0:
            nx, ny = -nx, -ny
        q = [(a[0] - nx * 0.5, a[1] - ny * 0.5), (b[0] - nx * 0.5, b[1] - ny * 0.5), (b[0] + nx * d, b[1] + ny * d), (a[0] + nx * d, a[1] + ny * d)]
        G.hexa(mb, [(x, y, z0) for x, y in q], [(x, y, z1) for x, y in q], mat)


def terrace(mb):
    pts = terrace_outline()
    prism(mb, pts, 0, TERR_H, 'PanelWhite', 'Floor')
    edges = pts[1:-1]  # the arc only (the front face gets its own bands below)
    offset_strip(mb, edges, 1.5, 0, 10, 'Navy', closed=False)
    offset_strip(mb, edges, 1.2, 44, 48, 'NeonBlue', closed=False)
    offset_strip(mb, pts, 3.0, TERR_H - 4, TERR_H + 0.5, 'Yellow')
    for s in (-1, 1):  # front faces
        f = [pts[0], pts[1]] if s < 0 else [pts[-2], pts[-1]]
        offset_strip(mb, f, 1.5, 0, 10, 'Navy', closed=False)
        offset_strip(mb, f, 1.2, 44, 48, 'NeonBlue', closed=False)
    # navy border and a neon inlay ring on top
    for k in range(12):
        a, b = -82.5 + 15 * k - 7.5, -82.5 + 15 * k + 7.5
        a, b = max(a, -88), min(b, 88)
        face_up(mb, 648, 676, a, b, TERR_H + 0.4, TERR_H + 0.4, 'Navy')
        face_up(mb, 628, 632, a, b, TERR_H + 0.4, TERR_H + 0.4, 'NeonBlue')
    # front step
    G.box(mb, (-30, 0, 15), (60, 1000, 30), 'PanelWhite', top='White')
    G.box(mb, (-60.5, 0, 28), (3, 1004, 5), 'Yellow')
    G.box(mb, (-61, 0, 5), (2, 1000, 10), 'Navy')
    for s in (-1, 1):
        G.box(mb, (-30, s * 501, 5), (60, 2, 10), 'Navy')


def cyl_ring(mb, c, r0, r1, z0, z1, mat, top=None, seg=48):
    for k in range(seg):
        a, b = 360.0 * k / seg, 360.0 * (k + 1) / seg
        q = lambda r, t: (c[0] + r * math.cos(math.radians(t)), c[1] + r * math.sin(math.radians(t)))
        bot = [q(r0, a) + (z0,), q(r1, a) + (z0,), q(r1, b) + (z0,), q(r0, b) + (z0,)]
        tp = [q(r0, a) + (z1,), q(r1, a) + (z1,), q(r1, b) + (z1,), q(r0, b) + (z1,)]
        G.hexa(mb, bot, tp, mat, top)


def cylinder(mb, c, r, z0, z1, side, top, seg=48):
    ring = [(c[0] + r * math.cos(2 * math.pi * k / seg), c[1] + r * math.sin(2 * math.pi * k / seg)) for k in range(seg)]
    prism(mb, ring, z0, z1, side, top)


def pedestal(mb):
    cylinder(mb, PED, 220, 60, 90, 'Navy', 'PanelWhite')
    cyl_ring(mb, PED, 214, 222, 60, 66, 'Navy')
    cylinder(mb, PED, 180, 90, 120, 'White', 'PanelWhite')
    cyl_ring(mb, PED, 176, 186, 108, 116, 'Yellow')
    cyl_ring(mb, PED, 216, 222, 86, 91, 'Yellow')
    for k in range(16):  # neon slots on the step
        t = 360.0 * k / 16
        cyl_ring_seg(mb, PED, 220.0, 221.2, t - 4, t + 4, 70, 80, 'NeonBlue')
    for r0, r1, m in ((140, 150, 'Navy'), (160, 164, 'NeonBlue')):
        cyl_ring(mb, PED, r0, r1, 120, 120.4, m)
    for r0, r1, m in ((196, 204, 'NeonBlue'),):
        cyl_ring(mb, PED, r0, r1, 90, 90.4, m)


def cyl_ring_seg(mb, c, r0, r1, a, b, z0, z1, mat):
    q = lambda r, t: (c[0] + r * math.cos(math.radians(t)), c[1] + r * math.sin(math.radians(t)))
    bot = [q(r0, a) + (z0,), q(r1, a) + (z0,), q(r1, b) + (z0,), q(r0, b) + (z0,)]
    G.hexa(mb, bot, [(p[0], p[1], z1) for p in bot], mat)


def build():
    mb = G.MB('SM_ArchPlatforms')
    ramp(mb)
    terrace(mb)
    pedestal(mb)
    return mb.finish()


def main():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    G.setup_render()
    ob = build()
    G.export_fbx(ob)
    tris = sum(len(p.vertices) - 2 for p in ob.data.polygons)
    print('[ArchPlat] exported %s tris=%d mats=%s dims_cm=%s' % (ob.name, tris, [m.name for m in ob.data.materials],
          [round(d * 100) for d in ob.dimensions]))
    bpy.ops.wm.save_as_mainfile(filepath=os.path.join(G.ROOT, 'Blend', 'ArchivePlatforms.blend'))
    print('[ArchPlat] COMPLETE')


if __name__ == '__main__':
    main()
