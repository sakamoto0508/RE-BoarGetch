"""Central plaza dressing for L_Lobby_Redesign (Blender 5.x, background).
blender -b --factory-startup --python build_plaza.py

The walkable plaza stays the existing cylinders (their collision is kept, only their visuals are hidden in UE):
Port_PlazaOuter top z 22 (r 650), Port_PlazaInner top z 31 (r 580), Port_CenterDisc top z 36 (r 170),
Port_CenterInset top z 38 (r 140). This mesh rebuilds the look on the same heights (each top 0.5 - 1.5 cm above the
collision so it also covers the old flat colour surfaces lying on the deck at z 32).
  SM_HubPlaza_Dais        world space, origin at the plaza centre (no collision):
                          outer step: navy side with a neon strip, blue top band with yellow dashes, white arrows at
                          the four path mouths; chamfered white riser; deck with a navy outer band (radial seams and a
                          neon ring), white field, four direction sectors (+X stage: planet, -Y gadget lab: wrench,
                          +Y archive: star, -X entrance: plain, the existing boar emblem lies there), yellow chevrons;
                          centre: navy emitter ring with neon segments around the yellow hologram base.
  SM_HubPlaza_Projector   hologram projector, pivot on its base, aims along +X tilted up (placed around the centre).
Material slots: White, Navy, Yellow, NeonBlue, PanelWhite, BluePanel, Floor (the room floor tiles). Writes FBX/SM_HubPlaza_*.fbx, Blend/HubPlaza.blend.
"""
import bpy, os, sys, math

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import build_gate as G

G.COLORS.update({'PanelWhite': (0.72, 0.77, 0.84), 'BluePanel': (0.04, 0.22, 0.70), 'Floor': (0.86, 0.89, 0.93)})
N = 64
SECTORS = {0: 'planet', -90: 'wrench', 90: 'star', 180: None}  # yaw (deg) of each path: +X stage, -Y gadget, +Y archive, -X entrance
SECTOR_HALF = 24  # deg


def P(r, a, z):
    return (r * math.cos(a), r * math.sin(a), z)


def lathe(mb, prof, mats, n=N, a0=0.0, a1=2 * math.pi):
    """Surface of revolution of the (r, z) profile; outward = left normal of the profile direction."""
    for s in range(len(prof) - 1):
        (ra, za), (rb, zb) = prof[s], prof[s + 1]
        nr, nz = zb - za, -(rb - ra)
        for i in range(n):
            t0, t1 = a0 + (a1 - a0) * i / n, a0 + (a1 - a0) * (i + 1) / n
            tm = (t0 + t1) / 2
            pts = [P(ra, t0, za), P(ra, t1, za), P(rb, t1, zb), P(rb, t0, zb)]
            if ra < 1e-6:
                pts = [P(0, 0, za), P(rb, t1, zb), P(rb, t0, zb)]
            mb.face(pts, mats[s], (math.cos(tm) * nr, math.sin(tm) * nr, nz))


def band(mb, r0, r1, z, mat, a0, a1, n=8):
    """Flat annular sector (quads), facing up."""
    for i in range(n):
        t0, t1 = a0 + (a1 - a0) * i / n, a0 + (a1 - a0) * (i + 1) / n
        mb.face([P(r0, t0, z), P(r1, t0, z), P(r1, t1, z), P(r0, t1, z)], mat, (0, 0, 1))


def flat(mb, pts, z, mat):
    mb.face([(p[0], p[1], z) for p in pts], mat, (0, 0, 1))


def local(yaw, u, v):
    """(u along the path direction, v to its left) -> world (x, y)."""
    c, s = math.cos(math.radians(yaw)), math.sin(math.radians(yaw))
    return (u * c - v * s, u * s + v * c)


def chevron(mb, yaw, u, z, mat, w=46, d=26, t=14):
    for side in (-1, 1):
        pts = [local(yaw, u + d, 0), local(yaw, u, side * w), local(yaw, u - t, side * w), local(yaw, u + d - t, 0)]
        flat(mb, pts, z, mat)


def icon(mb, kind, yaw, u, z):
    if kind == 'planet':
        cu = u
        flat(mb, [local(yaw, cu + 26 * math.cos(2 * math.pi * k / 16), 26 * math.sin(2 * math.pi * k / 16)) for k in range(16)], z, 'NeonBlue')
        for k in range(20):
            t0, t1 = 2 * math.pi * k / 20, 2 * math.pi * (k + 1) / 20
            q = [(cu + 40 * math.cos(t0) * 0.6, 40 * math.sin(t0)), (cu + 48 * math.cos(t0) * 0.6, 48 * math.sin(t0)),
                 (cu + 48 * math.cos(t1) * 0.6, 48 * math.sin(t1)), (cu + 40 * math.cos(t1) * 0.6, 40 * math.sin(t1))]
            flat(mb, [local(yaw, a, b) for a, b in q], z + 0.1, 'Yellow')
    elif kind == 'star':
        pts = []
        for k in range(10):
            r = 40 if k % 2 == 0 else 17
            t = math.pi / 2 + math.pi * k / 5
            pts.append(local(yaw, u + r * math.sin(t), r * math.cos(t)))
        cen = local(yaw, u, 0)
        for k in range(10):  # fan from the centre keeps every triangle convex
            flat(mb, [cen, pts[k], pts[(k + 1) % 10]], z, 'Yellow')
    elif kind == 'wrench':
        q = [(-14, -38), (14, -38), (14, 26), (-14, 26)]
        flat(mb, [local(yaw, u + a, b) for b, a in q], z, 'Yellow')  # handle along u
        jaw = [(-36, 26), (36, 26), (36, 64), (14, 64), (14, 44), (-14, 44), (-14, 64), (-36, 64)]
        for a, b, c, d in ((0, 1, 4, 5), (0, 5, 6, 7), (1, 2, 3, 4)):
            flat(mb, [local(yaw, u + jaw[k][1], jaw[k][0]) for k in (a, b, c, d)], z, 'Yellow')


def build_dais():
    mb = G.MB('SM_HubPlaza_Dais')
    # outer step and riser (outside -> inside), deck top 32.5
    lathe(mb, [(661, 2), (661, 15), (655, 22.5), (596, 22.5), (591, 27), (586, 32.5), (584, 32.5)],
          ['Navy', 'Navy', 'BluePanel', 'White', 'White', 'Navy'])
    lathe(mb, [(661.6, 8), (661.6, 12)], ['NeonBlue'])
    mouths = [math.radians(y) for y in SECTORS]
    near_mouth = lambda t: min(abs((t - m + math.pi) % (2 * math.pi) - math.pi) for m in mouths) < math.radians(13)
    for k in range(40):  # yellow dashes on the step top, open at the four path mouths
        t0 = 2 * math.pi * k / 40 + 0.02
        t1 = t0 + 2 * math.pi / 40 * 0.55
        if near_mouth((t0 + t1) / 2):
            continue
        band(mb, 610, 642, 22.8, 'Yellow', t0, t1, 2)
    for yaw in SECTORS:  # white arrows at the mouths pointing out
        chevron(mb, yaw, 612, 22.9, 'White', w=34, d=20, t=11)
    # deck: navy outer band with radial seams and a neon ring
    band(mb, 500, 584, 32.5, 'Navy', 0, 2 * math.pi, N)
    for k in range(48):
        t = 2 * math.pi * k / 48
        band(mb, 512, 580, 32.7, 'PanelWhite', t - 0.004, t + 0.004, 1)
    band(mb, 503, 509, 32.8, 'NeonBlue', 0, 2 * math.pi, N)
    # white field with the four direction sectors
    band(mb, 212, 500, 32.5, 'Floor', 0, 2 * math.pi, N)  # same tiles as the room floor in UE
    band(mb, 356, 362, 32.7, 'PanelWhite', 0, 2 * math.pi, N)
    for yaw, kind in SECTORS.items():
        a = math.radians(yaw)
        h = math.radians(SECTOR_HALF)
        if kind is None:
            band(mb, 212, 236, 32.8, 'BluePanel', a - h, a + h, 6)  # entrance: thin lip only, under the boar emblem (z 33.2)
            continue
        # sectors sit 0.7 cm above the old z 32 flat surfaces (closer gaps flickered at a distance)
        band(mb, 236, 494, 33.2, 'BluePanel', a - h, a + h, 8)
        band(mb, 236, 494, 33.4, 'Navy', a - h, a - h + 0.03, 6)
        band(mb, 236, 494, 33.4, 'Navy', a + h - 0.03, a + h, 6)
        for u in (300, 350):
            chevron(mb, yaw, u, 33.6, 'Yellow')
        icon(mb, kind, yaw, 430, 33.6)
    # centre: emitter ring (neon segments) around the raised hologram base (CenterDisc 36 / CenterInset 38)
    # (the centre sits ~2 cm above the 36 / 38 collision so the old flat surfaces at z 39 stay covered)
    lathe(mb, [(212, 32.5), (212, 35.5), (208, 37.5), (176, 37.5)], ['Navy', 'Navy', 'Navy'])
    for k in range(18):
        t0 = 2 * math.pi * k / 18 + 0.03
        band(mb, 182, 202, 37.7, 'NeonBlue', t0, t0 + 2 * math.pi / 18 * 0.6, 2)
    lathe(mb, [(176, 37.5), (172, 39.6), (146, 39.6), (142, 39.8), (0, 39.8)], ['White', 'White', 'Navy', 'Yellow'])
    band(mb, 96, 102, 40.0, 'Navy', 0, 2 * math.pi, N)
    band(mb, 54, 58, 40.0, 'White', 0, 2 * math.pi, N)
    return mb.finish()


def build_projector():
    """Pivot on the floor; the lens aims along +X, tilted 35 deg up."""
    mb = G.MB('SM_HubPlaza_Projector')
    lathe(mb, [(16, 0), (16, 6), (13, 9), (0, 9)], ['Navy', 'Navy', 'Navy'], n=8)
    lathe(mb, [(9, 9), (9, 16), (0, 16)], ['Yellow', 'Yellow'], n=8)
    # housing: a chamfered box tilted up towards +X, lens on its +X face
    tilt = math.radians(35)
    L, W, H = 26.0, 18.0, 14.0
    def rot(x, y, z):  # pitch up around the hinge at (0, 0, 22)
        return (x * math.cos(tilt) - z * math.sin(tilt), y, 22 + x * math.sin(tilt) + z * math.cos(tilt))
    corners = [(x, y, z) for x in (-L / 2, L / 2) for y in (-W / 2, W / 2) for z in (-H / 2, H / 2)]
    quads = [(0, 1, 3, 2), (4, 5, 7, 6), (0, 1, 5, 4), (2, 3, 7, 6), (0, 2, 6, 4), (1, 3, 7, 5)]
    mats = ['White', 'White', 'White', 'White', 'White', 'White']
    c = rot(0, 0, 0)
    for qi, qd in enumerate(quads):
        mb.poly([rot(*corners[k]) for k in qd], mats[qi], c)
    # lens ring and glowing lens on the +X face
    for k in range(12):
        t0, t1 = 2 * math.pi * k / 12, 2 * math.pi * (k + 1) / 12
        ring = [rot(L / 2 + 0.6, 6 * math.cos(t0), 6 * math.sin(t0)), rot(L / 2 + 0.6, 7.5 * math.cos(t0), 7.5 * math.sin(t0)),
                rot(L / 2 + 0.6, 7.5 * math.cos(t1), 7.5 * math.sin(t1)), rot(L / 2 + 0.6, 6 * math.cos(t1), 6 * math.sin(t1))]
        mb.face(ring, 'Navy', (math.cos(tilt), 0, math.sin(tilt)))
    mb.face([rot(L / 2 + 0.7, 6 * math.cos(2 * math.pi * k / 12), 6 * math.sin(2 * math.pi * k / 12)) for k in range(12)],
            'NeonBlue', (math.cos(tilt), 0, math.sin(tilt)))
    # navy stripe and status light on top of the housing
    mb.face([rot(-L / 2 + 3, -W / 2 + 2, H / 2 + 0.3), rot(L / 2 - 6, -W / 2 + 2, H / 2 + 0.3),
             rot(L / 2 - 6, -W / 2 + 6, H / 2 + 0.3), rot(-L / 2 + 3, -W / 2 + 6, H / 2 + 0.3)], 'Navy',
            (-math.sin(tilt), 0, math.cos(tilt)))
    mb.face([rot(-L / 2 + 3, W / 2 - 6, H / 2 + 0.3), rot(-L / 2 + 7, W / 2 - 6, H / 2 + 0.3),
             rot(-L / 2 + 7, W / 2 - 2, H / 2 + 0.3), rot(-L / 2 + 3, W / 2 - 2, H / 2 + 0.3)], 'Yellow',
            (-math.sin(tilt), 0, math.cos(tilt)))
    return mb.finish()


def main():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    G.setup_render()
    for fn in (build_dais, build_projector):
        ob = fn()
        G.export_fbx(ob)
        tris = sum(len(p.vertices) - 2 for p in ob.data.polygons)
        print('[HubPlaza] exported %s tris=%d mats=%s dims_cm=%s' % (ob.name, tris, [m.name for m in ob.data.materials],
              [round(d * 100) for d in ob.dimensions]))
    bpy.ops.wm.save_as_mainfile(filepath=os.path.join(G.ROOT, 'Blend', 'HubPlaza.blend'))
    print('[HubPlaza] COMPLETE')


if __name__ == '__main__':
    main()
