"""Upper wall band of L_Lobby_Redesign (Blender 5.x, background).
blender -b --factory-startup --python build_upper.py

SM_HubWall_Upper, world space (no collision): the band between the wall kit's yellow band (z 965) and the ceiling
cornice (z 1465), in every bay of the four walls (between the wall kit pillars). It replaces the flat pale blue
clerestory boxes and their blue stripes.
Each bay:
  - clerestory window z 985 - 1385: white chamfered sill with a neon strip, navy jambs and head, navy mullions every
    ~280 cm and one transom, panes of frosted glass lit from behind (slot Frost, a soft pale blue glow) so the band
    reads as a lit lab window, not an outside view;
  - fascia z 1392 - 1462 under the cornice: white panel with a navy seam, a blue label plate with status lights in
    the middle of the bay.
Material slots: White, PanelWhite, Navy, NeonBlue, Yellow, BluePanel, Frost. Writes FBX/SM_HubWall_Upper.fbx,
Blend/HubWallUpper.blend.
"""
import bpy, os, sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import build_gate as G
import build_walls as BW

G.COLORS.update({'Frost': (0.62, 0.80, 1.0)})
SILL, HEAD = (985, 1000), (1365, 1385)
TRANSOM = (1290, 1300)
FASCIA = (1392, 1462)
PANE = 280
OBSTACLES = {'North': [], 'South': [], 'East': [], 'West': []}  # spans to keep clear, per wall (none since the old pilasters went)


def window(W, a, b):
    """One framed clerestory window from u a to b."""
    W.cbox(a - 4, b + 4, 0, 26, SILL[0], SILL[1], 'White', 4)
    W.box(a + 6, b - 6, 26, 27, SILL[0] + 4, SILL[0] + 9, 'NeonBlue')
    W.cbox(a - 4, b + 4, 0, 20, HEAD[0], HEAD[1], 'Navy', 3)
    for u0, u1 in ((a, a + 18), (b - 18, b)):
        W.cbox(u0, u1, 0, 18, SILL[1], HEAD[0], 'Navy', 3)
    n = max(1, round((b - a) / PANE))
    step = (b - a) / n
    for i in range(1, n):
        u = a + i * step
        W.cbox(u - 7, u + 7, 0, 12, SILL[1], HEAD[0], 'Navy', 2)
    W.cbox(a + 18, b - 18, 0, 10, TRANSOM[0], TRANSOM[1], 'Navy', 2)
    # frosted panes, recessed behind the frame
    W.flat([(a + 18, SILL[1]), (b - 18, SILL[1]), (b - 18, HEAD[0]), (a + 18, HEAD[0])], 3, 'Frost')


def fascia(W, a, b):
    W.cbox(a, b, 0, 8, FASCIA[0], FASCIA[1], 'PanelWhite', 3)
    W.box(a + 10, b - 10, 7.6, 8.4, 1424, 1428, 'Navy')
    c = (a + b) / 2
    W.cbox(c - 90, c + 90, 8, 11, 1404, 1450, 'BluePanel', 2)
    W.cbox(c - 74, c - 10, 11, 12, 1418, 1436, 'White', 1)
    for i, m in enumerate(('NeonBlue', 'NeonBlue', 'Yellow')):
        u = c + 22 + i * 20
        W.cbox(u - 6, u + 6, 11, 13.5, 1421, 1433, m, 1)


def spans(a, b, obstacles):
    out, cur = [], a
    for o0, o1 in sorted(obstacles):
        if o1 <= cur or o0 >= b:
            continue
        if o0 - cur > 60:
            out.append((cur, o0))
        cur = max(cur, o1)
    if b - cur > 60:
        out.append((cur, b))
    return out


def build_upper():
    mb = G.MB('SM_HubWall_Upper')
    for name, (plane, _, pillars, _) in BW.WALLS.items():
        W = BW.Wall(mb, plane)
        h = BW.PILLAR_W / 2
        for i in range(len(pillars) - 1):
            a, b = pillars[i] + h, pillars[i + 1] - h
            fascia(W, a, b)
            for s0, s1 in spans(a + 14, b - 14, OBSTACLES[name]):
                window(W, s0 + 6, s1 - 6)
    return mb.finish()


def main():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    G.setup_render()
    ob = build_upper()
    G.export_fbx(ob)
    tris = sum(len(p.vertices) - 2 for p in ob.data.polygons)
    print('[HubUpper] exported %s tris=%d mats=%s dims_cm=%s' % (ob.name, tris, [m.name for m in ob.data.materials],
          [round(d * 100) for d in ob.dimensions]))
    bpy.ops.wm.save_as_mainfile(filepath=os.path.join(G.ROOT, 'Blend', 'HubWallUpper.blend'))
    print('[HubUpper] COMPLETE')


if __name__ == '__main__':
    main()
