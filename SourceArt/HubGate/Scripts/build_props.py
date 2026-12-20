"""Lobby research props and floor guides for L_Lobby_Redesign (Blender 5.x, background).
blender -b --factory-startup --python build_props.py

Local axes (UE cm): +X = front (faces the room), Y = width, Z = up.
Wall-standing props have the pivot at the bottom centre of the back face (x = 0 against the wall);
free-standing props and the ceiling light have the pivot at their bottom / top centre.
  SM_HubProp_WallConsole   desk console with two CRT monitors (260 x 95 x 242)
  SM_HubProp_CRTTerminal   free-standing CRT terminal on a pedestal (90 x 90 x 175)
  SM_HubProp_PowerUnit     wall energy unit with a glowing core and floor cables (120 x 75 x 260)
  SM_HubProp_Locker        three-door storage bank (240 x 72 x 232)
  SM_HubProp_Bollard       conduit post dressing the boundary bollards (r 42 x 236), pivot on the floor centre
  SM_HubProp_GateStation   stage gate control station beside the gate (180 x 260 x 528), front +X, pivot floor centre
  SM_HubProp_CeilingLight  pendant light unit, pivot on the ceiling (408 x 126 x 103)
  SM_HubFloor_Guides       floor inlays from the plaza to the front / left / right, authored in world space
All closed solids (no single planes except screens, light faces and floor inlays).
Material slots: White, Navy, Yellow, NeonBlue, Screen, BluePanel, LightPanel, CeilLight.
"""
import bpy, os, sys, math

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import build_gate as G

G.COLORS.update({'PanelWhite': (0.72, 0.77, 0.84), 'Screen': (0.01, 0.06, 0.25), 'BluePanel': (0.04, 0.22, 0.70),
                 'LightPanel': (1.0, 0.96, 0.88), 'CeilLight': (0.96, 0.98, 1.0)})


def box(mb, x0, x1, y0, y1, z0, z1, mat, bevel=0.0, front=None):
    """Axis box; with bevel the +X/-X faces are chamfered (soft front edges)."""
    if bevel > 0:
        q = [(y0, z0), (y1, z0), (y1, z1), (y0, z1)]
        G.slab(mb, q, x1, x0, mat, bevel=bevel, front=front)  # slab's x0 is the chamfered 'front'
    else:
        G.box(mb, ((x0 + x1) / 2, (y0 + y1) / 2, (z0 + z1) / 2), (x1 - x0, y1 - y0, z1 - z0), mat)


def front_face(mb, x, y0, y1, z0, z1, mat):
    mb.face([(x, y0, z0), (x, y1, z0), (x, y1, z1), (x, y0, z1)], mat, (1, 0, 0))


def prism_z(mb, cx, cy, r, z0, z1, mat, n=8, cap=None):
    pts = [(cx + r * math.cos(2 * math.pi * i / n + math.pi / n), cy + r * math.sin(2 * math.pi * i / n + math.pi / n)) for i in range(n)]
    c = (cx, cy, (z0 + z1) / 2)
    for i in range(n):
        j = (i + 1) % n
        mb.poly([(pts[i][0], pts[i][1], z0), (pts[j][0], pts[j][1], z0), (pts[j][0], pts[j][1], z1), (pts[i][0], pts[i][1], z1)], mat, c)
    mb.poly([(p[0], p[1], z1) for p in pts], cap or mat, c)
    mb.poly([(p[0], p[1], z0) for p in pts], cap or mat, c)


def crt(mb, x_back, yc, zc, w, h, d):
    """CRT monitor facing +X: white case, navy tapered rear, screen with a small glyph."""
    box(mb, x_back + d * 0.35, x_back + d, yc - w / 2, yc + w / 2, zc - h / 2, zc + h / 2, 'White', bevel=4)
    G.hexa(mb, [(x_back, yc - w * 0.3, zc - h * 0.3), (x_back + d * 0.35, yc - w * 0.42, zc - h * 0.42),
                (x_back + d * 0.35, yc + w * 0.42, zc - h * 0.42), (x_back, yc + w * 0.3, zc - h * 0.3)],
           [(x_back, yc - w * 0.3, zc + h * 0.3), (x_back + d * 0.35, yc - w * 0.42, zc + h * 0.42),
            (x_back + d * 0.35, yc + w * 0.42, zc + h * 0.42), (x_back, yc + w * 0.3, zc + h * 0.3)], 'Navy')
    xf = x_back + d + 0.5
    front_face(mb, xf, yc - w * 0.38, yc + w * 0.38, zc - h * 0.32, zc + h * 0.36, 'Screen')
    for k, hh in enumerate((0.25, 0.45, 0.32)):
        y = yc - w * 0.25 + k * w * 0.16
        front_face(mb, xf + 0.3, y, y + w * 0.1, zc - h * 0.25, zc - h * 0.25 + h * hh, 'NeonBlue')
    box(mb, xf - 0.5, xf + 3, yc + w * 0.30, yc + w * 0.40, zc - h * 0.46, zc - h * 0.38, 'Yellow')


def kick(mb, x1, y0, y1, h=14):
    """Recessed navy plinth with a neon strip, like the wall skirting."""
    box(mb, 0, x1 - 6, y0 + 4, y1 - 4, 0, h, 'Navy')
    box(mb, x1 - 6, x1 - 4, y0 + 10, y1 - 10, h * 0.35, h * 0.65, 'NeonBlue')


def lights(mb, x, yc, z, mats, step=12, s=4):
    for i, m in enumerate(mats):
        y = yc + (i - (len(mats) - 1) / 2) * step
        box(mb, x, x + 1.5, y - s, y + s, z - s, z + s, m)


def wall_console():
    """Research workbench: cabinet desk with a raked keyboard deck, hutch with two CRTs, cable conduits."""
    mb = G.MB('SM_HubProp_WallConsole')
    kick(mb, 86, -130, 130)
    box(mb, 0, 88, -130, 130, 14, 90, 'White', bevel=5)
    for y0, y1 in ((-122, -8), (8, 122)):  # cabinet doors with a blue inset and a yellow pull
        box(mb, 88, 90, y0, y1, 20, 84, 'White', bevel=1)
        box(mb, 90, 91, y0 + 10, y1 - 10, 30, 62, 'BluePanel')
        py = (y1 - 26, y1 - 10) if y0 < 0 else (y0 + 10, y0 + 26)
        box(mb, 90, 93, py[0], py[1], 70, 75, 'Yellow')
    box(mb, 0, 98, -134, 134, 90, 97, 'Navy', bevel=2)  # worktop
    box(mb, 98, 101, -134, 134, 90, 97, 'Yellow')  # nosing in front of the worktop (no shared top face)
    G.hexa(mb, [(44, -112, 97), (90, -112, 97), (90, 112, 97), (44, 112, 97)],
           [(44, -112, 112), (90, -112, 102), (90, 112, 102), (44, 112, 112)], 'Navy')
    for r in range(2):  # two rows of keys on the raked deck
        x0 = 54 + r * 18
        z = 108.5 - r * 4
        for i in range(8):
            y = -96 + i * 24
            m = 'Yellow' if (i + r) % 5 == 0 else ('NeonBlue' if (i + r) % 3 == 0 else 'White')
            box(mb, x0, x0 + 12, y, y + 18, z, z + 3, m)
    prism_z(mb, 70, 120, 10, 97, 104, 'Yellow', n=8)  # dial
    prism_z(mb, 70, 120, 5, 104, 108, 'Navy', n=8)
    # hutch: white body, navy crown with status lights, two CRTs, cable conduit on each side
    box(mb, 0, 36, -130, 130, 97, 232, 'White', bevel=4)
    box(mb, 0, 40, -134, 134, 232, 244, 'Navy', bevel=2)
    lights(mb, 40, 95, 238, ['NeonBlue', 'NeonBlue', 'Yellow'])
    for yc in (-62, 62):
        crt(mb, 35, yc, 158, 104, 84, 50)
    for s in (-1, 1):
        box(mb, 0, 14, s * 140 - 8, s * 140 + 8, 0, 244, 'Navy', bevel=2)
        box(mb, 14, 15, s * 140 - 2, s * 140 + 2, 30, 220, 'NeonBlue')
    # desk clutter: a mug and two data cartridges
    prism_z(mb, 80, -122, 6, 97, 109, 'White', n=8)
    prism_z(mb, 80, -122, 7, 101, 104, 'Navy', n=8)
    box(mb, 58, 80, 100, 116, 97, 101, 'BluePanel', bevel=1)
    box(mb, 60, 78, 102, 114, 101, 105, 'Yellow', bevel=1)
    return mb.finish()


def power_unit():
    """Energy cell: glowing octagonal core inside a white cage, hazard bands, floor cables."""
    mb = G.MB('SM_HubProp_PowerUnit')
    box(mb, 0, 10, -60, 60, 0, 260, 'Navy')
    box(mb, 0, 72, -56, 56, 0, 22, 'Navy', bevel=4)
    box(mb, 72, 74, -46, 46, 8, 14, 'NeonBlue')
    box(mb, 0, 72, -54, 54, 22, 40, 'White', bevel=5)
    box(mb, 0, 72, -54, 54, 220, 248, 'White', bevel=5)
    for z0 in (40, 212):  # hazard bands: alternating yellow / navy blocks
        for i in range(6):
            y = -48 + i * 16
            box(mb, 66, 74, y, y + 16, z0, z0 + 8, 'Yellow' if i % 2 == 0 else 'Navy')
    box(mb, 0, 76, -58, 58, 248, 258, 'Navy', bevel=2)
    prism_z(mb, 38, 0, 20, 48, 212, 'NeonBlue', n=8)
    prism_z(mb, 38, 0, 26, 48, 58, 'Navy', n=8)
    prism_z(mb, 38, 0, 26, 202, 212, 'Navy', n=8)
    for a in (45, 135, 225, 315):  # cage bars
        x, y = 38 + 30 * math.cos(math.radians(a)), 30 * math.sin(math.radians(a))
        prism_z(mb, x, y, 4, 48, 212, 'White', n=6)
    for z in (100, 160):
        G.ring_xy(mb, 34, 28, z, z + 5, ('White', 'White', 'White'), cx=38)
    # gauge on the top band
    box(mb, 72, 74, -18, 18, 226, 242, 'Screen')
    box(mb, 74, 75, -14, 4, 232, 236, 'NeonBlue')
    # floor cables leaving both sides
    for s in (-1, 1):
        box(mb, 10, 30, min(s * 56, s * 70), max(s * 56, s * 70), 0, 12, 'Navy', bevel=2)
        box(mb, 14, 26, min(s * 70, s * 96), max(s * 70, s * 96), 0, 6, 'Navy')
    return mb.finish()


def locker():
    """Three-door storage bank: chamfered doors, vent slits, number plates, recessed pulls, hazard crown."""
    mb = G.MB('SM_HubProp_Locker')
    kick(mb, 66, -120, 120)
    box(mb, 0, 68, -120, 120, 14, 220, 'White', bevel=4)
    for i in range(3):
        y0 = -116 + i * 79
        y1 = y0 + 74
        box(mb, 68, 72, y0, y1, 22, 214, 'White', bevel=2)
        box(mb, 72, 73, y0 + 12, y1 - 12, 132, 200, 'BluePanel')
        for k in range(4):
            z = 146 + k * 13
            box(mb, 73, 74, y0 + 20, y1 - 20, z, z + 5, 'Navy')
        box(mb, 72, 73.5, y0 + 22, y1 - 22, 110, 124, 'White')  # number plate
        box(mb, 73.5, 74, y0 + 32 - i * 4, y0 + 36 + i * 4, 113, 121, 'Navy')
        box(mb, 72, 74, y1 - 16, y1 - 8, 74, 104, 'Navy')  # pull recess
        box(mb, 74, 76, y1 - 14, y1 - 10, 78, 100, 'Yellow')
        box(mb, 72, 73, y0 + 12, y1 - 12, 34, 60, 'BluePanel')
        lights(mb, 73, y0 + 16, 206, ['NeonBlue' if i != 1 else 'Yellow'], s=3)
    box(mb, 0, 72, -124, 124, 220, 230, 'Navy', bevel=2)
    for i in range(12):
        y = -120 + i * 20
        box(mb, 70, 74, y, y + 20, 222, 228, 'Yellow' if i % 2 == 0 else 'Navy')
    return mb.finish()


def bollard():
    """Conduit post that dresses the boundary bollards (r 42, 236 cm; pivot on the floor at the centre)."""
    mb = G.MB('SM_HubProp_Bollard')
    prism_z(mb, 0, 0, 42, 0, 16, 'Navy')
    prism_z(mb, 0, 0, 36, 16, 26, 'Yellow')
    prism_z(mb, 0, 0, 30, 26, 200, 'White')
    for z in (60, 140):
        prism_z(mb, 0, 0, 33, z, z + 10, 'Navy')
    prism_z(mb, 0, 0, 31, 92, 108, 'NeonBlue')
    prism_z(mb, 0, 0, 36, 200, 214, 'Navy')
    prism_z(mb, 0, 0, 28, 214, 226, 'Yellow')
    prism_z(mb, 0, 0, 14, 226, 236, 'NeonBlue')
    return mb.finish()


def text_on(draw, text, height, a, b, mat):
    """Blender's built-in font as flat polygons: draw(points_ab, mat) once per filled triangle, the text centred on
    (a, b) with its capitals about height cm tall."""
    cu = bpy.data.curves.new('Txt', 'FONT')
    cu.body, cu.size, cu.align_x, cu.align_y = text, height / 100.0 / 0.7, 'CENTER', 'CENTER'
    ob = bpy.data.objects.new('Txt', cu)
    bpy.context.scene.collection.objects.link(ob)
    dg = bpy.context.evaluated_depsgraph_get()
    ev = ob.evaluated_get(dg)
    me = ev.to_mesh()
    for p in me.polygons:
        draw([(a + me.vertices[i].co.x * 100.0, b + me.vertices[i].co.y * 100.0) for i in p.vertices], mat)
    ev.to_mesh_clear()
    bpy.data.objects.remove(ob)
    bpy.data.curves.remove(cu)


def gate_station():
    """Stage gate control station (stands beside the stage gate; replaces the old primitive wing boxes).
    Front +X, pivot on the floor at the footprint centre (180 deep x 260 wide x 480 high)."""
    mb = G.MB('SM_HubProp_GateStation')
    box(mb, -90, 90, -130, 130, 0, 20, 'Navy', bevel=4)
    box(mb, 90, 92, -110, 110, 7, 13, 'NeonBlue')
    box(mb, -80, 80, -120, 120, 20, 205, 'White', bevel=6)
    # raked control desk with keys, a dial and a yellow lever
    G.hexa(mb, [(80, -100, 112), (122, -100, 112), (122, 100, 112), (80, 100, 112)],
           [(80, -100, 140), (122, -100, 124), (122, 100, 124), (80, 100, 140)], 'Navy')
    box(mb, 80, 124, -104, 104, 100, 112, 'Yellow')
    for r in range(2):
        for i in range(6):
            y = -86 + i * 22
            m = 'NeonBlue' if (i + r) % 3 == 0 else ('Yellow' if (i + r) % 4 == 1 else 'White')
            box(mb, 88 + r * 15, 98 + r * 15, y, y + 14, 136.5 - r * 6, 139.5 - r * 6, m)
    prism_z(mb, 104, 72, 9, 124, 132, 'Yellow', n=8)
    box(mb, 96, 104, -96, -88, 128, 168, 'White')
    prism_z(mb, 100, -92, 8, 168, 178, 'Yellow', n=8)
    for y0, y1 in ((-108, -6), (6, 108)):  # lower doors
        box(mb, 80, 83, y0, y1, 30, 96, 'White', bevel=1)
        box(mb, 83, 84, y0 + 12, y1 - 12, 40, 80, 'BluePanel')
    # upper tower with the mission monitor: "MISSION" title, the boar in a target reticle, and the stage row
    box(mb, -70, 70, -110, 110, 205, 440, 'White', bevel=6)
    box(mb, 70, 76, -96, 96, 236, 414, 'Navy', bevel=2)
    front_face(mb, 76.5, -84, 84, 248, 402, 'Screen')
    xs = 77.2
    ring = lambda r0, r1, cy, cz, sy=1.0, seg=20, mat='NeonBlue': [
        mb.face([(xs, cy + r0 * sy * math.cos(a0), cz + r0 * math.sin(a0)), (xs, cy + r1 * sy * math.cos(a0), cz + r1 * math.sin(a0)),
                 (xs, cy + r1 * sy * math.cos(a1), cz + r1 * math.sin(a1)), (xs, cy + r0 * sy * math.cos(a1), cz + r0 * math.sin(a1))],
                mat, (1, 0, 0))
        for a0, a1 in ((2 * math.pi * k / seg, 2 * math.pi * (k + 1) / seg) for k in range(seg))]
    # screen coordinates as the player reads them: a to the right (-Y), b up
    sp = lambda pts, mat, lift=0.0: mb.face([(xs + lift, -a, b) for a, b in pts], mat, (1, 0, 0))
    text_on(lambda pts, mat: sp(pts, mat, 0.2), 'MISSION', 16.0, 0.0, 388.0, 'White')
    cz = 326.0
    ring(34, 38, 0.0, cz, mat='Yellow', seg=28)
    for a0, a1, b0, b1 in ((-2.5, 2.5, cz + 40, cz + 50), (-2.5, 2.5, cz - 50, cz - 40), (40, 50, cz - 2.5, cz + 2.5), (-50, -40, cz - 2.5, cz + 2.5)):
        sp([(a0, b0), (a1, b0), (a1, b1), (a0, b1)], 'Yellow')
    G.boar_icon(lambda pts, mat, layer: sp([(u, cz + 1 + v) for u, v in pts], mat, 0.2 + 0.1 * layer), 0.38,
                {'body': 'NeonBlue', 'snout': 'White', 'ear': 'BluePanel', 'eye': 'Navy', 'nostril': 'Navy', 'tusk': 'Yellow'})
    text_on(lambda pts, mat: sp(pts, mat, 0.2), 'STAGE', 11.0, -34.0, 280.0, 'NeonBlue')
    for k, a in enumerate((16, 38, 60)):
        sp([(a - 7, 274), (a + 7, 274), (a + 7, 288), (a - 7, 288)], 'Yellow' if k == 0 else 'NeonBlue', 0.2)
    sp([(-72, 262), (72, 262), (72, 268), (-72, 268)], 'NeonBlue')
    sp([(-72, 262), (-10, 262), (-10, 268), (-72, 268)], 'Yellow', 0.2)
    # side ribs with neon lines
    for s in (-1, 1):
        box(mb, -50, 50, min(s * 110, s * 122), max(s * 110, s * 122), 220, 426, 'Navy', bevel=3)
        box(mb, -30, 30, min(s * 122, s * 124), max(s * 122, s * 124), 240, 406, 'NeonBlue')
    # roof: navy cap with a hazard band, beacon and antenna
    box(mb, -84, 84, -124, 124, 440, 456, 'Navy', bevel=3)
    for i in range(12):
        y = -120 + i * 20
        box(mb, 82, 86, y, y + 20, 444, 452, 'Yellow' if i % 2 == 0 else 'Navy')
    prism_z(mb, 0, 60, 16, 456, 464, 'Yellow', n=8)
    prism_z(mb, 0, 60, 11, 464, 482, 'NeonBlue', n=8)
    prism_z(mb, -20, -70, 3, 456, 520, 'White', n=6)
    prism_z(mb, -20, -70, 6, 520, 528, 'Yellow', n=6)
    return mb.finish()


def crt_terminal():
    mb = G.MB('SM_HubProp_CRTTerminal')
    prism_z(mb, 0, 0, 44, 0, 12, 'Navy')
    prism_z(mb, 0, 0, 36, 12, 18, 'Yellow')
    box(mb, -16, 16, -16, 16, 18, 92, 'White', bevel=3)
    box(mb, -24, 24, -30, 30, 92, 100, 'Navy')
    crt(mb, -40, 0, 140, 84, 76, 82)
    prism_z(mb, -10, 0, 7, 178, 186, 'NeonBlue', n=6)
    return mb.finish()


def ceiling_light():
    """Pendant light under the ceiling (pivot on the ceiling, z 0): two rods with yellow clamps, a chamfered white
    housing with neon side lines and yellow end caps, a luminous diffuser underneath (bottom z -102.5)."""
    mb = G.MB('SM_HubProp_CeilingLight')
    for y in (-140, 140):
        prism_z(mb, 0, y, 16, -5, 0, 'Navy', n=12)
        prism_z(mb, 0, y, 3.5, -66, -5, 'White', n=8)
        prism_z(mb, 0, y, 7, -74, -64, 'Yellow', n=12)
    P = lambda u, x, z: (x, u, z)
    G.extrude(mb, [(-62, -72), (62, -72), (62, -90), (50, -102), (-50, -102), (-62, -90)], P, -196, 196,
              ['White', 'White', 'White', 'Navy', 'White', 'White'], caps='White')
    mb.face([(-42, -186, -102.5), (42, -186, -102.5), (42, 186, -102.5), (-42, 186, -102.5)], 'CeilLight', (0, 0, -1))
    for s in (-1, 1):
        mb.face([(s * 62.5, -190, -84), (s * 62.5, 190, -84), (s * 62.5, 190, -78), (s * 62.5, -190, -78)], 'NeonBlue', (s, 0, 0))
        y0, y1 = sorted((s * 192, s * 204))
        box(mb, -56, 56, y0, y1, -100, -70, 'Yellow')
    return mb.finish()


def floor_guides():
    """World-space inlays (top z 9-11) from the plaza edge to the front, left (Gadget) and right (Archive)."""
    mb = G.MB('SM_HubFloor_Guides')
    flat = lambda pts, mat, z: mb.face([(p[0], p[1], z) for p in pts], mat, (0, 0, 1))
    rect = lambda x0, x1, y0, y1, mat, z: flat([(x0, y0), (x1, y0), (x1, y1), (x0, y1)], mat, z)
    # front walkway into the gate dais
    rect(650, 800, -190, 190, 'Navy', 9.0)
    rect(650, 800, -120, 120, 'BluePanel', 9.5)
    for s in (-1, 1):
        for side, (a, b) in ((s, (650, 800)),):
            rect(a, b, s * 126 - 3, s * 126 + 3, 'NeonBlue', 10.0)
    # left (-Y, Gadget Lab) and right (+Y, Archive) walkways with an end pad and a role icon
    for s, icon in ((-1, 'wrench'), (1, 'boar')):
        y0, y1 = s * 640, s * 1080
        rect(-190, 190, min(y0, y1), max(y0, y1), 'Navy', 9.0)
        rect(-120, 120, min(y0, y1), max(y0, y1), 'BluePanel', 9.5)
        for x in (-126, 126):
            rect(x - 3, x + 3, min(y0, y1), max(y0, y1), 'NeonBlue', 10.0)
        for k in range(3):  # yellow chevrons pointing away from the plaza
            yc = s * (700 + k * 90)
            tip = yc + s * 40
            for side in (-1, 1):
                flat([(0, tip), (side * 80, yc), (side * 80, yc - s * 22), (0, tip - s * 22)], 'Yellow', 10.5)
        pc = s * 1210
        octo = [(230 * math.cos(math.radians(22.5 + 45 * i)), pc + 230 * math.sin(math.radians(22.5 + 45 * i))) for i in range(8)]
        flat(octo, 'Navy', 9.0)
        ring_o = [(205 * math.cos(math.radians(22.5 + 45 * i)), pc + 205 * math.sin(math.radians(22.5 + 45 * i))) for i in range(8)]
        ring_i = [(190 * math.cos(math.radians(22.5 + 45 * i)), pc + 190 * math.sin(math.radians(22.5 + 45 * i))) for i in range(8)]
        for i in range(8):
            j = (i + 1) % 8
            flat([ring_i[i], ring_i[j], ring_o[j], ring_o[i]], 'NeonBlue', 9.5)
        if icon == 'boar':
            # the whole boar in side view; 'up' in the icon is +Y (away from the plaza)
            G.boar_icon(lambda pts, mat, layer: flat([(u, pc + v) for u, v in pts], mat, 10.0 + 0.15 * layer), 1.8,
                        {'body': 'White', 'snout': 'NeonBlue', 'ear': 'NeonBlue', 'eye': 'Navy', 'nostril': 'Navy',
                         'tusk': 'Yellow'})
        else:
            # wrench: handle bar plus open jaw, read from the plaza
            ang = math.radians(45)
            ca, sa = math.cos(ang), math.sin(ang)
            R = lambda u, v: (u * ca - v * sa, pc + (u * sa + v * ca))
            flat([R(-22, -120), R(22, -120), R(22, 60), R(-22, 60)], 'Yellow', 10.0)
            flat([R(-60, 60), R(60, 60), R(60, 130), R(25, 130), R(25, 95), R(-25, 95), R(-25, 130), R(-60, 130)], 'Yellow', 10.0)
    return mb.finish()


BUILDERS = [wall_console, crt_terminal, power_unit, locker, bollard, ceiling_light, floor_guides, gate_station]


def main():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    G.setup_render()
    made = []
    for fn in BUILDERS:
        ob = fn()
        G.export_fbx(ob)
        tris = sum(len(p.vertices) - 2 for p in ob.data.polygons)
        print('[HubProps] exported %s tris=%d mats=%s dims_cm=%s' % (ob.name, tris, [m.name for m in ob.data.materials],
              [round(d * 100) for d in ob.dimensions]))
        made.append(ob)
    # 360-degree check renders (front, side, back, top-oblique) for the stand-alone props
    sc = bpy.context.scene
    cam = bpy.data.objects.new('Cam', bpy.data.cameras.new('Cam'))
    sc.collection.objects.link(cam)
    sc.camera = cam
    out = os.path.join(G.ROOT, 'Screenshots', 'props')
    os.makedirs(out, exist_ok=True)
    from mathutils import Vector
    for ob in made[:5]:  # wall console, CRT terminal, power unit, locker, bollard
        for o in made:
            o.hide_render = o is not ob
        bb = [ob.matrix_world @ Vector(c) for c in ob.bound_box]
        ctr = sum(bb, Vector()) / 8
        rad = max((v - ctr).length for v in bb)
        for tag, az, el in (('front', 0, 12), ('side', 90, 12), ('back', 180, 12), ('diag', 40, 30)):
            a, e = math.radians(az), math.radians(el)
            # UE +X (front) is Blender +X
            cam.location = ctr + Vector((math.cos(a) * math.cos(e), math.sin(a) * math.cos(e), math.sin(e))) * rad * 3.2
            cam.rotation_euler = (ctr - cam.location).to_track_quat('-Z', 'Y').to_euler()
            sc.render.filepath = os.path.join(out, '%s_%s.png' % (ob.name, tag))
            bpy.ops.render.render(write_still=True)
    bpy.ops.wm.save_as_mainfile(filepath=os.path.join(G.ROOT, 'Blend', 'HubProps.blend'))
    print('[HubProps] COMPLETE')


if __name__ == '__main__':
    main()
