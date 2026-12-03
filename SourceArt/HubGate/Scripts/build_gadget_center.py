"""Gadget Lab centre: station dais and overhead gantry for L_GadgetLab_Redesign_ArtPass (Blender 5.x, background).
blender -b --factory-startup --python build_gadget_center.py

One visual-only mesh in UE world space (placed at the origin, no collision). The blockout pieces it replaces keep
their collision hidden in the level. Measured from the level:
  dais     base cylinder r 420, z 0 .. 22; top cylinder r 360, z 22 .. 45 (rim r 366 at z 37 .. 45); the loadout
           terminal (BP_GadgetLab_LoadoutTerminal, research station and its floor ring r 440) stands on it, unchanged
  gantry   rails x -700 .. 700 at y +-1000 (40 x 40, z 940 .. 980); bridge x -100 .. 100 across y +-1020, z 870 .. 950
           (no collision on any of them)
SM_GadCenter  dais: navy base with a neon band, pale step tread with a neon ring and yellow markers at the four
              approaches, white top with navy radial seams, an inner navy ring and a yellow nosing;
              gantry: navy I-beam rails with a neon line on wall brackets, a bridge of two yellow box girders with
              navy cross ties and neon undersides, navy end trucks over the rails, and a trolley in the middle with a
              projector lens (neon ring) pointing down at the station.
Material slots: White, PanelWhite, Navy, NeonBlue, Yellow.
Writes FBX/SM_GadCenter.fbx, Blend/GadgetCenter.blend."""
import bpy, os, sys, math

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import build_gate as G
import build_walls as BW
import build_archive_room as AR

SEG = 64
R_BASE, Z_BASE = 420.0, 22.0
R_TOP, Z_TOP = 360.0, 45.0
WALL = 1100.0
RAIL_Y, RAIL_X = 1000.0, 720.0


def ring_top(mb, r0, r1, z, mat, seg=SEG, a0=0.0, a1=360.0):
    n = max(2, int(seg * (a1 - a0) / 360.0))
    for k in range(n):
        t0, t1 = math.radians(a0 + (a1 - a0) * k / n), math.radians(a0 + (a1 - a0) * (k + 1) / n)
        pts = [(r0 * math.cos(t0), r0 * math.sin(t0), z), (r1 * math.cos(t0), r1 * math.sin(t0), z),
               (r1 * math.cos(t1), r1 * math.sin(t1), z), (r0 * math.cos(t1), r0 * math.sin(t1), z)]
        if r0 <= 0:
            pts = pts[1:]
        mb.face(pts, mat, (0, 0, 1))


def wall_band(mb, r, z0, z1, mat, seg=SEG):
    for k in range(seg):
        t0, t1 = 2 * math.pi * k / seg, 2 * math.pi * (k + 1) / seg
        a, b = (r * math.cos(t0), r * math.sin(t0)), (r * math.cos(t1), r * math.sin(t1))
        mb.face([(a[0], a[1], z0), (b[0], b[1], z0), (b[0], b[1], z1), (a[0], a[1], z1)], mat,
                (math.cos((t0 + t1) / 2), math.sin((t0 + t1) / 2), 0))


def dais(mb):
    rb, rt = R_BASE + 0.8, R_TOP + 0.8
    wall_band(mb, rb, 0, Z_BASE, 'Navy')
    wall_band(mb, rb + 0.4, 9, 13, 'NeonBlue')
    ring_top(mb, rt, rb, Z_BASE + 0.3, 'PanelWhite')
    ring_top(mb, rb - 26, rb - 22, Z_BASE + 0.6, 'NeonBlue')
    for k in range(4):  # yellow markers at the four approaches
        c = 90 * k
        ring_top(mb, rt + 8, rb - 32, Z_BASE + 0.7, 'Yellow', SEG, c - 4, c + 4)
    wall_band(mb, rt, Z_BASE, Z_TOP, 'White')
    wall_band(mb, rt + 0.4, 30, 34, 'Navy')
    ring_top(mb, rt - 10, rt, Z_TOP + 0.3, 'Yellow')
    ring_top(mb, 0, rt - 10, Z_TOP + 0.3, 'PanelWhite')
    ring_top(mb, 296, 304, Z_TOP + 0.6, 'Navy')
    ring_top(mb, 299, 301, Z_TOP + 0.9, 'NeonBlue')
    for k in range(12):  # radial seams outside the station footprint
        t = math.radians(15 + 30 * k)
        c, s = math.cos(t), math.sin(t)
        r0, r1, w = 304, rt - 12, 1.5
        mb.face([(r0 * c - w * s, r0 * s + w * c, Z_TOP + 0.6), (r1 * c - w * s, r1 * s + w * c, Z_TOP + 0.6),
                 (r1 * c + w * s, r1 * s - w * c, Z_TOP + 0.6), (r0 * c + w * s, r0 * s - w * c, Z_TOP + 0.6)], 'Navy', (0, 0, 1))


def rails(mb):
    for s in (-1, 1):
        y = s * RAIL_Y
        G.box(mb, (0, y, 960), (2 * RAIL_X, 10, 30), 'Navy')                 # web
        G.box(mb, (0, y, 978), (2 * RAIL_X, 34, 6), 'Navy')                  # top flange
        G.box(mb, (0, y, 942), (2 * RAIL_X, 34, 6), 'Navy')                  # bottom flange
        G.box(mb, (0, y - s * 5.4, 960), (2 * RAIL_X - 20, 0.8, 6), 'NeonBlue')
        for x in (-RAIL_X, RAIL_X):
            G.box(mb, (x + (6 if x < 0 else -6), y, 960), (12, 40, 46), 'Yellow')  # end stops
        W = BW.Wall(mb, ('y', s * WALL, -s))
        for x in (-560, -200, 200, 560):                                     # wall brackets (clear of the corbels)
            W.cbox(x - 30, x + 30, 0, 6, 900, 1010, 'Navy', 2)
            W.box(x - 8, x + 8, 6, WALL - RAIL_Y - 17, 948, 972, 'Navy')
            W.box(x - 3, x + 3, 6, 9, 916, 994, 'NeonBlue')


def bridge(mb):
    span = RAIL_Y + 20
    for sx in (-1, 1):
        x = sx * 70
        G.box(mb, (x, 0, 912), (30, 2 * span - 40, 64), 'Yellow')
        G.box(mb, (x, 0, 879.6), (6, 2 * span - 120, 0.8), 'NeonBlue')
    for k in range(-4, 5):
        y = k * 220
        G.box(mb, (0, y, 940), (110, 14, 12), 'Navy')
        G.box(mb, (0, y, 886), (110, 14, 10), 'Navy')
    for s in (-1, 1):  # end trucks over the rails
        y = s * RAIL_Y
        G.box(mb, (0, y, 998), (220, 70, 30), 'Navy')
        G.box(mb, (0, y, 1013.2), (200, 60, 0.4), 'Yellow')
        for sx in (-1, 1):
            G.box(mb, (sx * 70, y - s * 36, 990), (30, 2, 14), 'NeonBlue')
            G.box(mb, (sx * 70, y - s * 30, 963), (34, 24, 40), 'Navy')        # hanger from the truck to the girder
    # trolley with a projector pointing down at the station
    G.box(mb, (0, 0, 896), (120, 160, 50), 'Navy')
    G.box(mb, (0, 0, 922), (110, 150, 2), 'White')
    for sy in (-1, 1):
        G.box(mb, (0, sy * 81, 900), (90, 2, 8), 'NeonBlue')
    AR.cyl(mb, (0, 0), 34, 836, 872, 'White', 24)
    AR.cyl(mb, (0, 0), 38, 846, 852, 'Yellow', 24)
    AR.cyl(mb, (0, 0), 26, 826, 836, 'Navy', 24)
    ring_top_down = [(22 * math.cos(2 * math.pi * k / 24), 22 * math.sin(2 * math.pi * k / 24), 825.6) for k in range(24)]
    mb.face(ring_top_down, 'NeonBlue', (0, 0, -1))


def build():
    mb = G.MB('SM_GadCenter')
    dais(mb)
    rails(mb)
    bridge(mb)
    return mb.finish()


def main():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    G.setup_render()
    ob = build()
    G.export_fbx(ob)
    tris = sum(len(p.vertices) - 2 for p in ob.data.polygons)
    print('[GadCenter] exported %s tris=%d mats=%s dims_cm=%s' % (ob.name, tris, [m.name for m in ob.data.materials],
          [round(d * 100) for d in ob.dimensions]))
    bpy.ops.wm.save_as_mainfile(filepath=os.path.join(G.ROOT, 'Blend', 'GadgetCenter.blend'))
    print('[GadCenter] COMPLETE')


if __name__ == '__main__':
    main()
