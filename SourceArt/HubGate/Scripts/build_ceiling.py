"""Lobby ceiling for L_Lobby_Redesign (Blender 5.x, background).
blender -b --factory-startup --python build_ceiling.py

The original ceiling lives inside the combined SM_L_Lobby_Architecture_* meshes, together with a few wall pieces. In
the redesign level those actors only lose their visuals (ue_apply_ceiling.py); these two meshes take their place.
  SM_HubCeiling     world space, origin at the room centre (no collision). Room inner planes x +-1790, y +-1490.
                    - ceiling field at z 1600: white panels on a 300 cm grid with navy seams; eight luminous panels
                      (two modules each) in the quadrants;
                    - halo over the plaza: square white collar with a round opening (r 800), navy rim with a neon
                      ring, recessed deck at z 1640 with a luminous ring and twelve ribs, and a central emitter hub
                      hanging over the hologram (bottom z 1530, above its spot light at z 1500);
                    - four chamfered beams from the halo rim to the walls (white, navy underside with a neon line,
                      yellow collars at both ends);
                    - a cornice on every wall from the wall kit's top (z 1465): navy band with a neon strip and a white
                      cove up to the ceiling;
                    - closed navy volumes behind all of it (up to z 1700) so neither the sun nor Lumen GI leaks in.
  SM_HubArch_Shell  the wall pieces that shared those meshes, rebuilt at the same boxes: the white outer walls (slot HubWhite).
                    The four old pilasters at y +-1180 are left out: they cut through the wall kit's monitors,
                    panels and windows. The blue clerestory stripes are gone: the upper wall band
                    (build_upper.py) replaces the clerestory.
Material slots: White, PanelWhite, Navy, NeonBlue, Yellow, CeilLight (luminous), HubWhite.
Writes FBX/SM_HubCeiling.fbx, FBX/SM_HubArch_Shell.fbx, Blend/HubCeiling.blend.
"""
import bpy, os, sys, math

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import build_gate as G
import build_plaza as PZ

G.COLORS.update({'PanelWhite': (0.72, 0.77, 0.84), 'CeilLight': (0.96, 0.98, 1.0), 'HubWhite': (0.84, 0.88, 0.93)})
RX, RY = 1790.0, 1490.0
ZC = 1600.0            # ceiling field
ZR = 1640.0            # halo recess deck
WALL_TOP = 1465.0      # wall kit beam top
SQ = 900.0             # halo collar half size
R_RIM = (780.0, 820.0)
XE = [-RX, -1500, -1200, -900, -600, -300, 0, 300, 600, 900, 1200, 1500, RX]
YE = [-RY, -1200, -900, -600, -300, 0, 300, 600, 900, 1200, RY]
LUMINOUS = {(1350, 450), (1350, 750), (450, 1050), (750, 1050)}  # module centres, mirrored into all four quadrants
DOWN = (0, 0, -1)


def down(mb, pts, z, mat):
    mb.face([(p[0], p[1], z) for p in pts], mat, DOWN)


def rect_down(mb, x0, x1, y0, y1, z, mat):
    down(mb, [(x0, y0), (x1, y0), (x1, y1), (x0, y1)], z, mat)


def field(mb):
    for i in range(len(XE) - 1):
        for j in range(len(YE) - 1):
            x0, x1, y0, y1 = XE[i], XE[i + 1], YE[j], YE[j + 1]
            if -SQ <= x0 and x1 <= SQ and -SQ <= y0 and y1 <= SQ:
                continue
            cx, cy = (x0 + x1) / 2, (y0 + y1) / 2
            if (abs(cx), abs(cy)) in LUMINOUS:
                rect_down(mb, x0 + 3, x1 - 3, y0 + 3, y1 - 3, ZC, 'Navy')
                rect_down(mb, x0 + 20, x1 - 20, y0 + 20, y1 - 20, ZC - 0.5, 'CeilLight')
            else:
                rect_down(mb, x0 + 3, x1 - 3, y0 + 3, y1 - 3, ZC, 'White')


def halo(mb):
    n = 64
    # collar: the square +-SQ minus the opening, one quad per segment (corners fall on segment boundaries)
    for k in range(n):
        t0, t1 = 2 * math.pi * k / n, 2 * math.pi * (k + 1) / n
        c0 = (800 * math.cos(t0), 800 * math.sin(t0))
        c1 = (800 * math.cos(t1), 800 * math.sin(t1))
        s0 = tuple(v * SQ / max(abs(math.cos(t0)), abs(math.sin(t0))) for v in (math.cos(t0), math.sin(t0)))
        s1 = tuple(v * SQ / max(abs(math.cos(t1)), abs(math.sin(t1))) for v in (math.cos(t1), math.sin(t1)))
        down(mb, [c0, c1, s1, s0], ZC, 'White')
    # rim: inner wall up to the recess, navy underside with a neon ring, short outer wall to the collar
    r0, r1 = R_RIM
    PZ.lathe(mb, [(r0, ZR), (r0, 1580), (r0 + 10, 1580), (r1 - 10, 1580), (r1, 1580), (r1, ZC)],
             ['White', 'Navy', 'NeonBlue', 'Navy', 'Navy'], n=n)
    # recess deck facing down: panel white with a luminous ring and a neon ring
    PZ.lathe(mb, [(130, ZR), (470, ZR), (560, ZR), (640, ZR), (648, ZR), (r0, ZR)],
             ['PanelWhite', 'CeilLight', 'PanelWhite', 'NeonBlue', 'PanelWhite'], n=n)
    # twelve ribs across the deck
    for k in range(12):
        a = k * 30.0
        P = lambda u, v, z: PZ.local(a, u, v) + (z,)
        G.extrude(mb, [(-7, ZR), (-7, 1624), (-4, 1620), (4, 1620), (7, 1624), (7, ZR)], lambda u, v, z: P(u, v, z),
                  150, r0, ['White', 'White', 'Navy', 'White', 'White', 'White'], caps='White')
    # emitter hub over the hologram
    PZ.lathe(mb, [(0, 1530), (100, 1530), (118, 1530), (130, 1542), (130, 1562), (130, 1576), (130, ZR)],
             ['Navy', 'NeonBlue', 'Navy', 'White', 'Yellow', 'White'], n=32)


def beams(mb):
    prof = [(-40, ZC), (-40, 1482), (-30, 1470), (30, 1470), (40, 1482), (40, ZC)]
    mats = ['White', 'White', 'Navy', 'White', 'White', 'White']
    for yaw, end in ((0, RX), (180, RX), (90, RY), (-90, RY)):
        P = lambda u, v, z, yaw=yaw: PZ.local(yaw, u, v) + (z,)
        G.extrude(mb, prof, P, R_RIM[1], end, mats, caps='White')
        # neon line under the beam
        mb.face([P(R_RIM[1] + 40, -4, 1469.5), P(end - 60, -4, 1469.5), P(end - 60, 4, 1469.5), P(R_RIM[1] + 40, 4, 1469.5)], 'NeonBlue', DOWN)
        # yellow collars where the beam meets the rim and the wall
        cprof = [(-48, ZC - 0.5), (-48, 1474), (-36, 1462), (36, 1462), (48, 1474), (48, ZC - 0.5)]
        G.extrude(mb, cprof, P, R_RIM[1], R_RIM[1] + 26, 'Yellow', caps='Yellow')
        G.extrude(mb, cprof, P, end - 50, end - 24, 'Yellow', caps='Yellow')
        G.extrude(mb, [(-46, ZC - 0.5), (-46, 1478), (46, 1478), (46, ZC - 0.5)], P, end - 24, end, 'Navy', caps='Navy')


def cornice(mb):
    """Wall-top cornice: (d into the room, z) profile, navy band with a neon strip, white cove up to the ceiling."""
    walls = [(0, RX, RY), (180, RX, RY), (90, RY, RX), (-90, RY, RX)]  # yaw of the wall normal, distance, half length
    for yaw, dist, half in walls:
        # u = along the wall, a = depth from the wall plane into the room, z
        P = lambda u, a, z, yaw=yaw, dist=dist: PZ.local(yaw, dist - a, u) + (z,)
        G.extrude(mb, [(0, WALL_TOP), (45, WALL_TOP), (45, 1512), (0, ZC)], P, -half, half, ['Navy', 'Navy', 'White', 'White'])
        n = PZ.local(yaw, -1, 0)
        mb.face([P(-half, 45.5, 1484), P(half, 45.5, 1484), P(half, 45.5, 1492), P(-half, 45.5, 1492)], 'NeonBlue', (n[0], n[1], 0))


def mass(mb):
    """Closed volumes behind the ceiling faces. The faces are one-sided, so these keep the sun out and give Lumen's
    distance field a solid ceiling (open sheets make it leak in blocky patches on the upper walls). Their navy
    undersides (z 1601) show through the panel seams."""
    top = 1700
    for x0, x1, y0, y1 in ((-1830, 1830, -1530, -SQ), (-1830, 1830, SQ, 1530), (-1830, -SQ, -SQ, SQ), (SQ, 1830, -SQ, SQ)):
        G.box(mb, ((x0 + x1) / 2, (y0 + y1) / 2, (ZC + 1 + top) / 2), (x1 - x0, y1 - y0, top - ZC - 1), 'Navy')
    G.box(mb, (0, 0, (ZR + 1 + top) / 2), (2 * SQ, 2 * SQ, top - ZR - 1), 'Navy')  # above the recess deck
    n = 64
    for k in range(n):  # collar ring between the opening and the square, z 1601 - 1641
        t0, t1 = 2 * math.pi * k / n, 2 * math.pi * (k + 1) / n
        q = [(R_RIM[1] * math.cos(t0), R_RIM[1] * math.sin(t0)), (R_RIM[1] * math.cos(t1), R_RIM[1] * math.sin(t1))]
        q += [tuple(v * SQ / max(abs(math.cos(t)), abs(math.sin(t))) for v in (math.cos(t), math.sin(t))) for t in (t1, t0)]
        G.hexa(mb, [(p[0], p[1], ZC + 1) for p in q], [(p[0], p[1], ZR + 1) for p in q], 'Navy')


def build_ceiling():
    mb = G.MB('SM_HubCeiling')
    field(mb)
    halo(mb)
    beams(mb)
    cornice(mb)
    mass(mb)
    return mb.finish()


# boxes measured from the original architecture meshes (UE cm: x0, x1, y0, y1, z0, z1); the outer walls sit 2 cm behind
# the measured wall planes (x +-1790, y +-1490), which the clerestory panels share, so the two never z-fight
SHELL_WHITE = [(-1830, -1792, -1520, 1520, 145, 1615), (1792, 1830, -1520, 1520, 145, 1615),
               (-1800, 1800, -1530, -1492, 145, 1615), (-1800, 1800, 1492, 1530, 145, 1615)]


def build_shell():
    mb = G.MB('SM_HubArch_Shell')
    for mat, boxes in (('HubWhite', SHELL_WHITE),):
        for x0, x1, y0, y1, z0, z1 in boxes:
            y0, y1 = min(y0, y1), max(y0, y1)
            G.box(mb, ((x0 + x1) / 2, (y0 + y1) / 2, (z0 + z1) / 2), (x1 - x0, y1 - y0, z1 - z0), mat)
    return mb.finish()


def main():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    G.setup_render()
    for ob in (build_ceiling(), build_shell()):
        G.export_fbx(ob)
        tris = sum(len(p.vertices) - 2 for p in ob.data.polygons)
        print('[HubCeiling] exported %s tris=%d mats=%s dims_cm=%s' % (ob.name, tris, [m.name for m in ob.data.materials],
              [round(d * 100) for d in ob.dimensions]))
    bpy.ops.wm.save_as_mainfile(filepath=os.path.join(G.ROOT, 'Blend', 'HubCeiling.blend'))
    print('[HubCeiling] COMPLETE')


if __name__ == '__main__':
    main()
