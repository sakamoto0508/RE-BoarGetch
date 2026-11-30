"""Lobby research props and floor guides for L_Lobby_Redesign (Blender 5.x, background).
blender -b --factory-startup --python build_props.py

Local axes (UE cm): +X = front (faces the room), Y = width, Z = up.
Wall-standing props have the pivot at the bottom centre of the back face (x = 0 against the wall);
free-standing props and the ceiling light have the pivot at their bottom / top centre.
  SM_HubProp_WallConsole   desk console with two CRT monitors (260 x 95 x 242)
  SM_HubProp_CRTTerminal   free-standing CRT terminal on a pedestal (90 x 90 x 175)
  SM_HubProp_PowerUnit     wall energy unit with a glowing core and floor cables (120 x 75 x 260)
  SM_HubProp_Locker        three-door storage bank (240 x 72 x 232)
  SM_HubProp_CeilingLight  hanging light unit, pivot on its top (420 x 140 x 24)
  SM_HubFloor_Guides       floor inlays from the plaza to the front / left / right, authored in world space
All closed solids (no single planes except screens, light faces and floor inlays).
Material slots: White, Navy, Yellow, NeonBlue, Screen, BluePanel, LightPanel.
"""
import bpy, os, sys, math

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import build_gate as G

G.COLORS.update({'PanelWhite': (0.72, 0.77, 0.84), 'Screen': (0.01, 0.06, 0.25), 'BluePanel': (0.04, 0.22, 0.70),
                 'LightPanel': (1.0, 0.96, 0.88)})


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


def wall_console():
    mb = G.MB('SM_HubProp_WallConsole')
    box(mb, 0, 85, -125, 125, 0, 12, 'Navy')
    box(mb, 0, 90, -130, 130, 12, 95, 'White', bevel=5)
    box(mb, 86, 95, -130, 130, 84, 95, 'Yellow')
    G.hexa(mb, [(40, -125, 95), (92, -125, 95), (92, 125, 95), (40, 125, 95)],
           [(40, -125, 112), (92, -125, 100), (92, 125, 100), (40, 125, 112)], 'Navy')
    for i in range(6):
        y = -105 + i * 36
        box(mb, 55, 80, y, y + 26, 103, 109, 'Yellow' if i % 3 == 0 else 'NeonBlue')
    box(mb, 0, 35, -130, 130, 95, 230, 'White', bevel=4)
    box(mb, 0, 38, -134, 134, 230, 242, 'Navy')
    for yc in (-62, 62):
        crt(mb, 35, yc, 155, 104, 84, 50)
    box(mb, 0, 8, -150, -130, 0, 242, 'Navy')
    box(mb, 0, 8, 130, 150, 0, 242, 'Navy')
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


def power_unit():
    mb = G.MB('SM_HubProp_PowerUnit')
    box(mb, 0, 12, -60, 60, 0, 260, 'Navy')
    box(mb, 12, 50, -50, 50, 20, 240, 'White', bevel=5)
    box(mb, 50, 54, -50, 50, 32, 46, 'Yellow')
    box(mb, 50, 54, -50, 50, 214, 228, 'Yellow')
    box(mb, 46, 74, -24, 24, 52, 66, 'White')
    box(mb, 46, 74, -24, 24, 194, 208, 'White')
    prism_z(mb, 60, 0, 15, 66, 194, 'NeonBlue')
    for y in (-34, 34):
        box(mb, 50, 56, y - 6, y + 6, 70, 190, 'Navy')
    for y in (-30, 30):
        box(mb, 14, 36, y - 9, y + 9, 0, 22, 'Navy')
    return mb.finish()


def locker():
    mb = G.MB('SM_HubProp_Locker')
    box(mb, 0, 66, -120, 120, 0, 15, 'Navy')
    box(mb, 0, 68, -120, 120, 15, 220, 'White', bevel=4)
    for i in range(3):
        y0 = -116 + i * 79
        box(mb, 68, 71, y0, y0 + 74, 22, 214, 'White')
        box(mb, 71, 72, y0 + 12, y0 + 62, 120, 200, 'BluePanel')
        box(mb, 71, 72, y0 + 12, y0 + 62, 40, 70, 'BluePanel')
        box(mb, 71, 76, y0 + 58, y0 + 66, 90, 120, 'Yellow')
    box(mb, 0, 72, -124, 124, 220, 232, 'Navy')
    return mb.finish()


def ceiling_light():
    mb = G.MB('SM_HubProp_CeilingLight')
    box(mb, -70, 70, -210, 210, -24, 0, 'Navy')
    mb.face([(-58, -196, -24.5), (58, -196, -24.5), (58, 196, -24.5), (-58, 196, -24.5)], 'LightPanel', (0, 0, -1))
    for x in (-66, 63):
        box(mb, x, x + 3, -206, 206, -26, -20, 'NeonBlue')
    for y in (-150, 150):
        box(mb, -8, 8, y - 8, y + 8, 0, 60, 'Navy')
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
            k = 1.6  # head faces the plaza side; 'up' in the icon is +Y (away from the plaza)
            flat([(u * k, pc + v * k) for u, v in G.BOAR_HEAD], 'White', 10.0)
            flat([(-46 * k, pc - 14 * k), (-30 * k, pc - 18 * k), (-50 * k, pc - 36 * k)], 'Yellow', 10.5)
        else:
            # wrench: handle bar plus open jaw, read from the plaza
            ang = math.radians(45)
            ca, sa = math.cos(ang), math.sin(ang)
            R = lambda u, v: (u * ca - v * sa, pc + (u * sa + v * ca))
            flat([R(-22, -120), R(22, -120), R(22, 60), R(-22, 60)], 'Yellow', 10.0)
            flat([R(-60, 60), R(60, 60), R(60, 130), R(25, 130), R(25, 95), R(-25, 95), R(-25, 130), R(-60, 130)], 'Yellow', 10.0)
    return mb.finish()


BUILDERS = [wall_console, crt_terminal, power_unit, locker, ceiling_light, floor_guides]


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
    for ob in made[:5]:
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
