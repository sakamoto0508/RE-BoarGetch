"""Lobby gate series builder: Stage Select / Gadget Lab / Archive (Blender 5.x, background).
blender -b --factory-startup --python build_lobby_gates.py -- [--no-render]

Gate = the physical housing only (frame, base, machinery, 3D emblems). The portal field is NOT built here:
every gate carries the same portal opening (500 x 625 cm reference, semicircular top) scaled by GATE_SCALE,
and a SOCKET_PortalBase at the opening's floor centre on the portal plane (local YZ, X = through-axis).
Axes follow the existing SM_HubGate_Stage: UE cm, -X = front (player side), origin on the floor at the
opening centre. See gate_kit.py for the conversion.

Outputs (paths relative to SourceArt/HubGate):
  Blend/HubGates_Series.blend      editable source (collections per gate, moving parts with pivots, previews)
  FBX/Gates/<mesh>.fbx             one static mesh per file, moving parts exported at their pivot
  Screenshots/gates/*.png          front / 3-4 / side / back per gate, lineup and lobby-layout comparisons
  Logs/build_lobby_gates.json      tris, slots, sizes, sockets, part placements, mesh checks
"""
import bpy, math, os, sys, json
from mathutils import Vector, Matrix

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import importlib
import gate_kit as K
importlib.reload(K)
from gate_kit import T, Rx, Ry, Rz, S

ROOT = os.path.dirname(HERE)
PROJECT = os.path.dirname(os.path.dirname(ROOT))
argv = sys.argv[sys.argv.index('--') + 1:] if '--' in sys.argv else []
RENDER = '--no-render' not in argv
BOAR_FBX = os.path.join(PROJECT, 'SourceArt', 'Boar', 'UEExport', 'Boar_Mesh.fbx')

# Common portal reference: opening 500 x 625 cm at scale 1, bottom on the dais top.
PORTAL_W, PORTAL_H, DAIS_TOP = 500.0, 625.0, 20.0
BEVEL = 4.0   # common chamfer for the housings

REPORT = {'portal_reference': {'width_cm': PORTAL_W, 'height_cm': PORTAL_H, 'shape': 'rectangle + semicircular top',
                               'bottom_z_cm': DAIS_TOP, 'plane': 'local YZ through X=0, through-axis +X (front is -X)'},
          'gates': {}, 'meshes': {}}


# =============================================================================================== shared frame
class Frame:
    def __init__(self, scale, t, D, zb, zs):
        self.s = scale
        self.w, self.h = PORTAL_W * scale, PORTAL_H * scale
        self.t, self.D, self.zb, self.zs = t, D, zb, zs
        self.z0 = DAIS_TOP
        self.zc = self.z0 + self.h - self.w / 2
        self.R = self.w / 2
        self.top_outer = self.zc + self.R + t

    def st_leg(self, side, z):
        return ('leg', side, z)

    def point(self, st, off):
        r = self.R + off
        if st[0] == 'leg':
            return (st[1] * r, st[2])
        a = math.radians(st[1])
        return (r * math.cos(a), self.zc + r * math.sin(a))

    def arc(self, a0, a1, step=11.25):
        n = max(1, int(round((a1 - a0) / step)))
        return [('arc', a0 + (a1 - a0) * i / n) for i in range(n + 1)]

    def stations(self, z_from):
        right = [self.st_leg(1, z_from), self.st_leg(1, self.zs), self.st_leg(1, self.zc)]
        left = [self.st_leg(-1, self.zc), self.st_leg(-1, self.zs), self.st_leg(-1, z_from)]
        return right[:-1] + self.arc(0, 180) + left[1:]

    def curve(self, sts, off):
        return [self.point(s, off) for s in sts]

    def segments(self):
        zb, zs, zc = self.zb, self.zs, self.zc
        return [('lowR', [self.st_leg(1, zb), self.st_leg(1, zs)]),
                ('upR', [self.st_leg(1, zs)] + self.arc(0, 50)),
                ('top', self.arc(50, 130)),
                ('upL', self.arc(130, 180) + [self.st_leg(-1, zs)]),
                ('lowL', [self.st_leg(-1, zs), self.st_leg(-1, zb)])]


def add_frame(p, F, low_mat='Blue'):
    """Thick transfer-device frame: front/back shells split into 5 panels (chamfer grooves between them),
    recessed navy core, cyan lip round the opening, cyan light strips, yellow couplings at the panel joints."""
    D, t = F.D, F.t
    xf0, xf1 = -D / 2, -D / 2 + 0.4 * D
    xb0, xb1 = D / 2 - 0.4 * D, D / 2
    for name, sts in F.segments():
        # two-tone shell: wide inner face + stepped-back outer rim (reads as a moulded casing from afar)
        inner, mid, outer = F.curve(sts, 0.0), F.curve(sts, 0.68 * t), F.curve(sts, t)
        low = name.startswith('low')
        face, rim = (low_mat, 'Navy') if low else ('White', 'Blue')
        for x0, x1, rx0, rx1 in ((xf0, xf1, xf0 + 6, xf1), (xb0, xb1, xb0, xb1 - 6)):
            p.add(K.band(inner, mid, x0, x1), face, bevel=BEVEL * 1.6)
            p.add(K.band(F.curve(sts, 0.68 * t - 4), outer, rx0, rx1), rim, bevel=BEVEL * 1.2)
    allst = F.stations(F.zb)
    p.add(K.band(F.curve(allst, 2.0), F.curve(allst, t - 14.0), -0.14 * D, 0.14 * D), 'Navy')
    lipst = F.stations(F.z0)
    p.add(K.band(F.curve(lipst, -7.0), F.curve(lipst, 10.0), -0.07 * D, 0.07 * D), 'Cyan', bevel=1.5)
    # cyan light strips on the front of the upper legs
    for side in (1, -1):
        sts = [F.st_leg(side, F.zs + 22), F.st_leg(side, F.zc - 8)]
        p.add(K.band(F.curve(sts, t * 0.36), F.curve(sts, t * 0.58), -D / 2 - 1.5, -D / 2 + 3), 'Cyan', bevel=1.0)
    # yellow couplings at the panel joints (wrap front, outside and back)
    for a, z in ((0, F.zs), (180, F.zs), (50, None), (130, None)):
        rc = (4 + t + 8) / 2
        if z is None:
            ar = math.radians(a)
            c = (0, (F.R + rc) * math.cos(ar), F.zc + (F.R + rc) * math.sin(ar))
        else:
            c = (0, (F.R + rc) * (1 if a == 0 else -1), z)
        p.add(K.box(D + 10, t + 4, 34 * F.s + 6), 'Yellow', T(*c) @ Rx(a), bevel=BEVEL)


def add_dais(p, r, segs=32):
    """Circular transfer pedestal the player steps onto: white top, yellow rim, cyan ring, navy footing."""
    p.add(K.lathe([(r, 0), (r, DAIS_TOP - 6), (r - 6, DAIS_TOP)], segs),
          K.by_normal(default='Yellow', top='White', bottom='Navy'), bevel=0)
    p.add(K.annulus(r * 0.62, r * 0.62 + 10, DAIS_TOP - 1, DAIS_TOP + 1.2, segs), 'Cyan')
    p.add(K.annulus(r * 0.86, r * 0.86 + 6, DAIS_TOP - 1, DAIS_TOP + 0.8, segs), 'Navy')
    p.add(K.lathe([(r + 8, 0), (r + 8, 4)], segs), 'Navy')
    pts = [(r * math.cos(2 * math.pi * i / 8), r * math.sin(2 * math.pi * i / 8), z) for i in range(8) for z in (0, DAIS_TOP)]
    p.collide_hull(pts)


def add_base_block(p, F, side, y_in, y_out, depth, panel='Blue'):
    """Navy machine block the frame leg stands on, with a recessed blue panel and a yellow belt."""
    b = K.box_span(-depth / 2, depth / 2, side * y_in, side * y_out, 0, F.zb)
    K.bevel_sharp(b, BEVEL)
    for f in b.faces:
        f.material_index = K.MI['Navy']
    K.inset_face(b, (-1, 0, 0), panel, 10, 3)
    K.inset_face(b, (1, 0, 0), panel, 10, 3)
    p.add(b, None, keep_mats=True)
    p.add(K.box_span(-depth / 2 - 2, depth / 2 + 2, side * (y_in + 1), side * (y_out + 2), F.zb - 16, F.zb - 6),
          'Yellow', bevel=1.5)
    p.collide_box(-depth / 2, depth / 2, min(side * y_in, side * y_out), max(side * y_in, side * y_out), 0, F.zb)


def frame_collision(p, F):
    for side in (1, -1):
        y0, y1 = sorted((side * F.R, side * (F.R + F.t)))
        p.collide_box(-F.D / 2, F.D / 2, y0, y1, F.zb, F.zc)
    p.collide_box(-F.D / 2, F.D / 2, -F.R - F.t, F.R + F.t, F.zc + F.R, F.top_outer)


def portal_socket(p, F):
    p.socket('PortalBase', T(0, 0, F.z0))
    p.socket('PortalCenter', T(0, 0, F.z0 + F.h / 2))


# =============================================================================================== stage select
def build_stage(col):
    F = Frame(1.0, t=120, D=110, zb=60, zs=250)
    p = K.Part('SM_HubGate_StageSelect')
    add_frame(p, F, low_mat='Blue')
    frame_collision(p, F)
    add_dais(p, 280)
    for side in (1, -1):
        add_base_block(p, F, side, F.R - 6, F.R + F.t + 40, F.D + 50)
    # wide navy plinth tying the machine together + yellow kick strip
    p.add(K.box_span(-115, 115, -585, 585, 0, 10), 'Navy', bevel=3)
    p.add(K.box_span(-121, -113, -585, 585, 0, 12), 'Yellow', bevel=1.5)
    for side in (1, -1):
        # pylon carrying the round energy supply unit
        py = K.box_span(-60, 60, side * 425, side * 545, 0, 250)
        K.bevel_sharp(py, BEVEL * 1.5)
        for f in py.faces:
            f.material_index = K.MI['Navy']
        K.inset_face(py, (-1, 0, 0), 'Blue', 12, 4)
        K.inset_face(py, (1, 0, 0), 'Blue', 12, 4)
        p.add(py, None, keep_mats=True)
        p.add(K.box_span(-62, -54, side * 478, side * 492, 40, 200), 'Cyan', bevel=1)
        p.add(K.box_span(-66, 66, side * 419, side * 551, 238, 256), 'White', bevel=BEVEL)
        p.collide_box(-60, 60, min(side * 425, side * 545), max(side * 425, side * 545), 0, 250)
        # energy supply drum (axis X, face to the front)
        M = T(0, side * 485, 335) @ Ry(-90)       # local +Z -> -X (front)
        p.add(K.cyl(100, 90, 32), K.by_normal(default='White', top='White', bottom='Navy'), M, bevel=6)
        p.add(K.cyl(84, 8, 32, z0=44), 'Navy', M, bevel=2)
        p.add(K.cyl(66, 6, 32, z0=48), 'Cyan', M, bevel=1.5)
        p.add(K.torus(75, 4, 32, 6), 'Yellow', M @ T(0, 0, 52))
        p.add(K.cyl(26, 12, 16, z0=50), 'White', M, bevel=3)
        p.add(K.cyl(84, 8, 32, z0=-52), 'Navy', M, bevel=2)
        p.add(K.cyl(22, 10, 16, z0=-60), 'Yellow', M, bevel=2)
        ya, yb = sorted((side * 385, side * 585))
        p.collide_box(-50, 50, ya, yb, 235, 435)
        # yellow couplers between drum and frame
        for z in (305, 365):
            p.add(K.box_span(-28, 28, side * (F.R + F.t - 8), side * 392, z - 14, z + 14), 'Yellow', bevel=3)
        # rear service housing (keeps the back side finished)
        rb = K.box_span(F.D / 2 - 6, F.D / 2 + 34, side * (F.R + 12), side * (F.R + F.t - 12), F.zb, F.zb + 150)
        K.bevel_sharp(rb, BEVEL)
        for f in rb.faces:
            f.material_index = K.MI['Navy']
        K.inset_face(rb, (1, 0, 0), 'Cyan', 18, 2)
        p.add(rb, None, keep_mats=True)
    # crown cradle carrying the energy ring and the planet orbit symbol
    ct = F.top_outer
    p.add(K.box_span(-F.D / 2 - 10, F.D / 2 + 10, -125, 125, ct - 40, ct + 30), K.by_normal(default='Navy', top='White'),
          bevel=BEVEL * 1.5)
    p.add(K.box_span(-F.D / 2 - 13, -F.D / 2 - 8, -90, 90, ct - 20, ct + 8), 'Cyan', bevel=1)
    ring_z = ct + 110
    for k in range(4):
        a = math.radians(45 + 90 * k)
        p.add(K.rod((math.cos(a) * 55, math.sin(a) * 95, ct + 28), (math.cos(a) * 196, math.sin(a) * 196, ring_z - 18), 9, 10),
              'Yellow')
    p.add(K.lathe([(46, ct + 28), (40, ct + 40), (20, ct + 52), (16, ring_z + 2), (24, ring_z + 8), (24, ring_z + 14)], 16),
          'Navy', bevel=2)
    portal_socket(p, F)
    p.socket('EnergyRing', T(0, 0, ring_z))
    p.socket('PlanetSymbol', T(0, 0, ring_z + 66))
    main = p.finish(col)

    ring = K.Part('SM_HubGate_StageSelect_EnergyRing')
    ring.add(K.torus(210, 24, 40, 10), 'White')
    ring.add(K.torus(210, 9, 40, 8), 'Cyan', T(0, 0, -21))
    for k in range(4):
        a = 45 + 90 * k
        ring.add(K.box(64, 70, 64), K.by_normal(default='Yellow', bottom='Cyan'), Rz(a) @ T(210, 0, 0), bevel=BEVEL * 1.5)
    for k in range(8):
        a = 22.5 + 45 * k
        ring.add(K.cyl(9, 8, 10, z0=-34), 'Cyan', Rz(a) @ T(210, 0, 0), bevel=1)
    ring_ob = ring.finish(col)

    planet = K.Part('SM_HubGate_StageSelect_PlanetSymbol')
    planet.add(K.sphere(52, 2), 'Blue')
    planet.add(K.torus(86, 5, 40, 8), 'Yellow', Rx(24) @ Ry(-12))
    planet.add(K.torus(100, 3.5, 40, 6), 'White', Rx(-30) @ Ry(20))
    moon = Rx(24) @ Ry(-12) @ T(86 * math.cos(math.radians(140)), 86 * math.sin(math.radians(140)), 0)
    planet.add(K.sphere(13, 1), 'White', moon)
    planet.add(K.sphere(9, 1), 'Cyan', Rx(-30) @ Ry(20) @ T(100 * math.cos(math.radians(-60)), 100 * math.sin(math.radians(-60)), 0))
    planet_ob = planet.finish(col)

    parts = {ring_ob.name: T(0, 0, ring_z), planet_ob.name: T(0, 0, ring_z + 66)}
    for ob, M in ((ring_ob, parts[ring_ob.name]), (planet_ob, parts[planet_ob.name])):
        ob.matrix_world = K.ue_to_blender_matrix(M)
    return F, [p, ring, planet], parts


# =============================================================================================== side gates: shared base
SIDE = dict(scale=0.8, t=96, D=90, zb=110, zs=200)


def add_cabinet(p, F, side, y_in, y_out, depth, front):
    """Tool-chest style cabinet the side frames stand on. front: 'drawers' | 'records' | 'plaques'."""
    ya, yb = sorted((side * y_in, side * y_out))
    b = K.box_span(-depth / 2, depth / 2, ya, yb, 0, F.zb)
    K.bevel_sharp(b, BEVEL)
    for f in b.faces:
        f.material_index = K.MI['Navy']
    K.inset_face(b, (1, 0, 0), 'Blue', 12, 3)
    K.inset_face(b, (0, side, 0), 'Blue', 12, 3)
    p.add(b, None, keep_mats=True)
    p.add(K.box_span(-depth / 2 - 4, depth / 2 + 4, ya - 2, yb + 2, F.zb - 8, F.zb + 4), 'Yellow', bevel=2)  # worktop
    p.add(K.box_span(-depth / 2 - 3, depth / 2 + 3, ya - 1, yb + 1, 0, 8), 'Navy', bevel=2)                 # kick
    xf = -depth / 2
    width = yb - ya
    if front == 'drawers':
        for row, (z0, z1) in enumerate(((14, 40), (44, 68), (72, 94))):
            for colk in range(2):
                y0 = ya + 10 + colk * (width - 20) / 2 + 3
                y1 = ya + 10 + (colk + 1) * (width - 20) / 2 - 3
                p.add(K.box_span(xf - 4, xf + 2, y0, y1, z0, z1), 'White', bevel=1.5)
                p.add(K.box_span(xf - 9, xf - 3, (y0 + y1) / 2 - 16, (y0 + y1) / 2 + 16, z1 - 10, z1 - 5), 'Yellow', bevel=1)
    elif front == 'records':
        p.add(K.box_span(xf - 3, xf + 2, ya + 10, yb - 10, 14, 96), 'Navy', bevel=1.5)
        n = 9
        for k in range(n):
            y0 = ya + 16 + k * (width - 32) / n + 2
            y1 = ya + 16 + (k + 1) * (width - 32) / n - 2
            h = 60 + (k * 7) % 16
            p.add(K.box_span(xf - 7, xf + 1, y0, y1, 20, 20 + h), ['Blue', 'Yellow', 'White'][k % 3], bevel=1.2)
    elif front == 'plaques':
        p.add(K.box_span(xf - 3, xf + 2, ya + 10, yb - 10, 14, 96), 'Blue', bevel=1.5)
        for k in range(3):
            yc = ya + width * (k + 1) / 4
            p.add(K.prism(K.star_poly(15, 6.5), xf - 9, xf - 2), 'Yellow', T(0, yc, 56), bevel=1.0, angle=60)
    p.collide_box(-depth / 2, depth / 2, ya, yb, 0, F.zb)


def side_frame_base(p, F, front_l, front_r, y_out):
    add_frame(p, F, low_mat='Blue')
    frame_collision(p, F)
    add_dais(p, 228)
    add_cabinet(p, F, -1, F.R - 4, y_out, 160, front_l)
    add_cabinet(p, F, 1, F.R - 4, y_out, 160, front_r)
    p.add(K.box_span(-96, 96, -y_out - 8, y_out + 8, 0, 6), 'Navy', bevel=2)
    portal_socket(p, F)


# =============================================================================================== gadget lab
ARM = dict(L1=150.0, L2=125.0, GL=48.0, shoulder=74.0)


def arm_parts(col):
    """Robot maintenance arm: 4 meshes, each authored at its own pivot, shared by the left and right arms."""
    base = K.Part('SM_HubGate_GadgetLab_ArmBase')
    base.add(K.lathe([(36, 0), (36, 10), (30, 16)], 20), 'Navy', bevel=0)
    base.add(K.lathe([(28, 14), (28, 44), (22, 52)], 20), 'Yellow', bevel=2)
    for sx in (-1, 1):
        base.add(K.box_span(sx * 22, sx * 31, -18, 18, 44, 96), 'Navy', bevel=2.5)
    base.socket('Shoulder', T(0, 0, ARM['shoulder']))
    up = K.Part('SM_HubGate_GadgetLab_ArmUpper')
    up.add(K.cyl(25, 42, 16), 'Yellow', Ry(90), bevel=2.5)
    up.add(K.cyl(12, 52, 12), 'Navy', Ry(90), bevel=1)
    b = K.box_span(-19, 19, -18, 18, 14, ARM['L1'] - 8)
    K.bevel_sharp(b, BEVEL)
    for f in b.faces:
        f.material_index = K.MI['White']
    K.inset_face(b, (1, 0, 0), 'Blue', 4, 2)
    K.inset_face(b, (-1, 0, 0), 'Blue', 4, 2)
    up.add(b, None, keep_mats=True)
    for sx in (-1, 1):
        up.add(K.box_span(sx * 21, sx * 29, -18, 18, ARM['L1'] - 30, ARM['L1'] + 22), 'Navy', bevel=2.5)
    up.socket('Elbow', T(0, 0, ARM['L1']))
    fo = K.Part('SM_HubGate_GadgetLab_ArmFore')
    fo.add(K.cyl(21, 40, 16), 'Yellow', Ry(90), bevel=2.5)
    fo.add(K.box_span(-15, 15, -15, 15, 10, ARM['L2'] - 12), 'White', bevel=3.5)
    fo.add(K.box_span(-16.5, 16.5, -10, 10, 34, ARM['L2'] - 34), 'Blue', bevel=1.5)
    fo.add(K.lathe([(19, ARM['L2'] - 18), (19, ARM['L2'] - 2), (14, ARM['L2'] + 2)], 16), 'Navy', bevel=1)
    fo.socket('Wrist', T(0, 0, ARM['L2']))
    gr = K.Part('SM_HubGate_GadgetLab_ArmGripper')
    gr.add(K.cyl(19, 10, 16, z0=0), 'Yellow', bevel=2)
    gr.add(K.box_span(-25, 25, -13, 13, 9, 24), 'Navy', bevel=3)
    for sx in (-1, 1):
        gr.add(K.box_span(-5, 5, -10, 10, 0, 26), 'Navy', T(sx * 17, 0, 22) @ Ry(-sx * 10), bevel=1.5)
        gr.add(K.box_span(-6, 6, -11, 11, 24, 30), 'Yellow', T(sx * 17, 0, 22) @ Ry(-sx * 10), bevel=1.5)
    parts = [base, up, fo, gr]
    obs = [x.finish(col) for x in parts]
    return parts, obs


def solve_arm(F, mount_y, mount_z, phi_deg):
    """2-link IK in the arm plane (local y = inwards, z = up). The gripper stops 6 cm off the frame surface."""
    zc, Rout = F.zc, F.R + F.t
    phi = math.radians(phi_deg)
    surf_r = Rout + ARM['GL'] + 6
    wy, wz = -surf_r * math.cos(phi), zc + surf_r * math.sin(phi)      # world, left side
    Wl = Vector((wy - mount_y, wz - mount_z))                            # local (y inwards since mount_y < 0)
    Sl = Vector((0.0, ARM['shoulder']))
    d = Wl - Sl
    L1, L2 = ARM['L1'], ARM['L2']
    dist = min(d.length, L1 + L2 - 1)
    base_ang = math.atan2(d.x, d.y)
    a = math.acos((L1 * L1 + dist * dist - L2 * L2) / (2 * L1 * dist))
    th1 = base_ang - a                                                   # elbow bends outwards
    E = Sl + Vector((math.sin(th1), math.cos(th1))) * L1
    th2 = math.atan2((Wl - E).x, (Wl - E).y)
    to_c = Vector((0.0 - wy, zc - wz))
    th3 = math.atan2(to_c.x, to_c.y)
    return math.degrees(th1), math.degrees(th2), math.degrees(th3)


def build_gadget(col, arm_meshes):
    F = Frame(**SIDE)
    y_out = 455
    p = K.Part('SM_HubGate_GadgetLab')
    side_frame_base(p, F, 'drawers', 'drawers', y_out)
    mounts = {}
    for side in (-1, 1):
        # gadget display pod (front) and arm turret seat (back) on each cabinet
        dy = side * 392
        p.add(K.lathe([(32, F.zb), (32, F.zb + 10), (22, F.zb + 16), (17, F.zb + 58), (26, F.zb + 64), (26, F.zb + 74)], 20),
              K.by_normal(default='White', top='Navy'), T(-40, dy, 0), bevel=1.5)
        p.add(K.torus(24, 3.5, 24, 6), 'Cyan', T(-40, dy, F.zb + 76))
        p.socket('GadgetDisplay_%s' % ('L' if side < 0 else 'R'), T(-40, dy, F.zb + 76))
        p.add(K.cyl(40, 6, 20, z0=F.zb + 2), 'Navy', T(38, side * 405, 0), bevel=1.5)
        mounts[side] = (38, side * 405, F.zb + 8)
    # crown: navy cradle, gear emblem (separate, spins round X) and crossed wrench / screwdriver
    ct = F.top_outer
    p.add(K.box_span(-F.D / 2 - 8, F.D / 2 + 8, -105, 105, ct - 34, ct + 24), K.by_normal(default='Navy', top='White'),
          bevel=BEVEL * 1.5)
    gear_c = (-6.0, 0.0, ct + 104)
    tools = T(18, 0, gear_c[2] + 14)
    wrench = [(-12, -150), (12, -150), (12, 92), (-12, 92)]
    p.add(K.prism(wrench, -9, 9), 'Yellow', tools @ Rx(-45), bevel=2.5)
    p.add(K.prism(K.circle_poly(40, 12), -10, 10), 'Yellow', tools @ Rx(-45) @ T(0, 0, 112), bevel=2.5)
    p.add(K.prism([(-17, -10), (17, -10), (17, 48), (-17, 48)], -14, 14), 'Navy', tools @ Rx(-45) @ T(0, 0, 122), bevel=1.5)
    p.add(K.prism(K.circle_poly(32, 12), -10, 10), 'Yellow', tools @ Rx(-45) @ T(0, 0, -162), bevel=2.5)
    p.add(K.cyl(22, 110, 12, z0=-168), 'Blue', tools @ Rx(45), bevel=3.5)
    p.add(K.cyl(8, 160, 8, z0=-60), 'White', tools @ Rx(45), bevel=1.2)
    p.add(K.cyl(13, 14, 8, z0=98), 'Navy', tools @ Rx(45), bevel=1.2)
    p.socket('Gear', T(*gear_c))
    for side in (-1, 1):
        p.socket('Arm%s' % ('L' if side < 0 else 'R'), T(*mounts[side]) @ Rz(0 if side < 0 else 180))
    main = p.finish(col)

    gear = K.Part('SM_HubGate_GadgetLab_Gear')
    gear.add(K.prism(K.gear_poly(66, 84, 12), -12, 12), 'White', bevel=2.5, angle=60)
    gear.add(K.prism(K.circle_poly(46, 20), -15, 15), 'Navy', bevel=2)
    gear.add(K.prism(K.circle_poly(22, 12), -20, 18), 'Yellow', bevel=2)
    gear.add(K.annulus(52, 58, -14, -11, 24), 'Cyan', Ry(-90) @ Matrix.Identity(4))
    gear_ob = gear.finish(col)

    # arm placements (world = gate local)
    th1, th2, th3 = solve_arm(F, mounts[-1][1], mounts[-1][2], 16)
    placements = {gear_ob.name: T(*gear_c)}
    arm_rig = {}
    for side in (-1, 1):
        tag = 'L' if side < 0 else 'R'
        Mb = T(*mounts[side]) @ Rz(0 if side < 0 else 180)
        Mu = Mb @ T(0, 0, ARM['shoulder']) @ Rx(-th1)
        Mf = Mu @ T(0, 0, ARM['L1']) @ Rx(-(th2 - th1))
        Mg = Mf @ T(0, 0, ARM['L2']) @ Rx(-(th3 - th2))
        arm_rig[tag] = {'base': Mb, 'upper': Mu, 'fore': Mf, 'gripper': Mg,
                        'local_pitch_deg': {'shoulder': round(-th1, 2), 'elbow': round(-(th2 - th1), 2), 'wrist': round(-(th3 - th2), 2)}}
    return F, [p, gear], placements, arm_rig


# =============================================================================================== archive
def build_archive(col):
    F = Frame(**SIDE)
    y_out = 455
    p = K.Part('SM_HubGate_Archive')
    side_frame_base(p, F, 'plaques', 'records', y_out)
    yl = (-y_out + 10, -F.R - F.t + 20)    # left cabinet top span (display case)
    ya, yb = min(yl), max(yl)
    z0, z1 = F.zb + 4, F.zb + 214
    # collection display case: white posts, navy shelf, blue back, glass panes
    for (x, y) in ((-62, ya), (-62, yb), (62, ya), (62, yb)):
        p.add(K.box_span(x - 7, x + 7, y - 7 if y == ya else y - 7, y + 7, z0, z1), 'White', bevel=2)
    p.add(K.box_span(-70, 70, ya - 9, yb + 9, z1 - 2, z1 + 20), K.by_normal(default='White', top='Navy'), bevel=BEVEL)
    p.add(K.box_span(-72, 72, ya - 11, yb + 11, z1 + 4, z1 + 12), 'Yellow', bevel=1.5)
    p.add(K.box_span(-66, 66, ya - 5, yb + 5, z0 + 100, z0 + 110), 'Navy', bevel=2)
    p.add(K.box_span(52, 60, ya, yb, z0, z1), 'Blue', bevel=1.5)
    p.add(K.box_span(-60, -57, ya + 6, yb - 6, z0 + 2, z1 - 2), 'Glass')
    for y in (ya, yb):
        p.add(K.box_span(-56, 52, y - 1.5, y + 1.5, z0 + 2, z1 - 2), 'Glass')
    p.add(K.annulus(26, 31, z0, z0 + 3, 20), 'Cyan', T(-6, (ya + yb) / 2, 0))
    p.add(K.annulus(22, 27, z0 + 110, z0 + 113, 20), 'Cyan', T(-6, (ya + yb) / 2, 0))
    p.socket('Display_BoarFigure', T(-6, (ya + yb) / 2, z0 + 3) @ Rz(-90))
    # trophy (upper compartment): decoration that names the room's purpose, not an achievement system
    p.add(K.lathe([(22, 0), (22, 7), (14, 11), (6, 15), (5, 36), (10, 42), (25, 56), (28, 72), (25, 74)], 20),
          'Yellow', T(-6, (ya + yb) / 2, z0 + 113), bevel=0.8)
    for s in (-1, 1):
        p.add(K.torus(10, 2.6, 12, 6, arc=200, a0=-100), 'Yellow', T(-6, (ya + yb) / 2 + s * 27, z0 + 175) @ Rx(90) @ Rz(0 if s > 0 else 180))
    # record terminal on the right cabinet: desk, tilted CRT-style monitor, keyboard slope
    yr0, yr1 = F.R + F.t - 20, y_out - 10
    yc = (yr0 + yr1) / 2
    desk = K.box_span(-66, 66, yr0, yr1, F.zb + 4, F.zb + 70)
    K.bevel_sharp(desk, BEVEL)
    for f in desk.faces:
        f.material_index = K.MI['White']
    K.inset_face(desk, (-1, 0, 0), 'Navy', 10, 3)
    p.add(desk, None, keep_mats=True)
    p.add(K.box_span(-12, 12, -(yr1 - yr0) / 2 + 8, (yr1 - yr0) / 2 - 8, -8, 8), K.by_normal(default='White', top='Navy'),
          T(-52, yc, F.zb + 76) @ Ry(14), bevel=2)
    mon = K.box_span(-40, 40, -(yr1 - yr0) / 2 + 2, (yr1 - yr0) / 2 - 2, 0, 104)
    K.bevel_sharp(mon, BEVEL * 2)
    for f in mon.faces:
        f.material_index = K.MI['White']
    K.inset_face(mon, (-1, 0, 0), 'Navy', 7, 2)
    K.inset_face(mon, (-1, 0, 0), 'Cyan', 6, 3)
    p.add(mon, None, keep_mats=True, M=T(18, yc, F.zb + 76) @ Ry(-12))
    p.add(K.box_span(30, 54, yc - 30, yc + 30, F.zb + 70, F.zb + 186), 'Navy', bevel=2)
    # crown: navy cradle + upright open book (encyclopedia) carrying the medal
    ct = F.top_outer
    p.add(K.box_span(-F.D / 2 - 8, F.D / 2 + 8, -115, 115, ct - 34, ct + 24), K.by_normal(default='Navy', top='White'),
          bevel=BEVEL * 1.5)
    bz0 = ct + 24
    for s in (-1, 1):
        pg = T(-6, 0, bz0) @ Rz(s * 18) @ T(0, s * 66, 0)
        p.add(K.box_span(-7, 7, -58, 58, 4, 104), 'White', pg, bevel=2)
        p.add(K.box_span(6, 14, -63, 63, 0, 110), 'Blue', pg, bevel=2)
        for k in range(3):
            p.add(K.box_span(-8.5, -6.5, -44, 40 - k * 14, 78 - k * 20, 81 - k * 20), 'Navy', pg)
    p.add(K.cyl(11, 112, 12, z0=bz0 - 2), 'Blue', T(12, 0, 0), bevel=2)
    medal_c = (-30.0, 0.0, bz0 + 150)
    p.add(K.rod((10, 0, bz0 + 30), (medal_c[0] + 22, 0, medal_c[2] - 10), 9, 10), 'Navy')
    p.add(K.torus(14, 4, 16, 6), 'Yellow', T(medal_c[0], 0, medal_c[2] + 78) @ Rx(90))
    p.socket('Medal', T(*medal_c))
    main = p.finish(col)

    medal = K.Part('SM_HubGate_Archive_Medal')
    M = Ry(-90)                                    # disc axis -> X, star faces the front (-X)
    medal.add(K.torus(70, 10, 32, 8), 'Yellow', M)
    medal.add(K.cyl(63, 12, 32), 'Navy', M, bevel=2)
    medal.add(K.annulus(54, 58, 6, 8, 32), 'Cyan', M)
    medal.add(K.prism(K.star_poly(50, 21), -20, -4), 'Yellow', bevel=2.5, angle=60)
    for s in (-1, 1):
        medal.add(K.prism([(-15, 0), (15, 0), (19, -54), (0, -42), (-19, -54)], -2, 4), 'Blue',
                  T(0, s * 34, -64) @ Rx(s * 22), bevel=1.5)
    medal_ob = medal.finish(col)
    return F, [p, medal], {medal_ob.name: T(*medal_c)}


# =============================================================================================== previews (not exported)
def preview_objects(col, gate_offsets):
    out = []
    pm = bpy.data.materials.new('REF_Player')
    pm.diffuse_color = (0.95, 0.45, 0.3, 1.0)
    for name, off in gate_offsets.items():
        bpy.ops.mesh.primitive_cylinder_add(vertices=16, radius=0.214, depth=1.76,
                                            location=(off.x - 1.6, off.y, 0.88))
        ob = bpy.context.active_object
        ob.name = 'REF_Player176_%s' % name
        ob.data.materials.append(pm)
        for c in ob.users_collection:
            c.objects.unlink(ob)
        col.objects.link(ob)
        out.append(ob)
    return out


def portal_reference(col, F, M_world, name):
    """Semi-transparent opening outline on the portal plane, for the placement image only."""
    import bmesh
    bm = bmesh.new()
    pts = F.curve([F.st_leg(1, F.z0)] + F.arc(0, 180) + [F.st_leg(-1, F.z0)], 0.0)
    vs = [bm.verts.new(K.C_UE2B @ Vector((0, y, z))) for y, z in pts]
    bm.faces.new(vs)
    me = bpy.data.meshes.new('REF_Portal_' + name)
    bm.to_mesh(me)
    bm.free()
    m = bpy.data.materials.get('REF_Portal') or bpy.data.materials.new('REF_Portal')
    m.diffuse_color = (0.2, 1.0, 0.9, 0.55)
    me.materials.append(m)
    ob = bpy.data.objects.new(me.name, me)
    col.objects.link(ob)
    ob.matrix_world = M_world
    return ob


def import_boar(col, M_ue, max_len_cm=58.0):
    if not os.path.exists(BOAR_FBX):
        return None
    before = set(bpy.data.objects)
    bpy.ops.import_scene.fbx(filepath=BOAR_FBX)
    new = [o for o in bpy.data.objects if o not in before]
    meshes = [o for o in new if o.type == 'MESH']
    if not meshes:
        return None
    bpy.context.view_layer.update()
    pts = [o.matrix_world @ Vector(c) for o in meshes for c in o.bound_box]
    lo = Vector((min(p.x for p in pts), min(p.y for p in pts), min(p.z for p in pts)))
    hi = Vector((max(p.x for p in pts), max(p.y for p in pts), max(p.z for p in pts)))
    size = hi - lo
    s = (max_len_cm / 100.0) / max(size.x, size.y)
    root = bpy.data.objects.new('REF_BoarFigure_ExistingBoarMesh', None)
    col.objects.link(root)
    for o in new:
        for c in o.users_collection:
            c.objects.unlink(o)
        col.objects.link(o)
        if o.parent is None:
            o.parent = root
    centre = Vector(((lo.x + hi.x) / 2, (lo.y + hi.y) / 2, lo.z))
    for o in new:
        if o.parent is root:
            o.location -= centre
    root.matrix_world = K.ue_to_blender_matrix(M_ue) @ Matrix.Diagonal((s, s, s, 1.0))
    bm = bpy.data.materials.get('REF_Boar') or bpy.data.materials.new('REF_Boar')
    bm.diffuse_color = (0.42, 0.26, 0.16, 1.0)
    for o in meshes:
        o.data.materials.clear()
        o.data.materials.append(bm)
    return {'size_source': [round(v * 100, 1) for v in size], 'scale': round(s, 3)}


# =============================================================================================== export / render
def export_fbx(ob, folder):
    """One static mesh per FBX at its pivot. Socket empties are renamed to their canonical SOCKET_<name> for the
    export (Blender names are unique per file, several gates share PortalBase), and UCX hulls are exported as
    top-level siblings, which is what the UE importer pairs with the mesh."""
    bpy.ops.object.select_all(action='DESELECT')
    keep = ob.matrix_world.copy()
    ob.matrix_world = Matrix.Identity(4)
    bpy.context.view_layer.update()
    ucx = [c for c in ob.children if c.name.startswith('UCX_')]
    for c in ucx:
        mw = c.matrix_world.copy()
        c.parent = None
        c.matrix_world = mw
    for c in ob.children:
        want = c.get('socket_name')
        if want:
            clash = bpy.data.objects.get('SOCKET_' + want)
            if clash and clash is not c:
                clash.name = 'SOCKET_%s__%s' % (want, clash.parent.name if clash.parent else 'x')
            c.name = 'SOCKET_' + want
    ob.select_set(True)
    for c in list(ob.children) + ucx:
        c.select_set(True)
    bpy.context.view_layer.objects.active = ob
    bpy.context.view_layer.update()
    path = os.path.join(folder, ob.name + '.fbx')
    bpy.ops.export_scene.fbx(filepath=path, use_selection=True, object_types={'MESH', 'EMPTY'}, mesh_smooth_type='FACE',
                             add_leaf_bones=False, bake_anim=False, path_mode='STRIP', use_mesh_modifiers=False)
    for c in ucx:
        mw = c.matrix_world.copy()
        c.parent = ob
        c.matrix_parent_inverse = Matrix.Identity(4)
        c.matrix_basis = mw
    for c in ob.children:
        if c.get('socket_name'):
            c.name = 'SOCKET_%s__%s' % (c['socket_name'], ob.name)
    ob.matrix_world = keep
    return path


def setup_render():
    sc = bpy.context.scene
    sc.render.engine = 'BLENDER_WORKBENCH'
    sh = sc.display.shading
    sh.light, sh.color_type = 'STUDIO', 'MATERIAL'
    sh.show_shadows, sh.show_cavity, sh.show_object_outline = True, True, True
    sh.cavity_type = 'BOTH'
    sh.shadow_intensity = 0.35
    sc.display.shadow_focus = 0.4
    sc.render.resolution_x, sc.render.resolution_y = 1280, 800
    sc.render.film_transparent = False
    sc.world = sc.world or bpy.data.worlds.new('World')
    sc.world.color = (0.62, 0.7, 0.8)


def add_floor(col):
    bpy.ops.mesh.primitive_plane_add(size=80, location=(0, 0, -0.002))
    ob = bpy.context.active_object
    ob.name = 'REF_Floor'
    m = bpy.data.materials.new('REF_Floor')
    m.diffuse_color = (0.78, 0.8, 0.84, 1.0)
    ob.data.materials.append(m)
    for c in ob.users_collection:
        c.objects.unlink(ob)
    col.objects.link(ob)
    return ob


def shoot(cam, eye_ue, tgt_ue, path, lens=35, ortho=None):
    sc = bpy.context.scene
    eye, tgt = K.C_UE2B @ Vector(eye_ue), K.C_UE2B @ Vector(tgt_ue)
    cam.location = eye
    cam.rotation_euler = (tgt - eye).to_track_quat('-Z', 'Y').to_euler()
    if ortho:
        cam.data.type, cam.data.ortho_scale = 'ORTHO', ortho
    else:
        cam.data.type, cam.data.lens = 'PERSP', lens
    sc.render.filepath = path
    bpy.ops.render.render(write_still=True)


def set_visible(objs, flag):
    for o in objs:
        o.hide_render = not flag
        o.hide_viewport = not flag


def main():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    setup_render()
    scene_col = bpy.context.scene.collection
    cols = {}
    for n in ('Gate_StageSelect', 'Gate_GadgetLab', 'Gate_Archive', 'Gate_Shared_RobotArm', 'Preview_NotExported'):
        c = bpy.data.collections.new(n)
        scene_col.children.link(c)
        cols[n] = c

    Fs, parts_s, place_s = build_stage(cols['Gate_StageSelect'])
    arm_defs, arm_obs = arm_parts(cols['Gate_Shared_RobotArm'])
    Fg, parts_g, place_g, rig = build_gadget(cols['Gate_GadgetLab'], arm_obs)
    Fa, parts_a, place_a = build_archive(cols['Gate_Archive'])

    fbx_dir = os.path.join(ROOT, 'FBX', 'Gates')
    os.makedirs(fbx_dir, exist_ok=True)
    all_parts = parts_s + parts_g + parts_a + arm_defs
    for prt in all_parts:
        ob = prt.obj
        export_fbx(ob, fbx_dir)
        info = K.stats(ob)
        info.update({'sockets': [n for n, _ in prt.sockets], 'ucx': len(prt.ucx), 'checks': prt.check})
        REPORT['meshes'][ob.name] = info
        print('[Gates] %s tris=%d slots=%s size=%s checks=%s' % (ob.name, info['tris'], info['material_slots'],
                                                               info['size_ue_cm'], prt.check))

    # ------- scene assembly: gates side by side (lineup) -------
    offsets = {'StageSelect': Vector((0, 0, 0)), 'GadgetLab': Vector((0, 12.5, 0)), 'Archive': Vector((0, -12.5, 0))}  # Blender y = -UE y
    def place_gate(objs, off):
        for o in objs:
            o.matrix_world = Matrix.Translation(off) @ o.matrix_world
    stage_objs = [parts_s[0].obj, parts_s[1].obj, parts_s[2].obj]
    for prt, M in ((parts_s[1], place_s[parts_s[1].obj.name]), (parts_s[2], place_s[parts_s[2].obj.name])):
        prt.obj.matrix_world = K.ue_to_blender_matrix(M)
    gad_objs = [parts_g[0].obj, parts_g[1].obj]
    parts_g[1].obj.matrix_world = K.ue_to_blender_matrix(place_g[parts_g[1].obj.name])
    arc_objs = [parts_a[0].obj, parts_a[1].obj]
    parts_a[1].obj.matrix_world = K.ue_to_blender_matrix(place_a[parts_a[1].obj.name])
    # robot arms: the four shared meshes are placed for the left arm, linked duplicates for the right arm
    arm_names = ['base', 'upper', 'fore', 'gripper']
    arm_instances = []
    for tag in ('L', 'R'):
        for k, key in enumerate(arm_names):
            src = arm_obs[k]
            ob = src if tag == 'L' else bpy.data.objects.new(src.name + '_R_Instance', src.data)
            if tag == 'R':
                cols['Gate_Shared_RobotArm'].objects.link(ob)
            ob.matrix_world = K.ue_to_blender_matrix(rig[tag][key])
            arm_instances.append(ob)
    gad_objs += arm_instances
    place_gate(gad_objs, offsets['GadgetLab'])
    place_gate(arc_objs, offsets['Archive'])

    prev = cols['Preview_NotExported']
    floor = add_floor(prev)
    players = preview_objects(prev, offsets)
    case_socket = dict(parts_a[0].sockets)['Display_BoarFigure']
    boar_info = import_boar(prev, T(0, offsets['Archive'].y * -100, 0) @ case_socket)
    portals = [portal_reference(prev, Fs, Matrix.Identity(4), 'StageSelect'),
               portal_reference(prev, Fg, Matrix.Translation(offsets['GadgetLab']), 'GadgetLab'),
               portal_reference(prev, Fa, Matrix.Translation(offsets['Archive']), 'Archive')]
    set_visible(portals, False)

    REPORT['gates'] = {
        'StageSelect': {'scale': Fs.s, 'opening_cm': [Fs.w, Fs.h], 'frame_thickness': Fs.t, 'frame_depth': Fs.D,
                        'parts_relative_to_gate': {n: {'loc': list(M.translation), 'rot_pyr': K.ue_rotator(M)} for n, M in place_s.items()}},
        'GadgetLab': {'scale': Fg.s, 'opening_cm': [Fg.w, Fg.h], 'frame_thickness': Fg.t, 'frame_depth': Fg.D,
                      'parts_relative_to_gate': {n: {'loc': list(M.translation), 'rot_pyr': K.ue_rotator(M)} for n, M in place_g.items()},
                      'robot_arms': {tag: {'pivots': {k: {'loc': [round(v, 2) for v in r[k].translation], 'rot_pyr': K.ue_rotator(r[k])}
                                                       for k in arm_names},
                                           'joint_pitch_deg': r['local_pitch_deg']} for tag, r in rig.items()}},
        'Archive': {'scale': Fa.s, 'opening_cm': [Fa.w, Fa.h], 'frame_thickness': Fa.t, 'frame_depth': Fa.D,
                    'parts_relative_to_gate': {n: {'loc': list(M.translation), 'rot_pyr': K.ue_rotator(M)} for n, M in place_a.items()},
                    'boar_figure_preview': boar_info}}

    if RENDER:
        out = os.path.join(ROOT, 'Screenshots', 'gates')
        os.makedirs(out, exist_ok=True)
        cam = bpy.data.objects.new('Cam', bpy.data.cameras.new('Cam'))
        scene_col.objects.link(cam)
        bpy.context.scene.camera = cam
        groups = {'StageSelect': stage_objs, 'GadgetLab': gad_objs + [], 'Archive': arc_objs}
        everything = stage_objs + gad_objs + arc_objs + players
        def under_boar(o):
            while o is not None:
                if o.name.startswith('REF_BoarFigure'):
                    return True
                o = o.parent
            return False
        boar_all = [o for o in bpy.data.objects if under_boar(o)]
        for gname, (yoff, F, top) in {'StageSelect': (0, Fs, 980), 'GadgetLab': (-1250, Fg, 800), 'Archive': (1250, Fa, 800)}.items():
            others = [o for g, objs in groups.items() if g != gname for o in objs]
            set_visible(others, False)
            set_visible([o for o in players if gname not in o.name], False)
            set_visible(boar_all, gname == 'Archive')
            tz = top * 0.5
            dist = 2150 if gname == 'StageSelect' else 1750
            views = [('front', (-dist, yoff, 200), (0, yoff, tz)),
                     ('oblique', (-dist * 0.72, yoff - dist * 0.66, 520), (0, yoff, tz)),
                     ('side', (0, yoff - dist, tz + 60), (0, yoff, tz)),
                     ('back_oblique', (dist * 0.72, yoff + dist * 0.62, 520), (0, yoff, tz)),
                     ('closeup', (-dist * 0.5, yoff - dist * 0.3, 320), (0, yoff, top * 0.72))]
            for tag, eye, tgt in views:
                shoot(cam, eye, tgt, os.path.join(out, '%s_%s.png' % (gname, tag)), lens=35)
            set_visible(everything + boar_all, True)
        # lineup: same light and camera for all three, no text anywhere in the scene
        shoot(cam, (-6200, 0, 420), (0, 0, 420), os.path.join(out, 'compare_lineup_front.png'), lens=55)
        shoot(cam, (-3000, -2100, 900), (0, 0, 380), os.path.join(out, 'compare_lineup_oblique.png'), lens=32)
        shoot(cam, (3000, 2100, 900), (0, 0, 380), os.path.join(out, 'compare_lineup_back.png'), lens=32)
        set_visible(portals, True)
        shoot(cam, (-6200, 0, 420), (0, 0, 420), os.path.join(out, 'compare_portal_reference.png'), lens=55)
        set_visible(portals, False)
        # lobby layout preview: stage gate at its entrance actor, side gates at y = +-720 facing the plaza
        lay = {'StageSelect': Matrix.Translation(K.C_UE2B @ Vector((1210, 0, 0))),
               'GadgetLab': K.ue_to_blender_matrix(T(0, -900, 0) @ Rz(-90)),
               'Archive': K.ue_to_blender_matrix(T(0, 900, 0) @ Rz(90))}
        saved = {o: o.matrix_world.copy() for o in everything + boar_all}
        for gname, objs in groups.items():
            off = Matrix.Translation(offsets[gname] if gname != 'StageSelect' else Vector((0, 0, 0)))
            for o in objs + ([o for o in boar_all if o.parent is None] if gname == 'Archive' else []):
                o.matrix_world = lay[gname] @ off.inverted() @ saved[o]
        set_visible(players, False)
        shoot(cam, (-1120, 0, 260), (600, 0, 330), os.path.join(out, 'compare_lobby_layout_playerstart.png'), lens=22)
        shoot(cam, (-2400, -1800, 1500), (300, 0, 250), os.path.join(out, 'compare_lobby_layout_overview.png'), lens=26)
        for o, m in saved.items():
            o.matrix_world = m
        set_visible(players, True)

    os.makedirs(os.path.join(ROOT, 'Blend'), exist_ok=True)
    bpy.ops.wm.save_as_mainfile(filepath=os.path.join(ROOT, 'Blend', 'HubGates_Series.blend'))
    os.makedirs(os.path.join(ROOT, 'Logs'), exist_ok=True)
    def clean(o):
        if isinstance(o, dict):
            return {k: clean(v) for k, v in o.items()}
        if isinstance(o, (list, tuple)):
            return [clean(v) for v in o]
        if isinstance(o, float):
            return round(o, 2)
        return o
    open(os.path.join(ROOT, 'Logs', 'build_lobby_gates.json'), 'w').write(json.dumps(clean(REPORT), indent=1))
    print('[Gates] COMPLETE')


if __name__ == '__main__':
    main()
