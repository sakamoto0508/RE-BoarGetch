"""Gadget Lab test bay for L_GadgetLab_Redesign_ArtPass (Blender 5.x, background).
blender -b --factory-startup --python build_gadget_testbay.py

One visual-only mesh in UE world space (placed at the origin, no collision). The blockout pieces it replaces (every
Bay_* primitive) keep their collision hidden in the level, so where the player can walk and stand does not change.
Measured from the level:
  platform   x 1100 .. 1500, y -450 .. 450, top z 60; two steps in front (x 1000 .. 1050 top 20, 1050 .. 1100 top 40)
  side walls x 1100 .. 1500, y +-(450 .. 490), z 60 .. 700; ceiling x 1080 .. 1520, y +-490, z 700 .. 720
  door       columns r 60 at (1100, +-510), z 0 .. 720, bases r 80 up to z 60; header x 1020 .. 1180, y +-590,
             z 720 .. 800
  the test gate stands inside (BP_Portal_GadgetTest_GadgetArtPass, about y +-324, up to z 665)
SM_GadTestBay  floor-tiled platform with a navy border, neon line and a yellow / navy hazard strip along the front,
               steps with navy risers, neon lines and yellow nosings; test-chamber side walls (navy kick, white
               panels, a height ruler with yellow ticks, a neon strip, navy / white band at the top) and their outer
               faces dressed to match the room; a blue grid backdrop behind the gate; the bay ceiling with a
               luminous panel over the gate front; door columns (white, navy base and capital, yellow / navy hazard
               bands, neon ring and strip) and a navy header with a yellow cap, a neon line, a neon frame round the
               test label and yellow chevrons.
Material slots: White, PanelWhite, Navy, NeonBlue, Yellow, BluePanel, CeilLight, Floor.
Writes FBX/SM_GadTestBay.fbx, Blend/GadgetTestBay.blend."""
import bpy, os, sys, math

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import build_gate as G
import build_walls as BW
import build_archive_room as AR
import build_gadget_room as GR
from build_gadget_gallery import solid

G.COLORS.update({'Floor': (0.85, 0.88, 0.92)})

BX0, BX1, BY, TOP = 1100.0, 1500.0, 450.0, 60.0
WALL_T, CEIL_Z = 40.0, 700.0
COL_X, COL_Y = 1100.0, 510.0
HEAD = (1020.0, 1180.0, 590.0, 720.0, 800.0)


def platform(mb):
    solid(mb, BX0, BX1, -BY, BY, 0, TOP, 'White', 'Floor', 'Navy', '-x')
    for x0, x1, top in ((1000.0, 1050.0, 20.0), (1050.0, 1100.0, 40.0)):
        solid(mb, x0, x1, -BY, BY, 0, top, 'White', 'PanelWhite', 'Navy', '-x')
        G.box(mb, (x0 + 4, 0, top + 0.3), (8, 2 * BY - 8, 0.6), 'Yellow')
        G.box(mb, (x0 - 0.4, 0, top - 10), (0.8, 2 * BY - 30, 4), 'NeonBlue')
    G.box(mb, (BX0 - 0.4, 0, TOP - 10), (0.8, 2 * BY - 30, 4), 'NeonBlue')
    G.box(mb, (BX0 + 5, 0, TOP + 0.3), (10, 2 * BY, 0.6), 'Yellow')
    # hazard strip behind the nosing: navy band with yellow slanted bars
    G.box(mb, (BX0 + 26, 0, TOP + 0.4), (24, 2 * BY - 24, 0.8), 'Navy')
    y = -BY + 20
    while y + 20 < BY - 12:
        mb.face([(BX0 + 16, y, TOP + 0.9), (BX0 + 16, y + 14, TOP + 0.9), (BX0 + 36, y + 24, TOP + 0.9), (BX0 + 36, y + 10, TOP + 0.9)],
                'Yellow', (0, 0, 1))
        y += 36
    # border and neon line round the test floor
    for x0, x1, y0, y1 in ((BX0 + 44, BX1 - 12, -BY + 12, -BY + 28), (BX0 + 44, BX1 - 12, BY - 28, BY - 12),
                           (BX1 - 28, BX1 - 12, -BY + 28, BY - 28)):
        G.box(mb, ((x0 + x1) / 2, (y0 + y1) / 2, TOP + 0.5), (x1 - x0, y1 - y0, 1.0), 'Navy')
    for x0, x1, y0, y1 in ((BX0 + 48, BX1 - 34, -BY + 32, -BY + 36), (BX0 + 48, BX1 - 34, BY - 36, BY - 32),
                           (BX1 - 36, BX1 - 32, -BY + 36, BY - 36)):
        G.box(mb, ((x0 + x1) / 2, (y0 + y1) / 2, TOP + 0.4), (x1 - x0, y1 - y0, 0.8), 'NeonBlue')


def side_walls(mb):
    for s in (-1, 1):
        y0, y1 = sorted((s * BY, s * (BY + WALL_T)))
        solid(mb, BX0, BX1, y0, y1, 0, CEIL_Z, 'White')
        # inside the chamber
        W = BW.Wall(mb, ('y', s * BY, -s))
        GR.kick(W, BX0 + 2, BX1 - 2, TOP)
        W.cbox(1130, 1162, 0, 6, 110, 640, 'Navy', 2)                     # height ruler
        for k in range(0, 21):
            z = 120 + 25 * k
            if z > 630:
                break
            long_tick = k % 4 == 0
            W.box(1134, 1158 if long_tick else 1148, 6, 7.2, z - (2 if long_tick else 1.2), z + (2 if long_tick else 1.2),
                  'Yellow' if long_tick else 'White')
        AR.tall_panel(W, 1190, 1430, 110, 580, plate=True)
        W.cbox(1452, 1480, 0, 6, 110, 580, 'Navy', 2)
        W.cbox(1461, 1471, 6, 7.5, 124, 566, 'NeonBlue', 1)
        W.cbox(BX0 + 2, BX1 - 2, 0, 10, 600, 630, 'Navy', 3)
        W.box(BX0 + 8, BX1 - 8, 9.6, 10.6, 613, 617, 'NeonBlue')
        W.cbox(BX0 + 2, BX1 - 2, 0, 4, 634, CEIL_Z - 2, 'PanelWhite', 1.5)
        # outside, facing the room's corners
        Wo = BW.Wall(mb, ('y', s * (BY + WALL_T), s))
        GR.kick(Wo, COL_X + 84, BX1 - 8, 0)
        AR.tall_panel(Wo, COL_X + 90, BX1 - 14, 50, 590, plate=True)
        Wo.cbox(COL_X + 70, BX1 - 2, 0, 12, 600, 722, 'Navy', 3)
        Wo.box(COL_X + 76, BX1 - 8, 11.6, 12.6, 618, 622, 'NeonBlue')


def backdrop(mb):
    W = BW.Wall(mb, ('x', BX1, -1))
    h = BY - 20
    W.flat([(-h, TOP + 20), (h, TOP + 20), (h, 640), (-h, 640)], 1.5, 'BluePanel')
    for k in range(1, 12):
        u = -h + k * (2 * h) / 12
        W.box(u - 1.5, u + 1.5, 1.6, 2.2, TOP + 20, 640, 'Navy')
    for z in (180, 300, 420, 540):
        W.box(-h, h, 1.6, 2.2, z - 1.5, z + 1.5, 'Navy')
    W.cbox(-BY + 2, BY - 2, 0, 10, TOP, TOP + 20, 'Navy', 3)
    W.cbox(-BY + 2, BY - 2, 0, 8, 640, CEIL_Z - 2, 'Navy', 3)
    W.box(-h, h, 7.6, 8.6, 662, 666, 'NeonBlue')


def bay_ceiling(mb):
    solid(mb, 1080, 1520, -BY - WALL_T, BY + WALL_T, CEIL_Z, 720, 'White')
    down = AR.down
    down(mb, [(BX0, -BY), (BX1, -BY), (BX1, BY), (BX0, BY)], CEIL_Z - 0.6, 'Navy')
    for x0, x1 in ((BX0, 1300.0), (1300.0, BX1)):
        for j in range(4):
            y0, y1 = -BY + j * BY / 2, -BY + (j + 1) * BY / 2
            down(mb, [(x0 + 2, y0 + 2), (x1 - 2, y0 + 2), (x1 - 2, y1 - 2), (x0 + 2, y1 - 2)], CEIL_Z - 1.2, 'White')
    G.box(mb, (1170, 0, CEIL_Z - 8), (110, 640, 14), 'Navy')
    down(mb, [(1123, -312), (1217, -312), (1217, 312), (1123, 312)], CEIL_Z - 15.3, 'CeilLight')


def columns(mb):
    for s in (-1, 1):
        c = (COL_X, s * COL_Y)
        GC = lambda r, z0, z1, m: AR.cyl(mb, c, r, z0, z1, m, 20)
        GC(62, 0, HEAD[3] - 1, 'White')
        GC(82, 0, 64, 'Navy')
        GC(70, 64, 72, 'Yellow')
        for k in range(4):
            GC(63, 100 + 20 * k, 120 + 20 * k, 'Yellow' if k % 2 == 0 else 'Navy')
        GC(63.8, 600, 606, 'NeonBlue')
        GC(70, 680, HEAD[3] - 1, 'Navy')
        G.box(mb, (COL_X - 61.5, s * COL_Y, 390), (4, 14, 340), 'Navy')
        G.box(mb, (COL_X - 63.8, s * COL_Y, 390), (1, 5, 324), 'NeonBlue')


def header(mb):
    x0, x1, hy, z0, z1 = HEAD
    solid(mb, x0 - 2, x1 + 2, -hy - 2, hy + 2, z0 - 2, z1 + 2, 'Navy')
    W = BW.Wall(mb, ('x', x0 - 2, -1))
    W.cbox(-hy - 2, hy + 2, 0, 3, z1 - 6, z1 + 2, 'Yellow', 1)
    W.box(-hy + 6, hy - 6, 0, 1, z0 + 6, z0 + 10, 'NeonBlue')
    for (a, b, c0, c1) in ((-300, 300, 736, 739), (-300, 300, 787, 790), (-303, -300, 736, 790), (300, 303, 736, 790)):
        W.box(a, b, 0, 1.2, c0, c1, 'NeonBlue')
    for s in (-1, 1):  # chevrons pointing in towards the label
        for k in range(3):
            u = s * (520 - k * 50)
            W.flat([(u, 744), (u + s * 14, 744), (u - s * 8, 763), (u - s * 22, 763)], 0.8, 'Yellow')
            W.flat([(u - s * 22, 763), (u - s * 8, 763), (u + s * 14, 782), (u, 782)], 0.8, 'Yellow')
    Wb = BW.Wall(mb, ('x', x1 + 2, 1))
    Wb.box(-BY + 10, BY - 10, 0, 1, z0 + 14, z0 + 18, 'NeonBlue')


def build():
    mb = G.MB('SM_GadTestBay')
    platform(mb)
    side_walls(mb)
    backdrop(mb)
    bay_ceiling(mb)
    columns(mb)
    header(mb)
    return mb.finish()


def main():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    G.setup_render()
    ob = build()
    G.export_fbx(ob)
    tris = sum(len(p.vertices) - 2 for p in ob.data.polygons)
    print('[GadTestBay] exported %s tris=%d mats=%s dims_cm=%s' % (ob.name, tris, [m.name for m in ob.data.materials],
          [round(d * 100) for d in ob.dimensions]))
    bpy.ops.wm.save_as_mainfile(filepath=os.path.join(G.ROOT, 'Blend', 'GadgetTestBay.blend'))
    print('[GadTestBay] COMPLETE')


if __name__ == '__main__':
    main()
