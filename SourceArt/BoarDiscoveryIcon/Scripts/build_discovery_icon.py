"""T_BoarDiscoveryIcon：Boarがプレイヤーを発見したときに頭上へ出す「！」（採用案 B-2 TOY PLASTIC）。

肉厚で角を面取りした「！」を正射影カメラで斜め上から写し、面の向きごとに単色を割り当てて疑似3Dの透過PNGにします。
- 正面：鮮やかな赤／上面：明るい赤〜ピンク／側面：深い赤／縁取り：ダークネイビー（反転ハルの輪郭）
- 発光・走査線・グラデーションは使いません（少ない色面で立体感を出す）。
Workbench（Flat）で描くので、Materialの色がそのまま画素になります。色はsRGBの16進で指定します。

Run: "C:/Program Files/Blender Foundation/Blender 5.2/blender.exe" -b --python build_discovery_icon.py
出力：../Textures/T_BoarDiscoveryIcon.png（256x512、上下左右に透明の余白）、../Blend/BoarDiscoveryIcon.blend
"""
import math
import os

import bmesh
import bpy
from mathutils import Vector

ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..'))
PNG = os.path.join(ROOT, 'Textures', 'T_BoarDiscoveryIcon.png')
BLEND = os.path.join(ROOT, 'Blend', 'BoarDiscoveryIcon.blend')
RES = (256, 512)

# 色面（sRGB）。面の法線で選びます。
COLORS = {
    'front': 'E8212C',        # 正面
    'top': 'FF9EAE',          # 上面（平ら）
    'top_bevel': 'FF5866',    # 正面と上面の間の面取り
    'side': '9E0F1D',         # 側面
    'side_bevel': 'C41826',   # 正面と側面の間の面取り
    'bottom': '6E0814',       # 下面
    'highlight': 'FFC9D1',    # 正面の小さな艶（プラスチックの映り込み）
    'outline': '141E48',      # 縁取り
}

# 形（Blender単位。比率だけが意味を持ちます）。
BAR_TOP_W, BAR_BOTTOM_W, BAR_H = 1.00, 0.60, 2.25
DOT_W, DOT_H = 0.70, 0.62
GAP = 0.30
DEPTH = 0.72
CHAMFER = 0.13
OUTLINE = 0.085

# 斜め上・やや右から見下ろし、上面と右側面を見せます。
CAM_PITCH_DEG, CAM_YAW_DEG = 16.0, 18.0
ORTHO_SCALE = 3.8


def srgb(hex_code):
    c = [int(hex_code[i:i + 2], 16) / 255.0 for i in (0, 2, 4)]
    lin = [x / 12.92 if x <= 0.04045 else ((x + 0.055) / 1.055) ** 2.4 for x in c]
    return (*lin, 1.0)


def reset():
    bpy.ops.wm.read_factory_settings(use_empty=True)


def material(name):
    m = bpy.data.materials.get(name) or bpy.data.materials.new(name)
    m.diffuse_color = srgb(COLORS[name])
    return m


def prism(name, z0, z1, w_bottom, w_top):
    """正面が -Y を向く台形柱（上が広い）。角はbmeshのbevelで1段だけ面取りします。"""
    bm = bmesh.new()
    d = DEPTH / 2
    pts = [(-w_bottom / 2, z0), (w_bottom / 2, z0), (w_top / 2, z1), (-w_top / 2, z1)]
    front = [bm.verts.new((x, -d, z)) for x, z in pts]
    back = [bm.verts.new((x, d, z)) for x, z in pts]
    bm.faces.new(front[::-1])
    bm.faces.new(back)
    for i in range(4):
        j = (i + 1) % 4
        bm.faces.new((front[i], front[j], back[j], back[i]))
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    bmesh.ops.bevel(bm, geom=list(bm.edges), offset=CHAMFER, segments=1, affect='EDGES', profile=0.5)
    mesh = bpy.data.meshes.new(name)
    bm.to_mesh(mesh)
    bm.free()
    obj = bpy.data.objects.new(name, mesh)
    bpy.context.scene.collection.objects.link(obj)
    return obj


def classify(n):
    """法線から色面を選びます。斜めの面取り面は、隣り合う2面の中間色にします。"""
    if n.z < -0.55:
        return 'bottom'
    if n.z > 0.8:
        return 'top'
    if n.z > 0.35:
        return 'top_bevel'
    if abs(n.x) > 0.8:
        return 'side'
    if abs(n.x) > 0.35:
        return 'side_bevel'
    return 'front'


def paint(obj):
    names = ['front', 'top', 'top_bevel', 'side', 'side_bevel', 'bottom']
    for n in names:
        obj.data.materials.append(material(n))
    for poly in obj.data.polygons:
        poly.material_index = names.index(classify(poly.normal))


def add_outline(obj):
    """反転ハル：外側へ厚みを付けて法線を反転し、背面カリングで輪郭だけを残します。"""
    obj.data.materials.append(material('outline'))
    mod = obj.modifiers.new('Outline', 'SOLIDIFY')
    mod.thickness = OUTLINE
    mod.offset = 1.0
    mod.use_flip_normals = True
    mod.use_rim = False
    mod.material_offset = len(obj.data.materials) - 1


def highlight(x0, x1, z0, z1):
    """正面の左上に置く細い艶。正面よりわずかに手前へ浮かせます（輪郭は付けません）。"""
    y = -DEPTH / 2 - 0.004
    mesh = bpy.data.meshes.new('Highlight')
    mesh.from_pydata([(x0, y, z0), (x1, y, z0), (x1 + 0.03, y, z1), (x0 + 0.03, y, z1)], [], [(0, 1, 2, 3)])
    obj = bpy.data.objects.new('Highlight', mesh)
    obj.data.materials.append(material('highlight'))
    bpy.context.scene.collection.objects.link(obj)
    if obj.data.polygons[0].normal.y > 0:
        obj.data.flip_normals()
    return obj


def camera(target):
    pitch, yaw = math.radians(CAM_PITCH_DEG), math.radians(CAM_YAW_DEG)
    # 正面（-Y側）から、右・上へ回り込んだ位置から見ます。
    direction = Vector((-math.sin(yaw) * math.cos(pitch), math.cos(yaw) * math.cos(pitch), -math.sin(pitch)))
    cam_data = bpy.data.cameras.new('Camera')
    cam_data.type = 'ORTHO'
    cam_data.ortho_scale = ORTHO_SCALE
    cam = bpy.data.objects.new('Camera', cam_data)
    cam.location = target - direction * 20.0
    cam.rotation_euler = direction.to_track_quat('-Z', 'Y').to_euler()
    bpy.context.scene.collection.objects.link(cam)
    bpy.context.scene.camera = cam


def render_settings():
    s = bpy.context.scene
    s.render.engine = 'BLENDER_WORKBENCH'
    s.display.shading.light = 'FLAT'
    s.display.shading.color_type = 'MATERIAL'
    s.display.shading.show_backface_culling = True
    s.display.shading.show_object_outline = False
    s.display.shading.show_cavity = False
    s.display.shading.show_shadows = False
    s.display.shading.show_specular_highlight = False
    s.display.render_aa = '32'
    s.view_settings.view_transform = 'Standard'
    s.view_settings.look = 'None'
    s.render.film_transparent = True
    s.render.resolution_x, s.render.resolution_y = RES
    s.render.resolution_percentage = 100
    s.render.image_settings.file_format = 'PNG'
    s.render.image_settings.color_mode = 'RGBA'
    s.render.filepath = PNG


def alpha_bounds(path):
    """描いたPNGの不透明部分の範囲（画素）。余白が残っているか（Clamp時に外側が透明になるか）を確かめます。"""
    img = bpy.data.images.load(path)
    w, h = img.size
    px = img.pixels[:]
    xs, ys = [], []
    for y in range(h):
        row = y * w * 4
        for x in range(w):
            if px[row + x * 4 + 3] > 0.02:
                xs.append(x)
                ys.append(y)
    return min(xs), max(xs), h - 1 - max(ys), h - 1 - min(ys), w, h


reset()
dot = prism('Dot', 0.0, DOT_H, DOT_W, DOT_W)
bar = prism('Bar', DOT_H + GAP, DOT_H + GAP + BAR_H, BAR_BOTTOM_W, BAR_TOP_W)
for o in (bar, dot):
    paint(o)
    add_outline(o)
top = DOT_H + GAP + BAR_H
highlight(-BAR_TOP_W / 2 + 0.17, -BAR_TOP_W / 2 + 0.30, top - 1.05, top - 0.24)
camera(Vector((0.0, 0.0, top / 2)))
render_settings()
os.makedirs(os.path.dirname(PNG), exist_ok=True)
os.makedirs(os.path.dirname(BLEND), exist_ok=True)
bpy.ops.render.render(write_still=True)
x0, x1, y0, y1, w, h = alpha_bounds(PNG)
print('ICON_BOUNDS x=%d..%d y=%d..%d of %dx%d (margin L%d R%d T%d B%d)' % (x0, x1, y0, y1, w, h, x0, w - 1 - x1, y0, h - 1 - y1))
bpy.ops.wm.save_as_mainfile(filepath=BLEND)
