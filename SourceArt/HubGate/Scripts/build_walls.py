"""Lobby wall kit for L_Lobby_Redesign (Blender 5.x, background).
blender -b --factory-startup --python build_walls.py

One mesh per wall, authored in UE world space (placed at the origin):
  SM_HubWall_North (+X, behind the stage gate), SM_HubWall_South (-X, behind the player start),
  SM_HubWall_East (+Y), SM_HubWall_West (-Y).
Measured from the lobby: inner wall planes x = +-1790, y = +-1490 (the white FallGuard face sits 10 cm in front),
parapet 130 cm high with its front 30 cm in front of the wall plane, clerestory windows from z 970, navy beam from z 1465.

Every part is a chamfered solid so the walls catch light on their edges like the low-poly stages:
- pillars: chamfered shaft, navy plinth with a yellow collar, recessed neon channel, yellow band, navy capital;
- bays: raised white panels (seam + fasteners) around a framed blue service panel (label plate, status lights,
  louvred vent), or a wall-mounted monitor (white shell, navy bezel, wall bracket, animated ScreenUI face with
  emissive boar / chart / gauge read-outs);
- skirting over the parapet (replaces the old primitive Ref_ wall dressing): navy kick base with a neon strip,
  framed blue fascia modules with vents, white chamfered cap rail.
Material slots: White, PanelWhite, BluePanel, Navy, Yellow, NeonBlue, ScreenUI (UV0 0..1 over each screen).
Writes FBX/SM_HubWall_*.fbx, Blend/HubWalls.blend.
"""
import bpy, os, sys, math

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import build_gate as G

G.COLORS.update({'PanelWhite': (0.72, 0.77, 0.84), 'BluePanel': (0.04, 0.22, 0.70), 'ScreenUI': (0.01, 0.05, 0.20)})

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
PARAPET_D, PARAPET_Z = 30, 130


class Wall:
    def __init__(self, mb, plane):
        self.mb, (self.axis, self.w0, self.inward) = mb, plane

    def p(self, u, d, z):
        """u along the wall, d depth from the wall surface into the room, z up -> UE world."""
        w = self.w0 + self.inward * d
        return (w, u, z) if self.axis == 'x' else (u, w, z)

    def normal(self, d=1.0, z=0.0):
        n, o = self.p(0, 1, 0), self.p(0, 0, 0)
        return (n[0] - o[0]) * d, (n[1] - o[1]) * d, z

    def box(self, u0, u1, d0, d1, z0, z1, mat, front=None):
        self.cbox(u0, u1, d0, d1, z0, z1, mat, 0.0, front)

    def cbox(self, u0, u1, d0, d1, z0, z1, mat, ch, front=None):
        """Box against the wall (no back face) whose front face is chamfered by ch on all four edges."""
        P, mb = self.p, self.mb
        ch = min(ch, (u1 - u0) * 0.45, (z1 - z0) * 0.45, (d1 - d0) * 0.9)
        c = P((u0 + u1) / 2, (d0 + d1) / 2, (z0 + z1) / 2)
        dm = d1 - ch
        outer = [(u0, z0), (u1, z0), (u1, z1), (u0, z1)]
        inner = [(u0 + ch, z0 + ch), (u1 - ch, z0 + ch), (u1 - ch, z1 - ch), (u0 + ch, z1 - ch)]
        for i in range(4):
            j = (i + 1) % 4
            mb.poly([P(outer[i][0], d0, outer[i][1]), P(outer[j][0], d0, outer[j][1]),
                     P(outer[j][0], dm, outer[j][1]), P(outer[i][0], dm, outer[i][1])], mat, c)
            if ch > 0:
                mb.poly([P(outer[i][0], dm, outer[i][1]), P(outer[j][0], dm, outer[j][1]),
                         P(inner[j][0], d1, inner[j][1]), P(inner[i][0], d1, inner[i][1])], mat, c)
        mb.poly([P(u, d1, z) for u, z in inner], front or mat, c)

    def prism(self, prof, z0, z1, mat, top=None):
        """Convex (u, d) profile extruded from z0 to z1; edges lying on the wall (d == 0) get no face."""
        P, mb = self.p, self.mb
        cu = sum(q[0] for q in prof) / len(prof)
        cd = sum(q[1] for q in prof) / len(prof)
        c = P(cu, cd, (z0 + z1) / 2)
        for i in range(len(prof)):
            a, b = prof[i], prof[(i + 1) % len(prof)]
            if a[1] <= 0.01 and b[1] <= 0.01:
                continue
            mb.poly([P(a[0], a[1], z0), P(b[0], b[1], z0), P(b[0], b[1], z1), P(a[0], a[1], z1)], mat, c)
        mb.poly([P(u, d, z0) for u, d in prof], mat, c)
        mb.poly([P(u, d, z1) for u, d in prof], top or mat, c)

    def flat(self, pts_uz, d, mat):
        """Flat polygon facing into the room at depth d. pts_uz: (u, z)."""
        self.mb.face([self.p(u, d, z) for u, z in pts_uz], mat, self.normal())

    def louvre(self, u0, u1, z0, z1, d_back, d_front, mat):
        """One vent slat: low edge at the front, high edge at the back, facing up into the room."""
        pts = [self.p(u0, d_front, z0), self.p(u1, d_front, z0), self.p(u1, d_back, z1), self.p(u0, d_back, z1)]
        self.mb.face(pts, mat, self.normal(1.0, 1.0))

    def ring(self, cu, cz, r0, r1, d, mat, a0=0.0, a1=360.0, seg=24):
        n = max(3, int(seg * (a1 - a0) / 360.0))
        for i in range(n):
            t0 = math.radians(a0 + (a1 - a0) * i / n)
            t1 = math.radians(a0 + (a1 - a0) * (i + 1) / n)
            self.flat([(cu + r0 * math.cos(t0), cz + r0 * math.sin(t0)), (cu + r1 * math.cos(t0), cz + r1 * math.sin(t0)),
                       (cu + r1 * math.cos(t1), cz + r1 * math.sin(t1)), (cu + r0 * math.cos(t1), cz + r0 * math.sin(t1))], d, mat)


def chamfered(hw, d, ch, u=0.0, grow=0.0):
    """(u, d) profile of a pillar-like shaft with its two front corners chamfered."""
    hw, d = hw + grow, d + grow
    return [(u - hw, 0), (u + hw, 0), (u + hw, d - ch), (u + hw - ch, d), (u - hw + ch, d), (u - hw, d - ch)]


def pillar(W, u):
    h = PILLAR_W / 2
    W.prism(chamfered(h, PILLAR_D, 12, u), 0, BEAM_Z, 'White')
    # plinth: navy block with a chamfered shoulder and a yellow collar above the parapet line
    W.prism(chamfered(h, PILLAR_D, 14, u, 9), 0, 150, 'Navy')
    W.prism(chamfered(h, PILLAR_D, 10, u, 5), 150, 158, 'Navy')
    W.prism(chamfered(h, PILLAR_D, 12, u, 3), 158, 170, 'Yellow')
    for z in (40, 110):
        for s in (-1, 1):
            W.cbox(u + s * 34 - 5, u + s * 34 + 5, PILLAR_D + 8, PILLAR_D + 11, z - 5, z + 5, 'White', 1.5)
    # recessed neon channel with yellow end caps
    W.cbox(u - 22, u + 22, PILLAR_D - 4, PILLAR_D + 1, 300, 900, 'Navy', 2)
    W.cbox(u - 9, u + 9, PILLAR_D + 1, PILLAR_D + 3, 322, 878, 'NeonBlue', 1)
    for z0 in (296, 892):
        W.cbox(u - 25, u + 25, PILLAR_D - 4, PILLAR_D + 4, z0, z0 + 12, 'Yellow', 2)
    W.prism(chamfered(h, PILLAR_D, 12, u, 6), BAND_Z[0] - 4, BAND_Z[1] + 4, 'Yellow')
    # capital: two stepped navy blocks under the beam, with fasteners
    W.prism(chamfered(h, PILLAR_D, 12, u, 4), BEAM_Z - 70, BEAM_Z, 'Navy')
    W.prism(chamfered(h, PILLAR_D, 12, u, 8), BEAM_Z - 22, BEAM_Z, 'Navy')
    for s in (-1, 1):
        W.cbox(u + s * 30 - 5, u + s * 30 + 5, PILLAR_D + 4, PILLAR_D + 7, BEAM_Z - 50, BEAM_Z - 40, 'White', 1.5)


def vent(W, u0, u1, z0, z1, d, housing='Navy', slat='White'):
    W.cbox(u0, u1, d, d + 7, z0, z1, housing, 2.5)
    n = max(3, int((z1 - z0 - 16) / 16))
    step = (z1 - z0 - 16) / n
    for i in range(n):
        z = z0 + 8 + i * step
        W.louvre(u0 + 8, u1 - 8, z + 2, z + step - 2, d + 7.2, d + 10, slat)


def screen_ui(W, c):
    """Read-outs floating 1 cm in front of the screen face (screen spans c +-258, z 452..778)."""
    d = 78.2
    k = 2.0
    W.flat([(c - 130 + u * k, 650 + v * k) for u, v in G.BOAR_HEAD], d, 'NeonBlue')
    hu, hz = lambda u: c - 130 + u * k, lambda v: 650 + v * k
    W.flat([(hu(-30), hz(18)), (hu(-14), hz(18)), (hu(-14), hz(8)), (hu(-30), hz(8))], d + 0.2, 'Navy')  # eye
    W.flat([(hu(-52), hz(-16)), (hu(-36), hz(-20)), (hu(-58), hz(-38))], d + 0.2, 'White')  # tusk
    W.flat([(hu(10), hz(30)), (hu(30), hz(29)), (hu(22), hz(48))], d + 0.2, 'BluePanel')  # inner ear
    for i, h in enumerate((70, 120, 95, 160, 135)):
        x = c + 40 + i * 34
        W.flat([(x, 520), (x + 22, 520), (x + 22, 520 + h), (x, 520 + h)], d, 'NeonBlue')
    W.flat([(c + 30, 508), (c + 222, 508), (c + 222, 513), (c + 30, 513)], d, 'NeonBlue')
    W.ring(c + 190, 722, 30, 40, d, 'NeonBlue', -40, 230, 28)
    W.ring(c + 190, 722, 30, 40, d, 'Yellow', 230, 320, 8)
    for i, w in enumerate((90, 60, 74)):
        z = 760 - i * 14
        W.flat([(c - 236, z), (c - 236 + w, z), (c - 236 + w, z + 5), (c - 236, z + 5)], d, 'NeonBlue')
    W.flat([(c - 236, 478), (c - 40, 478), (c - 40, 484), (c - 236, 484)], d, 'NeonBlue')
    W.flat([(c - 236, 478), (c - 236 + 120, 478), (c - 236 + 120, 484), (c - 236, 484)], d + 0.2, 'Yellow')
    L, t = 30, 4
    for su, sz in ((-1, -1), (1, -1), (1, 1), (-1, 1)):
        cu, cz = c + su * 250, 615 + sz * 155
        W.flat([(cu, cz), (cu - su * L, cz), (cu - su * L, cz - sz * t), (cu, cz - sz * t)], d, 'NeonBlue')
        W.flat([(cu, cz), (cu - su * t, cz), (cu - su * t, cz - sz * L), (cu, cz - sz * L)], d, 'NeonBlue')


def monitor(W, c):
    # wall bracket: plate + two arms holding the screen 40 cm off the wall
    W.cbox(c - 90, c + 90, 0, 6, 555, 685, 'Navy', 2)
    for s in (-1, 1):
        W.cbox(c + s * 45 - 14, c + s * 45 + 14, 6, 42, 590, 650, 'Navy', 3)
    W.cbox(c - 290, c + 290, 40, 66, 420, 810, 'White', 9)
    W.cbox(c - 280, c + 280, 64, 76, 428, 802, 'Navy', 5)
    W.flat([(c - 258, 452), (c + 258, 452), (c + 258, 778), (c - 258, 778)], 76.4, 'ScreenUI')
    # bezel lip around the screen so it reads recessed
    for u0, u1, z0, z1 in ((c - 264, c + 264, 446, 452), (c - 264, c + 264, 778, 784),
                           (c - 264, c - 258, 452, 778), (c + 258, c + 264, 452, 778)):
        W.box(u0, u1, 76, 78, z0, z1, 'Navy')
    screen_ui(W, c)
    for i, m in enumerate(('NeonBlue', 'NeonBlue', 'Yellow')):
        u = c + 200 + i * 20
        W.cbox(u - 5, u + 5, 76, 78.5, 434, 442, m, 1)
    W.cbox(c - 60, c + 60, 76, 77.5, 433, 443, 'White', 1)  # name plate on the chin
    W.cbox(c - 290, c - 200, 62, 70, 802, 812, 'Yellow', 2)  # yellow corner tabs on the shell
    W.cbox(c + 200, c + 290, 62, 70, 802, 812, 'Yellow', 2)


def white_panel(W, u0, u1, z0, z1):
    W.cbox(u0, u1, 0, 10, z0, z1, 'PanelWhite', 4)
    zs = z0 + (z1 - z0) * 0.62
    W.box(u0 + 14, u1 - 14, 9.6, 10.4, zs - 3, zs + 3, 'Navy')  # seam groove
    for u in (u0 + 18, u1 - 18):
        for z in (z0 + 18, z1 - 18):
            W.cbox(u - 4, u + 4, 9.5, 11.5, z - 4, z + 4, 'Navy', 1)
    W.cbox(u0 + 26, u0 + 86, 9.6, 11.2, z0 + 30, z0 + 36, 'NeonBlue', 1)


def blue_panel(W, u0, u1, z0, z1):
    c = (u0 + u1) / 2
    W.cbox(u0, u1, 0, 8, z0, z1, 'Navy', 4)
    W.cbox(u0 + 16, u1 - 16, 8, 13, 500, z1 - 16, 'BluePanel', 3)
    W.cbox(c - 80, c + 80, 13, 15, z1 - 70, z1 - 34, 'White', 1.5)  # label plate
    W.cbox(c - 80, c - 64, 15, 16, z1 - 70, z1 - 34, 'Yellow', 0.8)
    for i, m in enumerate(('NeonBlue', 'NeonBlue', 'Yellow')):
        u = c + 26 + i * 20
        W.cbox(u - 6, u + 6, 13, 15.5, z1 - 110, z1 - 98, m, 1)
    for i in range(3):  # cable-tray ribs
        z = 560 + i * 60
        W.cbox(u0 + 34, u1 - 34, 13, 15, z, z + 8, 'Navy', 1.5)
    vent(W, u0 + 24, u1 - 24, z0 + 24, 480, 8)
    W.cbox(u0 + 24, u0 + 64, 15, 16, z0 + 8, z0 + 18, 'Yellow', 1)


def panels(W, a, b):
    gap = 24
    span = (b - a - 2 * gap) / 3
    for i in range(3):
        u0 = a + i * (span + gap)
        if i == 1:
            blue_panel(W, u0, u0 + span, MID[0] + 20, MID[1] - 20)
        else:
            white_panel(W, u0, u0 + span, MID[0] + 20, MID[1] - 20)


def skirting(W, a, b):
    """Dress the 130 cm parapet between two pillars: kick base + neon, fascia modules, cap rail."""
    d0 = PARAPET_D
    W.cbox(a, b, d0 - 2, d0 + 14, 0, 26, 'Navy', 3)
    W.box(a + 4, b - 4, d0 + 6, d0 + 9, 26, 31, 'NeonBlue')
    W.cbox(a, b, d0 - 2, d0 + 4, 31, 114, 'White', 1.5)
    n = max(1, round((b - a) / 230))
    w = (b - a) / n
    for i in range(n):
        u0, u1 = a + i * w + 10, a + (i + 1) * w - 10
        if n >= 3 and i % 3 == 1:
            W.cbox(u0, u1, d0 + 4, d0 + 8, 38, 106, 'BluePanel', 2)
            vent(W, u0 + 24, u1 - 24, 46, 98, d0 + 8, 'Navy', 'White')
        else:
            W.cbox(u0, u1, d0 + 4, d0 + 10, 38, 106, 'BluePanel', 3)
            W.cbox(u0 + 12, u0 + 40, d0 + 10, d0 + 11.5, 92, 98, 'Yellow', 1)
    W.box(a, b, d0 + 2, d0 + 14, 110, 114, 'Navy')
    W.cbox(a, b, d0 - 12, d0 + 22, 114, 136, 'White', 6)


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
        W.cbox(a, b, 0, 14, BAND_Z[0], BAND_Z[1], 'Yellow', 3)
        W.cbox(a, b, 0, 10, BASE_LINE_Z[0], BASE_LINE_Z[1], 'Navy', 2)
        skirting(W, a + 12, b - 12)
    for (a, b), kind in zip(inner, bays):
        if kind == 'monitor':
            monitor(W, (a + b) / 2)
        else:
            panels(W, a + 40, b - 40)
    ob = mb.finish()
    screen_uvs(ob)
    return ob


def screen_uvs(ob):
    """UV0 0..1 over each ScreenUI quad (U along the wall, V up; the UE importer flips V, so V 0 ends up on top)."""
    me = ob.data
    idx = [i for i, m in enumerate(me.materials) if m.name == 'ScreenUI']
    if not idx:
        return
    uv = me.uv_layers.active.data
    for poly in me.polygons:
        if poly.material_index != idx[0]:
            continue
        cos = [me.vertices[me.loops[li].vertex_index].co for li in poly.loop_indices]
        along = 0 if abs(poly.normal.y) > abs(poly.normal.x) else 1
        us, zs = [co[along] for co in cos], [co.z for co in cos]
        for li, co in zip(poly.loop_indices, cos):
            uv[li].uv = ((co[along] - min(us)) / (max(us) - min(us)), (co.z - min(zs)) / (max(zs) - min(zs)))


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
