"""Lab guidance for L_Lobby_Redesign, shown only while the player should visit the Gadget Lab (Blender 5.x, background).
blender -b --factory-startup --python build_lab_guide.py

World space (origin = plaza centre), no collision:
  SM_HubGuide_LabTrail  big chevrons on the floor from the player start (-1020, 0) to the Gadget Lab gate (front y -1004)
The name and direction of the lab are shown by the on-screen destination marker (WBP_DestinationMarker_CRT).
Slots: Guide (running light, M_HubGuide_Run), Navy. Writes FBX/SM_HubGuide_*.fbx.
"""
import bpy, os, sys, math

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import build_gate as G
import build_plaza as PZ

G.COLORS.update({'Guide': (1.0, 0.45, 0.02)})
# start ring edge -> beside the plaza (radius 662) -> straight into the gate
PATH = [(-940, -150), (-560, -560), (-90, -830), (0, -985)]
STEP = 118


def bezier(t):
    a, b, c, d = PATH
    k = ((1 - t) ** 3, 3 * t * (1 - t) ** 2, 3 * t * t * (1 - t), t ** 3)
    return tuple(sum(w * p[i] for w, p in zip(k, (a, b, c, d))) for i in (0, 1))


def chevron(mb, pos, yaw, w, d, t, z, mat):
    c, s = math.cos(yaw), math.sin(yaw)
    for side in (-1, 1):
        pts = [(d, 0), (0, side * w), (-t, side * w), (d - t, 0)]
        PZ.flat(mb, [(pos[0] + u * c - v * s, pos[1] + u * s + v * c) for u, v in pts], z, mat)


def build_trail():
    mb = G.MB('SM_HubGuide_LabTrail')
    n = 400
    pts = [bezier(i / n) for i in range(n + 1)]
    run, nxt = 0.0, 0.0
    for i in range(n):
        if run >= nxt:
            yaw = math.atan2(pts[i + 1][1] - pts[i][1], pts[i + 1][0] - pts[i][0])
            # the gadget route plate (top z 8) covers |x| < 190, y < -650
            z = 9.5 if pts[i][0] > -270 and pts[i][1] < -560 else 2.0
            chevron(mb, pts[i], yaw, 64, 40, 46, z, 'Navy')
            chevron(mb, pts[i], yaw, 54, 32, 28, z + 1.2, 'Guide')
            nxt += STEP
        run += math.dist(pts[i], pts[i + 1])
    return mb.finish()


def main():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    G.setup_render()
    for ob in (build_trail(),):
        G.export_fbx(ob)
        print('[LabGuide] %s polys=%d dims_cm=%s' % (ob.name, len(ob.data.polygons), [round(d * 100) for d in ob.dimensions]))
    bpy.ops.wm.save_as_mainfile(filepath=os.path.join(G.ROOT, 'Blend', 'HubLabGuide.blend'))
    print('[LabGuide] COMPLETE')


if __name__ == '__main__':
    main()
