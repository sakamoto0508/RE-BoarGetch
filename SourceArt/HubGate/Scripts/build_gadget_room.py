"""Gadget Lab room shell for L_GadgetLab_Redesign_ArtPass (Blender 5.x, background).
blender -b --factory-startup --python build_gadget_room.py

Visual-only meshes in UE world space (placed at the origin, no collision). The blockout's walls, ceiling and floor keep
their collision and stay visible behind these as closed backing; every new face sits at least 1 cm in front of them.
Measured from the level:
  room       x -1500 .. 1500, y -1100 .. 1100, ceiling underside z 1100
  entry deck x -1500 .. -1000, top z 150; the return portal stands at its centre (y -240 .. 240, up to z 630)
  galleries  x -1000 .. 600 along both long walls, top z 150, pod bays up to the header at z 600 .. 640, yellow pipe
             z 640 .. 720 and white pipe z 815 .. 865 on the walls, stairs x 600 .. 850 down to the floor
  corner pillars (round, r 45) at x -1000 and 1100 against the long walls
  test bay   x 1100 .. 1500, y -490 .. 490, own ceiling z 700 .. 720, door header up to z 800
  trusses    across the room at x -1250, -650, 650, 1250 (z 1020 .. 1100), gantry at z 870 .. 980
  walkway    x -1000 .. 1100, y -200 .. 200 (top z 1); dais r 420 around the origin
Pod bays, pipes, pillars, gantry, stairs and the test bay are left for their own passes.
SM_GadWall      every wall gets the same upper zone above z 720 (navy ledge, white fascia with the neon line, a
                clerestory of white panels and louvred vents between navy ribs, yellow band, navy cornice) and, on the
                long walls, white corbels where the ceiling beams land. Below it, wherever the wall is in view: navy
                kick with a neon line, white panels, lab screens, vents, and the navy / white band at z 600 .. 720
                that carries the gallery header line round the room. The return portal on the west wall gets a navy
                surround with a blue backdrop.
SM_GadCeiling   white panel grid with navy seams, four chamfered white beams (navy underside, neon line, yellow
                collars) in place of the trusses, and rows of luminous modules in navy frames between them.
SM_GadFloorTrim navy border with a neon line along the bases of the walls in view (floor and entry deck), navy edges
                with a neon line along the walkway, and yellow chevrons pointing to the test bay.
Material slots: White, PanelWhite, Navy, NeonBlue, Yellow, BluePanel, CeilLight, ScreenUI.
Writes FBX/SM_GadWall.fbx, FBX/SM_GadCeiling.fbx, FBX/SM_GadFloorTrim.fbx, Blend/GadgetRoom.blend."""
import bpy, os, sys, math

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import build_gate as G
import build_walls as BW
import build_archive_room as AR

X0, X1, Y = -1500.0, 1500.0, 1100.0
TOP = 1100.0
DECK_X, DECK_Z = -1000.0, 150.0
BEAMS = (-1250.0, -650.0, 650.0, 1250.0)
PILLARS = (-1000.0, 1100.0)   # round corner pillars on the long walls
PORTAL_HALF = 300.0
BAY_HALF = 490.0


# ---------------------------------------------------------------- shared pieces
def kick(W, a, b, z0):
    W.cbox(a, b, 0, 12, z0, z0 + 24, 'Navy', 3)
    W.box(a + 4, b - 4, 6, 8, z0 + 24, z0 + 28, 'NeonBlue')
    W.cbox(a, b, 0, 6, z0 + 28, z0 + 36, 'White', 1.5)


def mid_band(W, a, b):
    """z 600 .. 720: navy band with a neon line (the gallery header line), white panel behind the yellow pipe."""
    W.cbox(a, b, 0, 12, 600, 640, 'Navy', 3)
    W.box(a + 6, b - 6, 11.6, 12.6, 618, 622, 'NeonBlue')
    W.cbox(a, b, 0, 6, 642, 718, 'PanelWhite', 2)


def upper(W, a, b, ribs):
    """Upper zone z 720 .. 1100 from u = a to b; ribs: u positions of the navy ribs dividing the clerestory."""
    W.cbox(a, b, 0, 14, 722, 734, 'Navy', 3)
    W.cbox(a, b, 0, 6, 738, 792, 'PanelWhite', 2)
    W.box(a + 4, b - 4, 5.6, 6.6, 758, 762, 'NeonBlue')
    edges = [a] + sorted(ribs) + [b]
    for k in range(len(edges) - 1):
        u0, u1 = edges[k] + 12, edges[k + 1] - 12
        if u1 - u0 < 60:
            continue
        if k % 3 == 1:
            W.cbox(u0, u1, 0, 4, 798, 994, 'PanelWhite', 2)
            BW.vent(W, u0 + 14, u1 - 14, 812, 980, 4)
        else:
            AR.tall_panel(W, u0, u1, 798, 994, plate=(k % 3 == 2))
    for u in ribs:
        W.cbox(u - 12, u + 12, 0, 16, 796, 996, 'Navy', 3)
        W.cbox(u - 4, u + 4, 16, 18, 820, 972, 'NeonBlue', 1)
    W.cbox(a, b, 0, 12, 1000, 1014, 'Yellow', 3)
    W.cbox(a, b, 0, 20, 1018, TOP - 1, 'Navy', 3)
    W.box(a + 8, b - 8, 19.6, 20.6, 1050, 1054, 'NeonBlue')


def corbel(W, u):
    """White corbel under a ceiling beam end (above the white pipe), navy cap, yellow collar."""
    W.prism(BW.chamfered(34, 30, 8, u), 872, TOP - 1, 'White')
    W.prism(BW.chamfered(34, 30, 8, u, 4), 872, 884, 'Navy')
    W.prism(BW.chamfered(34, 30, 8, u, 3), 998, 1016, 'Yellow')
    W.cbox(u - 10, u + 10, 30, 33, 900, 984, 'Navy', 2)
    W.cbox(u - 4, u + 4, 33, 35, 908, 976, 'NeonBlue', 1)


def gadget_screen(W, c, z0, z1, hw):
    """Lab screen showing the gadget catalogue: white shell, navy bezel, ScreenUI face, a grid of gadget slots with
    neon outlines (one picked in yellow) and a progress bar."""
    W.cbox(c - hw - 18, c + hw + 18, 0, 12, z0 - 18, z1 + 18, 'White', 6)
    W.cbox(c - hw - 8, c + hw + 8, 12, 18, z0 - 8, z1 + 8, 'Navy', 3)
    d = 18.4
    W.flat([(c - hw, z0), (c + hw, z0), (c + hw, z1), (c - hw, z1)], d, 'ScreenUI')
    cols, rows = 4, 2
    gx0, gx1, gz0, gz1 = c - hw + 20, c + hw - 20, z0 + 50, z1 - 40
    cw, rh = (gx1 - gx0) / cols, (gz1 - gz0) / rows
    t = 3.0
    for i in range(cols):
        for j in range(rows):
            u0, u1 = gx0 + i * cw + 6, gx0 + (i + 1) * cw - 6
            v0, v1 = gz0 + j * rh + 6, gz0 + (j + 1) * rh - 6
            m = 'Yellow' if (i, j) == (1, 1) else 'NeonBlue'
            for q in ((u0, v0, u1, v0 + t), (u0, v1 - t, u1, v1), (u0, v0, u0 + t, v1), (u1 - t, v0, u1, v1)):
                W.flat([(q[0], q[1]), (q[2], q[1]), (q[2], q[3]), (q[0], q[3])], d + 0.3, m)
            cu, cv, r = (u0 + u1) / 2, (v0 + v1) / 2, min(u1 - u0, v1 - v0) * 0.22
            W.flat([(cu - r, cv - r), (cu + r, cv - r), (cu + r, cv + r), (cu - r, cv + r)], d + 0.3, 'NeonBlue' if m == 'NeonBlue' else 'Yellow')
    W.flat([(c - hw + 20, z0 + 20), (c + hw - 20, z0 + 20), (c + hw - 20, z0 + 26), (c - hw + 20, z0 + 26)], d + 0.3, 'NeonBlue')
    W.flat([(c - hw + 20, z0 + 20), (c - hw + 20 + (2 * hw - 40) * 0.6, z0 + 20), (c - hw + 20 + (2 * hw - 40) * 0.6, z0 + 26),
            (c - hw + 20, z0 + 26)], d + 0.5, 'Yellow')
    W.cbox(c + hw - 70, c + hw - 10, 18, 19.5, z0 - 6, z0 - 2, 'Yellow', 0.8)


def narrow_panel(W, a, b, z0, z1):
    W.cbox(a, b, 0, 8, z0, z1, 'PanelWhite', 3)
    c = (a + b) / 2
    W.cbox(c - 5, c + 5, 8, 9.5, z0 + 30, z1 - 30, 'NeonBlue', 1)


# ---------------------------------------------------------------- walls
def long_wall(mb, plane):
    W = BW.Wall(mb, plane)
    ribs = [-1350, -1100, -800, -500, -200, 100, 400, 800, 1000, 1350] + [b for b in BEAMS]
    ribs = sorted(r for r in ribs if all(abs(r - b) > 80 for b in BEAMS)) + list(BEAMS)
    upper(W, X0 + 1, X1 - 1, sorted(ribs))
    for u in BEAMS:
        corbel(W, u)
    # entry deck end (x -1500 .. pillar), floor z 150
    a, b = X0 + 8, PILLARS[0] - 68
    kick(W, a, b, DECK_Z)
    W.cbox(a, b, 0, 4, DECK_Z + 36, 598, 'White', 1)
    gadget_screen(W, (a + b) / 2, 300, 500, 150)
    BW.vent(W, (a + b) / 2 - 120, (a + b) / 2 + 120, 200, 266, 4)
    W.cbox(a + 20, b - 20, 4, 10, 528, 590, 'PanelWhite', 3)
    mid_band(W, a, b)
    W.cbox(PILLARS[0] - 66, -924, 0, 4, DECK_Z, 600, 'White', 1)          # behind the corner pillar / first pod post
    # gallery stair end (x 600 .. pillar), floor z 0 beyond the stairs
    W.cbox(603, 850, 0, 4, 0, 150, 'White', 1)                            # inside the stair blocks below their treads
    kick(W, 852, PILLARS[1] - 68, 0)
    W.cbox(852, PILLARS[1] - 68, 0, 6, 40, 146, 'PanelWhite', 2)
    AR.tall_panel(W, 606, PILLARS[1] - 68, 150, 594, plate=True)
    mid_band(W, 600, PILLARS[1] - 66)
    W.cbox(PILLARS[1] - 66, PILLARS[1] + 66, 0, 4, 0, 600, 'White', 1)   # behind the corner pillar
    # test bay corner (pillar .. x 1500), floor z 0
    a, b = PILLARS[1] + 68, X1 - 8
    kick(W, a, b, 0)
    W.cbox(a, b, 0, 4, 36, 598, 'White', 1)
    gadget_screen(W, (a + b) / 2, 270, 490, 120)
    BW.vent(W, (a + b) / 2 - 100, (a + b) / 2 + 100, 70, 230, 4)
    W.cbox(a + 16, b - 16, 4, 10, 520, 590, 'PanelWhite', 3)
    mid_band(W, a, b)


def east_wall(mb):
    W = BW.Wall(mb, ('x', X1, -1))
    upper(W, -Y + 1, Y - 1, [-900, -600, -300, 0, 300, 600, 900])
    for s in (-1, 1):
        a, b = sorted((s * (BAY_HALF + 4), s * (Y - 8)))
        kick(W, a, b, 0)
        W.cbox(a, b, 0, 4, 36, 598, 'White', 1)
        c = s * 790
        gadget_screen(W, c, 260, 480, 170)
        BW.vent(W, c - 120, c + 120, 70, 226, 4)
        near, far = sorted((s * (BAY_HALF + 12), s * 590))
        narrow_panel(W, near, far, 50, 590)
        near, far = sorted((s * 990, s * (Y - 16)))
        narrow_panel(W, near, far, 50, 590)
        mid_band(W, a, b)


def west_wall(mb):
    W = BW.Wall(mb, ('x', X0, 1))
    upper(W, -Y + 1, Y - 1, [-900, -600, -PORTAL_HALF - 40, PORTAL_HALF + 40, 600, 900])
    for s in (-1, 1):
        a, b = sorted((s * (PORTAL_HALF + 30), s * (Y - 8)))
        kick(W, a, b, DECK_Z)
        span = (b - a - 20) / 2
        AR.tall_panel(W, a + 6, a + 6 + span, DECK_Z + 46, 590, plate=(s < 0))
        AR.tall_panel(W, b - 6 - span, b - 6, DECK_Z + 46, 590, plate=(s > 0))
        mid_band(W, a, b)
    portal_surround(W)


def portal_surround(W):
    """Navy surround around the return portal (frame y -240 .. 240 up to z 630): blue backdrop with a grid, navy
    jambs and head with a neon inner line, white panel above."""
    h, z0, top = PORTAL_HALF - 30, DECK_Z, 690
    W.flat([(-h, z0 + 30), (h, z0 + 30), (h, top - 30), (-h, top - 30)], 1.5, 'BluePanel')
    for k in range(1, 6):
        u = -h + k * (2 * h) / 6
        W.box(u - 1.5, u + 1.5, 1.6, 2.2, z0 + 30, top - 30, 'Navy')
    for z in (330, 480, 600):
        W.box(-h, h, 1.6, 2.2, z - 1.5, z + 1.5, 'Navy')
    W.cbox(-h - 30, -h, 0, 22, z0, top, 'Navy', 4)
    W.cbox(h, h + 30, 0, 22, z0, top, 'Navy', 4)
    W.box(-h + 1, -h + 5, 22, 24, z0 + 40, top - 40, 'NeonBlue')
    W.box(h - 5, h - 1, 22, 24, z0 + 40, top - 40, 'NeonBlue')
    W.cbox(-h - 30, h + 30, 0, 22, top - 30, top, 'Navy', 4)
    W.box(-h + 20, h - 20, 22, 24, top - 26, top - 22, 'NeonBlue')
    W.cbox(-h - 30, h + 30, 0, 10, z0, z0 + 30, 'Navy', 3)
    W.cbox(-h - 30, h + 30, 0, 6, top + 2, 718, 'PanelWhite', 2)
    for s in (-1, 1):
        W.cbox(s * (h + 30) - (60 if s > 0 else 0), s * (h + 30) + (0 if s > 0 else 60), 6, 8, 700, 712, 'Yellow', 1.5)


def build_wall():
    mb = G.MB('SM_GadWall')
    long_wall(mb, ('y', -Y, 1))
    long_wall(mb, ('y', Y, -1))
    east_wall(mb)
    west_wall(mb)
    ob = mb.finish()
    BW.screen_uvs(ob)
    return ob


# ---------------------------------------------------------------- ceiling
def ceiling(mb):
    z = TOP
    down = AR.down
    down(mb, [(X0, -Y), (X1, -Y), (X1, Y), (X0, Y)], z - 1, 'Navy')
    edges = [X0] + list(BEAMS) + [X1]
    ys = [-Y + 220 * j for j in range(11)]
    for k in range(len(edges) - 1):
        a, b = edges[k], edges[k + 1]
        n = max(1, round((b - a) / 200))
        for i in range(n):
            x0, x1 = a + (b - a) * i / n, a + (b - a) * (i + 1) / n
            for j in range(10):
                down(mb, [(x0 + 2, ys[j] + 2), (x1 - 2, ys[j] + 2), (x1 - 2, ys[j + 1] - 2), (x0 + 2, ys[j + 1] - 2)], z - 2, 'White')
    # luminous modules: one row in each end bay, a row down the middle of the side bays, two rows in the centre bay
    rows = [((X0 + BEAMS[0]) / 2, 90), ((BEAMS[0] + BEAMS[1]) / 2, 150), (-400.0, 150), (400.0, 150),
            ((BEAMS[2] + BEAMS[3]) / 2, 150), ((BEAMS[3] + X1) / 2, 90)]
    for cx, w in rows:
        for j in range(8):
            y0 = -930 + j * 235
            y1 = y0 + 215
            G.box(mb, (cx, (y0 + y1) / 2, z - 9), (w, y1 - y0, 14), 'Navy')
            down(mb, [(cx - w / 2 + 8, y0 + 8), (cx + w / 2 - 8, y0 + 8), (cx + w / 2 - 8, y1 - 8), (cx - w / 2 + 8, y1 - 8)], z - 16.3, 'CeilLight')
    prof = [(-28, 0), (28, 0), (28, -58), (14, -76), (-14, -76), (-28, -58)]
    for x in BEAMS:  # beams across the room: white, navy underside with a neon line, yellow collars by the walls
        P = lambda u, a, b, x=x: (x + a, u, z - 2 + b)
        G.extrude(mb, prof, P, -Y + 2, Y - 2, ['White', 'White', 'White', 'Navy', 'White', 'White'], 'White')
        G.box(mb, (x, 0, z - 78.6), (5, 2 * Y - 120, 1), 'NeonBlue')
        for s in (-1, 1):
            G.box(mb, (x, s * (Y - 60), z - 40), (64, 30, 80), 'Yellow')


def build_ceiling():
    mb = G.MB('SM_GadCeiling')
    ceiling(mb)
    return mb.finish()


# ---------------------------------------------------------------- floor trim
def flat_up(mb, pts, z, mat):
    mb.face([(p[0], p[1], z) for p in pts], mat, (0, 0, 1))


def border(mb, x0, x1, y0, y1, z, mat, t=1.2):
    G.box(mb, ((x0 + x1) / 2, (y0 + y1) / 2, z + t / 2), (x1 - x0, y1 - y0, t), mat)


def build_floor_trim():
    mb = G.MB('SM_GadFloorTrim')
    for s in (-1, 1):
        def yy(d0, d1):
            return sorted((s * (Y - d0), s * (Y - d1)))
        # long walls: floor beyond the stairs and the test bay corner, the entry deck
        for xa, xb, z in ((852, PILLARS[1] - 68, 0), (PILLARS[1] + 68, X1 - 12, 0), (X0 + 12, PILLARS[0] - 68, DECK_Z)):
            border(mb, xa, xb, *yy(12, 36), z, 'Navy')
            border(mb, xa + 4, xb - 4, *yy(40, 44), z, 'NeonBlue', 0.8)
        # east wall either side of the test bay
        ya, yb = sorted((s * (BAY_HALF + 4), s * (Y - 12)))
        border(mb, X1 - 36, X1 - 12, ya, yb, 0, 'Navy')
        ya, yb = sorted((s * (BAY_HALF + 4), s * (Y - 44)))
        border(mb, X1 - 44, X1 - 40, ya, yb, 0, 'NeonBlue', 0.8)
        # west wall on the deck, either side of the portal
        ya, yb = sorted((s * 260, s * (Y - 12)))
        border(mb, X0 + 12, X0 + 36, ya, yb, DECK_Z, 'Navy')
        ya, yb = sorted((s * 260, s * (Y - 44)))
        border(mb, X0 + 40, X0 + 44, ya, yb, DECK_Z, 'NeonBlue', 0.8)
        # walkway edges (the old guide lines), clear of the dais and the central stairs
        for xa, xb in ((-745, -375), (375, 995)):
            border(mb, xa, xb, *sorted((s * 194, s * 218)), 1.0, 'Navy')
            border(mb, xa + 3, xb - 3, *sorted((s * 204, s * 208)), 2.2, 'NeonBlue', 0.6)
    for x in (-640, -520, 520, 640, 760, 880):  # chevrons pointing to the test bay (+x)
        for s in (-1, 1):
            flat_up(mb, [(x - 36, s * 96), (x - 12, s * 96), (x + 24, 0), (x, 0)], 1.4, 'Yellow')
    return mb.finish()


def main():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    G.setup_render()
    for ob in (build_wall(), build_ceiling(), build_floor_trim()):
        G.export_fbx(ob)
        tris = sum(len(p.vertices) - 2 for p in ob.data.polygons)
        print('[GadRoom] exported %s tris=%d mats=%s dims_cm=%s' % (ob.name, tris, [m.name for m in ob.data.materials],
              [round(d * 100) for d in ob.dimensions]))
    bpy.ops.wm.save_as_mainfile(filepath=os.path.join(G.ROOT, 'Blend', 'GadgetRoom.blend'))
    print('[GadRoom] COMPLETE')


if __name__ == '__main__':
    main()
