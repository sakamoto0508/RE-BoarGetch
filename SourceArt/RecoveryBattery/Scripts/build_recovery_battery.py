"""Recovery pickup "Mini Battery Cell" (Blender 5.x, bmesh only; reuses SourceArt/HubGate/Scripts/gate_kit.py).

A small upright toy-like energy cell that restores 1 HP: 12-sided cream body, chunky yellow-orange end caps with a thin
navy seam ring, a short cream + terminal on top, a recessed glowing energy window in a navy frame on the front and the
back, thin glow strips on the left / right sides and a small orange "up / charge" triangle under each window.
One Static Mesh, 4 material slots: Body / Accent / Navy / Glow (only Glow is meant to be emissive).

Geometry is authored in UE space (cm): X = window normal (-X front, +X back), Y = width, Z = up, origin = bounds
centre (the spin / bob pivot). gate_kit.Part converts to Blender once so the default FBX export lands in UE unchanged.

Outputs (relative to SourceArt/RecoveryBattery):
  Blend/RecoveryBatteryCell.blend, FBX/SM_RecoveryBatteryCell.fbx, Logs/build_recovery_battery.json,
  Screenshots/battery_{front,back,side,diag,top}.png, Screenshots/battery_game_view.png,
  Screenshots/battery_vs_coin.png, Screenshots/battery_color_variants.png
Run (in SourceArt/RecoveryBattery):
  "C:/Program Files/Blender Foundation/Blender 5.2/blender.exe" -b --factory-startup --python Scripts/build_recovery_battery.py
"""
import bpy, bmesh, math, os, sys, json
from mathutils import Vector, Matrix

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
ART = os.path.dirname(ROOT)
sys.path.insert(0, os.path.join(ART, 'HubGate', 'Scripts'))
import gate_kit as K  # noqa: E402

# ---------------------------------------------------------------- dimensions (cm, before re-centring)
SEGS, SEG_ROT = 12, 15.0        # 12 sides; a flat side faces each of -X / +X / -Y / +Y
R_BODY, Z_BODY = 9.6, 13.5      # body radius (to the corners) and half height
R_CAP, R_CAP_END = 11.0, 9.2    # cap radius and the chamfered end radius
Z_CAP0, Z_CAP1, Z_CAP_END = 13.0, 19.2, 20.0
R_SEAM, Z_SEAM = 9.95, 1.0      # navy seam ring just inside each cap
R_TERM, Z_TERM = 4.4, 2.4       # top terminal
R_FOOT, Z_FOOT = 6.0, 0.6       # navy foot pad under the bottom cap
APOTHEM = R_BODY * math.cos(math.radians(180.0 / SEGS))

WIN_W, WIN_H, WIN_ZC, WIN_CORNER = 9.2, 17.0, 2.5, 2.0          # energy window frame outline
FRAME_OUT, FRAME_IN = 1.1, 1.5   # frame stands FRAME_OUT proud of the flat side, starts FRAME_IN inside it
WIN_BORDER, WIN_DEPTH = 1.1, 0.55                                # navy border width and glow recess
STRIP_W, STRIP_H, STRIP_OUT = 1.4, 15.0, 0.5                     # side glow strips
TRI_W, TRI_H, TRI_ZC, TRI_OUT = 3.6, 3.0, -8.4, 0.45             # charge triangle
BEVEL_BODY, BEVEL_CAP, BEVEL_FRAME = 0.6, 0.8, 0.35

# sRGB colours. Slot -> colour of the adopted (normal) version; the variants only change Glow.
HEX = {'Body': 'F2EEDF', 'Accent': 'FFB938', 'Navy': '0B2A56', 'Glow': '33F0A8'}
VARIANTS = [('Normal', '33F0A8'), ('Green', '70FF5C'), ('Cyan', '3DDCFF')]
COIN = os.path.join(ART, 'SpecialCoin', 'Blend', 'SpecialCoin.blend')
SLOT_OF = {'White': 'Body', 'Yellow': 'Accent', 'Navy': 'Navy', 'Cyan': 'Glow'}


def srgb_to_linear(c):
    return c / 12.92 if c <= 0.04045 else ((c + 0.055) / 1.055) ** 2.4


def hex_rgba(h):
    return tuple(srgb_to_linear(int(h[i:i + 2], 16) / 255.0) for i in (0, 2, 4)) + (1.0,)


# ---------------------------------------------------------------- outlines (YZ plane)
def rounded_rect(w, h, r, zc, n=2):
    pts = []
    for cy, cz, a0 in ((w / 2 - r, h / 2 - r, 0), (-w / 2 + r, h / 2 - r, 90), (-w / 2 + r, -h / 2 + r, 180),
                       (w / 2 - r, -h / 2 + r, 270)):
        for k in range(n + 1):
            a = math.radians(a0 + 90.0 * k / n)
            pts.append((cy + r * math.cos(a), zc + cz + r * math.sin(a)))
    return pts


def triangle(w, h, zc):
    return [(w / 2, zc - h / 2), (0.0, zc + h / 2), (-w / 2, zc - h / 2)]


# ---------------------------------------------------------------- parts
def window_frame():
    """Navy frame plate whose front face is inset and recessed into the glow window (front = -X)."""
    x_front, x_back = -(APOTHEM + FRAME_OUT), -(APOTHEM - FRAME_IN)
    bm = K.prism(list(reversed(rounded_rect(WIN_W, WIN_H, WIN_CORNER, WIN_ZC))), x_front, x_back)
    for f in bm.faces:
        f.material_index = K.MI['Navy']
    K.inset_face(bm, (-1, 0, 0), 'Cyan', WIN_BORDER, WIN_DEPTH)
    return bm


def build_cell(col):
    part = K.Part('SM_RecoveryBatteryCell')
    part.add(K.lathe([(R_BODY, -Z_BODY), (R_BODY, Z_BODY)], SEGS, SEG_ROT), 'White', bevel=BEVEL_BODY)
    for s in (-1, 1):                          # s = -1 bottom, +1 top; profiles are bottom -> top
        prof = [(R_CAP_END, Z_CAP_END), (R_CAP, Z_CAP1), (R_CAP, Z_CAP0), (R_BODY - 0.6, Z_CAP0)]
        prof = [(r, s * z) for r, z in prof]
        if s > 0:
            prof.reverse()
        part.add(K.lathe(prof, SEGS, SEG_ROT), 'Yellow', bevel=BEVEL_CAP)
        z0 = Z_CAP0 - Z_SEAM if s > 0 else -Z_CAP0
        part.add(K.lathe([(R_SEAM, z0), (R_SEAM, z0 + Z_SEAM + 0.2)], SEGS, SEG_ROT), 'Navy')
    part.add(K.lathe([(R_TERM, Z_CAP_END - 0.3), (R_TERM, Z_CAP_END + Z_TERM - 0.8), (R_TERM - 1.0, Z_CAP_END + Z_TERM)],
                     SEGS, SEG_ROT), 'White', bevel=0.3)
    part.add(K.lathe([(R_FOOT, -Z_CAP_END - Z_FOOT), (R_FOOT, -Z_CAP_END + 0.3)], SEGS, SEG_ROT), 'Navy')
    for yaw in (0.0, 180.0):                   # front (-X) and back (+X)
        part.add(window_frame(), None, M=K.Rz(yaw), keep_mats=True, bevel=BEVEL_FRAME)
        tri = K.prism(list(reversed(triangle(TRI_W, TRI_H, TRI_ZC))), -(APOTHEM + TRI_OUT), -(APOTHEM - 0.4))
        part.add(tri, 'Yellow', M=K.Rz(yaw))
    for yaw in (90.0, -90.0):                  # side strips (-X rotated onto -Y / +Y)
        strip = K.prism(list(reversed(rounded_rect(STRIP_W, STRIP_H, STRIP_W / 2 - 0.05, WIN_ZC, 1))),
                        -(APOTHEM + STRIP_OUT), -(APOTHEM - 0.6))
        part.add(strip, 'Cyan', M=K.Rz(yaw))
    ob = part.finish(col)
    # re-centre on the bounds so the pivot is the spin / bob centre
    zs = [v.co.z for v in ob.data.vertices]
    dz = -(max(zs) + min(zs)) / 2
    ob.data.transform(Matrix.Translation((0, 0, dz)))
    ob['z_shift_cm'] = round(dz * 100, 2)
    for i, m in enumerate(list(ob.data.materials)):
        name = SLOT_OF[m.name]
        new = bpy.data.materials.get(name) or bpy.data.materials.new(name)
        new.diffuse_color = hex_rgba(HEX[name])
        ob.data.materials[i] = new
    return part, ob


# ---------------------------------------------------------------- checks / export
def checks(ob):
    bm = bmesh.new()
    bm.from_mesh(ob.data)
    res = {'loose_verts': sum(1 for v in bm.verts if not v.link_faces),
           'degenerate_faces': sum(1 for f in bm.faces if f.calc_area() < 1e-9)}
    slot = {i: m.name for i, m in enumerate(ob.data.materials)}
    res['faces_per_slot'] = {n: sum(1 for f in bm.faces if slot[f.material_index] == n) for n in slot.values()}
    bm.free()
    return res


def export_fbx(ob, path):
    bpy.ops.object.select_all(action='DESELECT')
    ob.select_set(True)
    bpy.context.view_layer.objects.active = ob
    bpy.ops.export_scene.fbx(filepath=path, use_selection=True, object_types={'MESH'}, mesh_smooth_type='FACE',
                             add_leaf_bones=False, bake_anim=False, path_mode='STRIP', use_mesh_modifiers=False)


# ---------------------------------------------------------------- shading for the EEVEE shots
def principled(mat, hexcol, emit=0.0, rough=0.55):
    mat.use_nodes = True
    nt = mat.node_tree
    bsdf = nt.nodes.get('Principled BSDF')
    c = hex_rgba(hexcol)
    bsdf.inputs['Base Color'].default_value = c
    bsdf.inputs['Roughness'].default_value = rough
    if emit > 0:
        bsdf.inputs['Emission Color'].default_value = c
        bsdf.inputs['Emission Strength'].default_value = emit
    return mat


def new_mat(name, hexcol, emit=0.0, rough=0.6, alpha=1.0):
    m = bpy.data.materials.new(name)
    principled(m, hexcol, emit, rough)
    m.diffuse_color = hex_rgba(hexcol)
    if alpha < 1.0:
        bsdf = m.node_tree.nodes.get('Principled BSDF')
        bsdf.inputs['Alpha'].default_value = alpha
    return m


def setup_workbench(res=(1024, 1024)):
    sc = bpy.context.scene
    sc.render.engine = 'BLENDER_WORKBENCH'
    sh = sc.display.shading
    sh.light, sh.color_type = 'STUDIO', 'MATERIAL'
    sh.show_shadows, sh.show_cavity, sh.show_object_outline = False, True, True
    sh.cavity_type = 'BOTH'
    sh.object_outline_color = (0.02, 0.05, 0.12)
    sc.render.resolution_x, sc.render.resolution_y = res
    sc.render.film_transparent = False
    sc.view_settings.view_transform = 'Standard'
    sc.world = sc.world or bpy.data.worlds.new('World')
    sc.world.color = (0.55, 0.66, 0.8)


def setup_eevee(res=(1600, 900), world_hex='9FB8D6', world_strength=0.9):
    sc = bpy.context.scene
    sc.render.engine = 'BLENDER_EEVEE'
    sc.render.resolution_x, sc.render.resolution_y = res
    sc.render.film_transparent = False
    sc.view_settings.view_transform = 'Standard'
    w = sc.world or bpy.data.worlds.new('World')
    sc.world = w
    w.use_nodes = True
    bg = w.node_tree.nodes.get('Background')
    bg.inputs['Color'].default_value = hex_rgba(world_hex)
    bg.inputs['Strength'].default_value = world_strength


def aim(cam, eye_ue, tgt_ue, ortho=None, lens=35.0):
    eye, tgt = K.C_UE2B @ Vector(eye_ue), K.C_UE2B @ Vector(tgt_ue)
    cam.location = eye
    cam.rotation_euler = (tgt - eye).to_track_quat('-Z', 'Y').to_euler()
    if ortho:
        cam.data.type, cam.data.ortho_scale = 'ORTHO', ortho / 100.0
    else:
        cam.data.type, cam.data.lens = 'PERSP', lens


def render(path):
    bpy.context.scene.render.filepath = path
    bpy.ops.render.render(write_still=True)


def place(ob, loc_ue, yaw=0.0, tilt=0.0, scale=1.0):
    """Object transform from a UE-space location (cm) and yaw / roll-tilt (deg)."""
    m = K.T(*loc_ue) @ K.Rz(yaw) @ K.Rx(tilt) @ K.S(scale)
    ob.matrix_world = K.ue_to_blender_matrix(m)


def add_mesh(name, bm, mat, col):
    bmesh.ops.transform(bm, matrix=K.C_UE2B, verts=bm.verts)
    bmesh.ops.reverse_faces(bm, faces=bm.faces[:])
    me = bpy.data.meshes.new(name)
    bm.to_mesh(me)
    bm.free()
    me.materials.append(mat)
    ob = bpy.data.objects.new(name, me)
    col.objects.link(ob)
    return ob


def instance_of(src, name, col, mats=None):
    me = src.data.copy()
    if mats:
        for i, m in enumerate(me.materials):
            if m.name in mats:
                me.materials[i] = mats[m.name]
    ob = bpy.data.objects.new(name, me)
    col.objects.link(ob)
    return ob


def blob_shadow(name, loc_ue, r, col, mat):
    bm = K.cyl(r, 0.2, 20, z0=0.0)
    ob = add_mesh(name, bm, mat, col)
    place(ob, loc_ue)
    return ob


def load_coin(col):
    """Append the special coin from its own .blend and give it flat preview materials (sRGB from its README)."""
    if not os.path.exists(COIN):
        return None
    with bpy.data.libraries.load(COIN, link=False) as (src, dst):
        dst.objects = [n for n in src.objects if n == 'SM_SpecialCoin']
    if not dst.objects:
        return None
    ob = dst.objects[0]
    col.objects.link(ob)
    me = ob.data
    cols = {'Navy': ('0B2A56', 0.0), 'Gold': ('FFC83D', 0.0), 'Glow': ('5FF4FF', 3.0)}
    for i, m in enumerate(me.materials):
        h, e = cols.get(m.name.split('.')[0], ('FFFFFF', 0.0))   # appended names may get .001
        me.materials[i] = new_mat('Coin_' + m.name, h, e, rough=0.35)
    return ob


def lamp(name, kind, loc_ue, energy, hexcol='FFFFFF', rot_tgt=None, size=0.0):
    ld = bpy.data.lights.new(name, kind)
    ld.energy = energy
    ld.color = hex_rgba(hexcol)[:3]
    if kind == 'POINT':
        ld.shadow_soft_size = size
    ob = bpy.data.objects.new(name, ld)
    bpy.context.scene.collection.objects.link(ob)
    ob.location = K.C_UE2B @ Vector(loc_ue)
    if rot_tgt:
        ob.rotation_euler = (K.C_UE2B @ Vector(rot_tgt) - ob.location).to_track_quat('-Z', 'Y').to_euler()
    return ob


def player_proxy(col):
    """Very simple stand-in at the player's size (~170 cm): legs, white body, red / blue cap. Scale reference only."""
    mats = {k: new_mat('Proxy_' + k, h, rough=0.7) for k, h in
            (('Skin', 'F2C9A0'), ('Shirt', 'F4F4F4'), ('Pants', '3A3F4A'), ('Cap', 'D8323A'), ('Crown', '2D5BD8'),
             ('Glove', 'D8323A'))}
    parts = [(K.box_span(-14, 14, -22, 22, 0, 70), 'Pants'), (K.box_span(-18, 18, -26, 26, 70, 120), 'Shirt'),
             (K.box_span(-20, 20, -22, 22, 120, 165), 'Skin'), (K.box_span(-22, 22, -24, 24, 150, 178), 'Crown'),
             (K.box_span(18, 40, -20, 20, 152, 160), 'Cap'), (K.box_span(-12, 12, -40, -26, 70, 85), 'Glove'),
             (K.box_span(-12, 12, 26, 40, 70, 85), 'Glove')]
    obs = []
    for i, (bm, m) in enumerate(parts):
        obs.append(add_mesh('Proxy_%d' % i, bm, mats[m], col))
    return obs


def floor(col, size=3000):
    mat = new_mat('Floor', '4A4F58', rough=0.85)
    bm = K.box_span(-size, size, -size, size, -2, 0)
    ob = add_mesh('Floor', bm, mat, col)
    tiles = new_mat('FloorLine', '343840', rough=0.9)
    for k in range(-10, 11):
        add_mesh('LineX%d' % k, K.box_span(k * 150 - 1.5, k * 150 + 1.5, -size, size, 0, 0.1), tiles, col)
        add_mesh('LineY%d' % k, K.box_span(-size, size, k * 150 - 1.5, k * 150 + 1.5, 0, 0.1), tiles, col)
    stripe = new_mat('Hazard', 'E0A020', rough=0.7)
    add_mesh('Hazard', K.box_span(600, 640, -700, 700, 0, 40), stripe, col)
    wall = new_mat('Wall', '5A6270', rough=0.8)
    add_mesh('Wall', K.box_span(640, 700, -1500, 1500, 0, 600), wall, col)
    return ob


# ---------------------------------------------------------------- main
def main():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    for d in ('Blend', 'FBX', 'Logs', 'Screenshots'):
        os.makedirs(os.path.join(ROOT, d), exist_ok=True)
    col = bpy.data.collections.new('RecoveryBattery')
    bpy.context.scene.collection.children.link(col)
    part, ob = build_cell(col)
    fbx = os.path.join(ROOT, 'FBX', 'SM_RecoveryBatteryCell.fbx')
    export_fbx(ob, fbx)

    stats = K.stats(ob)
    stats.update(part.check)
    stats.update(checks(ob))
    stats['z_shift_cm'] = ob['z_shift_cm']
    stats['colors_srgb'] = HEX
    stats['glow_variants_srgb'] = dict(VARIANTS)
    stats['fbx'] = os.path.relpath(fbx, ROOT)

    cam = bpy.data.objects.new('Cam', bpy.data.cameras.new('Cam'))
    bpy.context.scene.collection.objects.link(cam)
    bpy.context.scene.camera = cam
    shots_dir = os.path.join(ROOT, 'Screenshots')

    # 1) turnaround (flat material colours, outlines) -------------------------------------------
    setup_workbench()
    for name, eye in {'front': (-200, 0, 0), 'back': (200, 0, 0), 'side': (0, 200, 0), 'top': (0, 0, 200),
                      'diag': (-150, 110, 70)}.items():
        aim(cam, eye, (0, 0, 0), ortho=55.0)
        render(os.path.join(shots_dir, 'battery_%s.png' % name))

    # 2) game-view mock-ups (EEVEE) -------------------------------------------------------------
    live = {}
    for m in ob.data.materials:
        live[m.name] = m
    principled(live['Body'], HEX['Body'], rough=0.45)
    principled(live['Accent'], HEX['Accent'], rough=0.4)
    principled(live['Navy'], HEX['Navy'], rough=0.5)
    principled(live['Glow'], HEX['Glow'], emit=1.6, rough=0.3)

    stage = bpy.data.collections.new('Stage')
    bpy.context.scene.collection.children.link(stage)
    floor(stage)
    player_proxy(stage)                       # stands at the origin, facing +X (away from the camera)
    shadow_mat = new_mat('Blob', '101418', rough=1.0, alpha=0.55)
    shadow_mat.surface_render_method = 'BLENDED'
    hover = 35.0 + 22.0                       # bottom 35 cm above the floor, half height 22 cm
    bat_loc = (260, 70, hover)
    place(ob, bat_loc, yaw=-35.0, tilt=18.0)
    blob_shadow('BatteryShadow', (bat_loc[0], bat_loc[1], 0.2), 15.0, stage, shadow_mat)
    lamp('Sun', 'SUN', (0, 0, 1000), 3.2, 'FFF4E0', rot_tgt=(300, 200, 0))
    glow = lamp('BatteryGlow', 'POINT', (bat_loc[0], bat_loc[1], 25), 10.0, HEX['Glow'], size=0.1)
    setup_eevee()
    aim(cam, (-320, 90, 250), (240, 60, 40), lens=32.0)
    render(os.path.join(shots_dir, 'battery_game_view.png'))

    # same view with the special coin beside it, to check they read as different pickups
    coin = load_coin(stage)
    if coin:
        coin_loc = (300, 230, 60)
        place(coin, coin_loc, yaw=-30.0)
        blob_shadow('CoinShadow', (coin_loc[0], coin_loc[1], 0.2), 22.0, stage, shadow_mat)
        aim(cam, (-320, 110, 250), (260, 140, 40), lens=32.0)
        render(os.path.join(shots_dir, 'battery_vs_coin.png'))
        coin.hide_render = True
        bpy.data.objects['CoinShadow'].hide_render = True
    stats['coin_comparison'] = bool(coin)

    # 3) glow colour variants (same mesh, only the Glow colour changes) --------------------------
    for o in stage.objects:
        o.hide_render = True
    ob.hide_render = True
    glow.hide_render = True
    sun = bpy.data.objects['Sun']
    sun.hide_render = True
    var_col = bpy.data.collections.new('Variants')
    bpy.context.scene.collection.children.link(var_col)
    vfloor = add_mesh('VarFloor', K.box_span(-400, 400, -400, 400, -2, 0), new_mat('VarFloor', '2A3448', rough=0.9),
                      var_col)
    for i, (label, h) in enumerate(VARIANTS):
        y = (i - 1) * 45.0
        inst = instance_of(ob, 'Variant_' + label, var_col,
                           {'Glow': new_mat('Glow_' + label, h, emit=1.6, rough=0.3)})
        place(inst, (0, y, 30), yaw=-25.0)
        blob_shadow('VarShadow%d' % i, (0, y, 0.2), 13.0, var_col, shadow_mat)
        lamp('VarGlow%d' % i, 'POINT', (-30, y, 2), 2.0, h, size=0.1)   # glow spill on the floor
        cu = bpy.data.curves.new('Label%d' % i, 'FONT')
        cu.body = label
        cu.size = 0.07
        cu.align_x = 'CENTER'
        t = bpy.data.objects.new('Label%d' % i, cu)
        var_col.objects.link(t)
        t.data.materials.append(new_mat('Label%d' % i, 'FFFFFF', emit=1.0))
        t.rotation_euler = (math.radians(90), 0, math.radians(-90))
        t.location = K.C_UE2B @ Vector((-14, y, 3.0))
    setup_eevee((1600, 900), world_hex='1A2234', world_strength=0.6)
    lamp('VarKey', 'SUN', (0, 0, 1000), 3.0, 'FFF4E0', rot_tgt=(150, 80, 0))
    lamp('VarFill', 'SUN', (0, 0, 1000), 1.2, 'E8F0FF', rot_tgt=(300, -60, 500))
    aim(cam, (-190, 0, 80), (0, 0, 28), lens=50.0)
    render(os.path.join(shots_dir, 'battery_color_variants.png'))
    for o in var_col.objects:
        o.hide_render = True
    for o in stage.objects:
        o.hide_render = False
    ob.hide_render = False
    glow.hide_render = False
    sun.hide_render = False

    with open(os.path.join(ROOT, 'Logs', 'build_recovery_battery.json'), 'w') as f:
        json.dump(stats, f, indent=1)
    bpy.ops.wm.save_as_mainfile(filepath=os.path.join(ROOT, 'Blend', 'RecoveryBatteryCell.blend'))
    print('[RecoveryBattery] COMPLETE', json.dumps(stats))


main()
