"""Lobby wall kit for L_Lobby_Redesign (Blender 5.x, background).
blender -b --factory-startup --python build_walls.py

One mesh per wall, authored in UE world space (placed at the origin):
  SM_HubWall_North (+X, behind the stage gate), SM_HubWall_South (-X, behind the player start),
  SM_HubWall_East (+Y), SM_HubWall_West (-Y).
Measured from the lobby architecture (Logs/architecture_faces.json): inner wall planes x = +-1790, y = +-1490,
pale-blue clerestory windows z 970-1380 (gaps at +-575 on the long walls), navy beam from z 1465.
The kit splits the blank band below the windows: pillars, a yellow band under the windows, a navy line on top of the
existing lower panel band, and per-bay contents (boar monitor / raised panels with a vent).
Material slots: White, PanelWhite, BluePanel, Navy, Yellow, NeonBlue, Screen. Writes FBX/SM_HubWall_*.fbx, Blend/HubWalls.blend.
"""
import bpy, os, sys, math

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import build_gate as G

G.COLORS.update({'PanelWhite': (0.72, 0.77, 0.84), 'Screen': (0.01, 0.06, 0.25), 'BluePanel': (0.04, 0.22, 0.70)})

WALLS = {  # name: (plane, along range, pillar positions, bay contents)
    'North': (('x', 1790, -1), (-1520, 1520), [-1470, -500, 500, 1470], ['panels', 'panels', 'panels']),
    'South': (('x', -1790, 1), (-1520, 1520), [-1470, -500, 500, 1470], ['monitor', 'panels', 'monitor']),
    # the middle bays of East / West sit behind the Archive / Gadget Lab gates, so they stay panels
    'East': (('y', 1490, -1), (-1800, 1800), [-1740, -575, 575, 1740], ['panels', 'panels', 'panels']),
    'West': (('y', -1490, 1), (-1800, 1800), [-1740, -575, 575, 1740], ['monitor', 'panels', 'monitor']),
}
PILLAR_W, PILLAR_D, BEAM_Z = 110, 60, 1465
BAND_Z = (940, 965)
BASE_LINE_Z = (260, 274)
MID = (300, 900)


class Wall:
    def __init__(self, mb, plane):
        self.mb, (self.axis, self.w0, self.inward) = mb, plane

    def p(self, u, d, z):
        """u along the wall, d depth from the wall surface into the room, z up -> UE world."""
        w = self.w0 + self.inward * d
        return (w, u, z) if self.axis == 'x' else (u, w, z)

    def box(self, u0, u1, d0, d1, z0, z1, mat, front=None):
        P = self.p
        c = P((u0 + u1) / 2, (d0 + d1) / 2, (z0 + z1) / 2)
        quads = {'back': [(u0, d0, z0), (u1, d0, z0), (u1, d0, z1), (u0, d0, z1)],
                 'front': [(u0, d1, z0), (u1, d1, z0), (u1, d1, z1), (u0, d1, z1)],
                 'bottom': [(u0, d0, z0), (u1, d0, z0), (u1, d1, z0), (u0, d1, z0)],
                 'top': [(u0, d0, z1), (u1, d0, z1), (u1, d1, z1), (u0, d1, z1)],
                 'left': [(u0, d0, z0), (u0, d1, z0), (u0, d1, z1), (u0, d0, z1)],
                 'right': [(u1, d0, z0), (u1, d1, z0), (u1, d1, z1), (u1, d0, z1)]}
        for k, q in quads.items():
            if k == 'back':
                continue  # against the wall, never seen
            self.mb.poly([P(*v) for v in q], (front or mat) if k == 'front' else mat, c)

    def flat(self, pts_uz, d, mat):
        """Flat polygon facing into the room at depth d. pts_uz: (u, z)."""
        n = self.p(0, 1, 0)
        o = self.p(0, 0, 0)
        out = (n[0] - o[0], n[1] - o[1], 0)
        self.mb.face([self.p(u, d, z) for u, z in pts_uz], mat, out)


def pillar(W, u):
    h = PILLAR_W / 2
    W.box(u - h, u + h, 0, PILLAR_D, 0, BEAM_Z, 'White')
    W.box(u - h - 8, u + h + 8, 0, PILLAR_D + 10, 0, 70, 'Navy')
    W.box(u - h - 6, u + h + 6, 0, PILLAR_D + 6, BAND_Z[0] - 4, BAND_Z[1] + 4, 'Yellow')
    W.box(u - 12, u + 12, PILLAR_D, PILLAR_D + 3, 330, 880, 'NeonBlue')
    W.box(u - h - 4, u + h + 4, 0, PILLAR_D + 6, BEAM_Z - 50, BEAM_Z, 'Navy')


def monitor(W, c):
    W.box(c - 290, c + 290, 0, 18, 420, 810, 'Navy')
    W.box(c - 262, c + 262, 18, 20, 446, 784, 'Screen')
    k = 2.3
    W.flat([(c - 110 + u * k, 640 + v * k) for u, v in G.BOAR_HEAD], 21, 'NeonBlue')
    for i, h in enumerate((90, 150, 120, 200)):
        x = c + 70 + i * 45
        W.flat([(x, 520), (x + 28, 520), (x + 28, 520 + h), (x, 520 + h)], 21, 'NeonBlue')
    W.flat([(c - 230, 480), (c + 230, 480), (c + 230, 488), (c - 230, 488)], 21, 'NeonBlue')
    W.box(c - 40, c + 40, 0, 26, 380, 420, 'Navy')


def panels(W, a, b):
    gap = 24
    span = (b - a - 2 * gap) / 3
    for i in range(3):
        u0 = a + i * (span + gap)
        # the middle panel is a large blue colour field so the wall is not one white plane
        W.box(u0, u0 + span, 0, 8, MID[0] + 20, MID[1] - 20, 'BluePanel' if i == 1 else 'PanelWhite')
    c = (a + b) / 2
    W.box(c - 130, c + 130, 8, 16, 340, 470, 'Navy')
    for i in range(4):
        z = 360 + i * 28
        W.box(c - 112, c + 112, 16, 20, z, z + 10, 'White')


def build_wall(name):
    plane, (lo, hi), pillars, bays = WALLS[name]
    mb = G.MB('SM_HubWall_' + name)
    W = Wall(mb, plane)
    for u in pillars:
        pillar(W, u)
    edges = [lo] + pillars + [hi]
    inner = [(pillars[i] + PILLAR_W / 2, pillars[i + 1] - PILLAR_W / 2) for i in range(len(pillars) - 1)]
    for a, b in [(edges[0], pillars[0] - PILLAR_W / 2), (pillars[-1] + PILLAR_W / 2, edges[-1])] + inner:
        if b - a < 5:
            continue
        W.box(a, b, 0, 14, BAND_Z[0], BAND_Z[1], 'Yellow')
        W.box(a, b, 0, 10, BASE_LINE_Z[0], BASE_LINE_Z[1], 'Navy')
    for (a, b), kind in zip(inner, bays):
        if kind == 'monitor':
            monitor(W, (a + b) / 2)
        else:
            panels(W, a + 40, b - 40)
    return mb.finish()


def main():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    G.setup_render()
    for name in WALLS:
        ob = build_wall(name)
        G.export_fbx(ob)
        tris = sum(len(p.vertices) - 2 for p in ob.data.polygons)
        print('[HubWalls] exported %s tris=%d mats=%s' % (ob.name, tris, [m.name for m in ob.data.materials]))
    os.makedirs(os.path.join(G.ROOT, 'Blend'), exist_ok=True)
    bpy.ops.wm.save_as_mainfile(filepath=os.path.join(G.ROOT, 'Blend', 'HubWalls.blend'))
    print('[HubWalls] COMPLETE')


if __name__ == '__main__':
    main()
