"""Floor guidance routes for L_Lobby_Redesign (Blender 5.x, background).
blender -b --factory-startup --python build_routes.py

SM_HubFloor_Routes, world space (origin = plaza centre), no collision. One inlay plate per route, 380 cm wide,
top z 7 (the stage approach block underneath has its collision top at z 6):
  entrance  -X  from the player start area (x -1480) to the plaza edge, chevrons pointing at the plaza,
               a start ring around the player start (-1020, 0)
  stage     +X  plaza edge -> stage gate base (front x 922)
  gadget    -Y  plaza edge -> Gadget Lab portal base (front y -1004)
  archive   +Y  plaza edge -> Archive portal base (front y 1004)
Each plate: navy border with a chamfered lip, blue lane, neon side lines, yellow chevrons pointing along the walk,
and a yellow / navy hazard threshold where it meets a gate. Replaces the scattered primitive inlays and the earlier
SM_HubFloor_Guides. Material slots: Navy, BluePanel, NeonBlue, Yellow, White. Writes FBX/SM_HubFloor_Routes.fbx.
"""
import bpy, os, sys, math

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import build_gate as G
import build_plaza as PZ

G.COLORS.update({'BluePanel': (0.04, 0.22, 0.70)})
W, LANE, Z = 380.0, 250.0, 7.0
PLAZA_EDGE = 650.0
# u_end: for the gates, the front of the gate base measured from the meshes (stage x 922, side portals y +-1004);
# the plate runs 20 cm under the base and the hazard threshold sits just in front of it
ROUTES = {  # name: (yaw, u_start, u_end, leads to a gate?)
    'entrance': (180, PLAZA_EDGE, 1480, False),
    'stage': (0, PLAZA_EDGE, 922, True),
    'gadget': (-90, PLAZA_EDGE, 1004, True),
    'archive': (90, PLAZA_EDGE, 1004, True),
}
UNDER_BASE = 20
START = 1020.0  # player start distance along the entrance route
L = PZ.local


def rect(mb, yaw, u0, u1, v0, v1, z, mat):
    PZ.flat(mb, [L(yaw, u0, v0), L(yaw, u1, v0), L(yaw, u1, v1), L(yaw, u0, v1)], z, mat)


def side(mb, a, b, z0, z1, mat, out):
    mb.face([(a[0], a[1], z0), (b[0], b[1], z0), (b[0], b[1], z1), (a[0], a[1], z1)], mat, out)


def plate(mb, yaw, u0, u1):
    h = W / 2
    lip = 3.0
    # chamfered lip: outer foot at z 0, top edge inset by the lip
    rect(mb, yaw, u0, u1, -h + lip, h - lip, Z, 'Navy')
    for s in (-1, 1):
        a, b = L(yaw, u0, s * h), L(yaw, u1, s * h)
        c, d = L(yaw, u0, s * (h - lip)), L(yaw, u1, s * (h - lip))
        n = L(yaw, 0, s)
        mb.face([(a[0], a[1], 0.2), (b[0], b[1], 0.2), (d[0], d[1], Z), (c[0], c[1], Z)], 'Navy', (n[0], n[1], 0.6))
    far = L(yaw, 1, 0)
    a, b = L(yaw, u1, -h), L(yaw, u1, h)
    side(mb, a, b, 0.2, Z, 'Navy', (far[0], far[1], 0))
    rect(mb, yaw, u0, u1, -LANE / 2, LANE / 2, Z + 0.2, 'BluePanel')
    for s in (-1, 1):
        rect(mb, yaw, u0, u1, s * (LANE / 2 + 8) - 3, s * (LANE / 2 + 8) + 3, Z + 0.3, 'NeonBlue')


def threshold(mb, yaw, front):
    n = 10
    for i in range(n):
        v0 = -W / 2 + 6 + i * (W - 12) / n
        rect(mb, yaw, front - 32, front - 6, v0, v0 + (W - 12) / n, Z + 0.4, 'Yellow' if i % 2 == 0 else 'Navy')


def start_ring(mb, yaw, u):
    cx, cy = L(yaw, u, 0)
    for r0, r1, z, mat, seg in ((96, 112, Z + 0.4, 'White', 32), (80, 84, Z + 0.45, 'NeonBlue', 32)):
        for k in range(seg):
            t0, t1 = 2 * math.pi * k / seg, 2 * math.pi * (k + 1) / seg
            PZ.flat(mb, [(cx + r0 * math.cos(t0), cy + r0 * math.sin(t0)), (cx + r1 * math.cos(t0), cy + r1 * math.sin(t0)),
                         (cx + r1 * math.cos(t1), cy + r1 * math.sin(t1)), (cx + r0 * math.cos(t1), cy + r0 * math.sin(t1))], z, mat)
    for k in range(4):  # four yellow ticks on the ring
        t = math.pi / 4 + k * math.pi / 2
        a = (cx + 100 * math.cos(t - 0.06), cy + 100 * math.sin(t - 0.06))
        b = (cx + 100 * math.cos(t + 0.06), cy + 100 * math.sin(t + 0.06))
        c = (cx + 126 * math.cos(t + 0.04), cy + 126 * math.sin(t + 0.04))
        d = (cx + 126 * math.cos(t - 0.04), cy + 126 * math.sin(t - 0.04))
        PZ.flat(mb, [a, b, c, d], Z + 0.5, 'Yellow')


def build_routes():
    mb = G.MB('SM_HubFloor_Routes')
    for name, (yaw, u0, u1, gate) in ROUTES.items():
        if gate:
            plate(mb, yaw, u0, u1 + UNDER_BASE)
            threshold(mb, yaw, u1)
            u = u0 + 45
            while u < u1 - 70:
                PZ.chevron(mb, yaw, u, Z + 0.5, 'Yellow', w=58, d=30, t=16)
                u += 80
        else:
            plate(mb, yaw, u0, u1)
            # entrance: chevrons towards the plaza, start ring around the player start
            back = (yaw + 180) % 360
            for u in [x for x in range(int(u0) + 60, int(u1) - 40, 115) if abs(x - START) > 160]:
                PZ.chevron(mb, back, -u, Z + 0.5, 'Yellow', w=58, d=30, t=16)
            start_ring(mb, yaw, START)
    return mb.finish()


def main():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    G.setup_render()
    ob = build_routes()
    G.export_fbx(ob)
    tris = sum(len(p.vertices) - 2 for p in ob.data.polygons)
    print('[HubRoutes] exported %s tris=%d mats=%s dims_cm=%s' % (ob.name, tris, [m.name for m in ob.data.materials],
          [round(d * 100) for d in ob.dimensions]))
    bpy.ops.wm.save_as_mainfile(filepath=os.path.join(G.ROOT, 'Blend', 'HubRoutes.blend'))
    print('[HubRoutes] COMPLETE')


if __name__ == '__main__':
    main()
