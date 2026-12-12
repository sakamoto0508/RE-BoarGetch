"""特別コインのきらきらエフェクトのイメージ動画（Blender 5.x、EEVEE）。UEのAssetには触らない。

    blender -b SourceArt/SpecialCoin/Blend/SpecialCoin.blend --python SourceArt/SpecialCoin/Scripts/concept_sparkle.py -- [still|render|encode]

still  : 確認用に数コマだけ描く
render : 全コマを描く（Preview/concept_frames/）
encode : MP4にする（Preview/SpecialCoin_sparkle_concept.mp4。続けて 連番フォルダ名 出力名 を渡すとその連番をMP4にする）
コインの回転（144度/秒）・浮遊（±6cm、1.75秒）はゲームの設定値と同じ。長さの単位は、VARIANTS内はcm、Blender上はm。
"""
import math
import os
import random
import sys

import bpy
import numpy as np
from mathutils import Matrix, Quaternion, Vector

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, '..'))
PREVIEW = os.path.join(ROOT, 'Preview')
FRAMES = os.path.join(PREVIEW, 'concept_frames')
FONT = os.path.join(ROOT, '..', 'Fonts', 'MPLUS1p', 'MPLUS1p-ExtraBold.ttf')
ARGS = sys.argv[sys.argv.index('--') + 1:] if '--' in sys.argv else []
MODE = ARGS[0] if ARGS else 'still'
FPS = 30
RES = (1280, 720)
COIN_Z = 0.62
SPACING = 1.0
START_DEG, SPIN_DEG = -35, 144
STAR_SCALE = 1.4
"""星の画像はふちが透明なので、指定したcmに見えるように広げる。"""

# キー, 見出し, 説明
VARIANTS = [
    ('now', '現状', '2〜3秒に1粒だけ'),
    ('a', 'A 反射のきらり', '光の帯が走り、ふちで大きく光る'),
    ('b', 'B 星がまたたく', 'まわりで大小の星が光る＋反射'),
    ('c', 'C 光がめぐる', '2つの光が尾を引いて回る＋光の粒'),
]
SHOTS = [('all', 8.0), ('a', 5.0), ('b', 5.0), ('c', 5.0)]


# ---------------------------------------------------------------- 粒
def pop(u, peak=0.3):
    """素早く開いて、ゆっくり閉じる大きさの変化。"""
    return math.sin(0.5 * math.pi * u / peak) if u < peak else math.cos(0.5 * math.pi * (u - peak) / (1 - peak))


def star(birth, life, pos, size, space='world', vel=(0, 0, 0), tex='star', roll=0.0, spin=0.0, peak=0.3):
    return dict(birth=birth, life=life, pos=Vector(pos), size=size, space=space, vel=Vector(vel), tex=tex, roll=roll,
                spin=spin, peak=peak)


def sweeps(key, total):
    """反射の帯が走り始める時刻。"""
    if key not in ('a', 'b'):
        return []
    # 真横を向いたときに光ると星だけが宙に浮くので、面がカメラを向く時刻（半回転ごと）に合わせる。
    face = -START_DEG / SPIN_DEG + 180 / SPIN_DEG * (1 if key == 'a' else 2)
    return [face - SWEEP_TIME * 0.6 + 360 / SPIN_DEG * i for i in range(int(total * SPIN_DEG / 360) + 1)]


SWEEP_TIME = 0.5


def flare(rng, t, size):
    """帯が抜けたふち（右上）で光る大きな星と、少し遅れる小さな星。画面から見て常に手前に出す。"""
    out = [star(t, 0.6, (-12, -17, 17), size, 'bob', spin=0.5, peak=0.25)]
    for dt, p, s in ((0.12, (-12, -27, 8), 0.4), (0.2, (-12, -7, 27), 0.32)):
        out.append(star(t + dt, 0.45, p, size * s, 'bob'))
    return out


def particles(key, total):
    rng = random.Random(7)
    out = []
    if key == 'now':
        t = 1.0
        while t < total:
            a = rng.uniform(0, math.tau)
            out.append(star(t, 0.25, (rng.choice((-7, 7)), 21 * math.cos(a), 21 * math.sin(a)), 16, 'coin'))
            t += rng.uniform(2, 3)
    if key == 'a':
        for t in sweeps('a', total):
            out += flare(rng, t + SWEEP_TIME * 0.75, 27)
    if key == 'b':
        for t in sweeps('b', total):
            out += flare(rng, t + SWEEP_TIME * 0.75, 23)
        t, last = -1.0, 0.0
        while t < total:
            last += 2.4 + rng.uniform(-0.5, 0.5)  # 同じ場所に続けて出ないよう黄金角に近い角度でずらす
            r = rng.uniform(23, 36)
            size = rng.choice((8, 10, 12, 15, 20))
            out.append(star(t, rng.uniform(0.5, 0.85), (rng.uniform(-16, 10), r * math.cos(last), r * math.sin(last)), size,
                            'bob', (0, 0, 5), roll=rng.uniform(-0.2, 0.2), spin=rng.uniform(-0.5, 0.5)))
            t += rng.uniform(0.11, 0.2)
    if key == 'c':
        for k in range(2):
            t = -1.0
            while t < total:
                p = orbit(t, k)
                j = Vector([rng.uniform(-1.6, 1.6) for _ in range(3)])
                big = rng.random() < 0.22
                out.append(star(t, rng.uniform(0.45, 0.75), p + j, rng.uniform(9, 12) if big else rng.uniform(3.5, 6), 'bob',
                                (0, 0, -6), tex='star' if big else 'dot', peak=0.08))
                t += 0.022
        t = -1.0
        while t < total:
            a, r = rng.uniform(0, math.tau), rng.uniform(10, 30)
            out.append(star(t, rng.uniform(0.9, 1.4), (r * math.cos(a), r * math.sin(a), rng.uniform(-34, -12)), rng.uniform(3, 6),
                            'world', (0, 0, 32), tex='dot'))
            t += 0.13
    return out


def orbit(t, k):
    a = math.tau * (t / 1.7) + math.pi * k
    tilt = math.radians(24)
    x, y = 33 * math.cos(a), 33 * math.sin(a)
    return Vector((x, y * math.cos(tilt), y * math.sin(tilt) * (1 if k == 0 else -1)))


# ---------------------------------------------------------------- 素材
def lin(h):
    c = [int(h[i:i + 2], 16) / 255 for i in (0, 2, 4)]
    return [x / 12.92 if x <= 0.04045 else ((x + 0.055) / 1.055) ** 2.4 for x in c]


def image(name, rgb, a):
    n = a.shape[0]
    im = bpy.data.images.new(name, n, n, alpha=True, float_buffer=True)
    im.colorspace_settings.name = 'Non-Color'
    im.alpha_mode = 'CHANNEL_PACKED'
    im.pixels.foreach_set(np.dstack([rgb, a]).astype(np.float32).ravel())
    im.pack()
    return im


def textures():
    n = 256
    v = (np.arange(n) + 0.5) / n * 2 - 1
    x, y = np.meshgrid(v, v)
    r = np.hypot(x, y)
    edge, core, white = np.array(lin('FFA800')), np.array(lin('FFD83A')), np.array([1.0, 1.0, 0.88])

    def ramp(s):
        """s: 1=中心 0=ふち。明るい背景でも形が残るよう、ふちは濃い金色にする。"""
        k1, k2 = np.clip(s / 0.28, 0, 1)[..., None], np.clip((s - 0.22) / 0.25, 0, 1)[..., None]
        return (edge * (1 - k1) + core * k1) * (1 - k2) + white * k2

    s = 1 - (np.abs(x) ** 0.55 + np.abs(y) ** 0.55) / 0.97
    glow = np.clip(1 - r / 0.62, 0, 1) ** 2 * 0.45
    a = np.maximum(np.clip(s / 0.05, 0, 1), glow)
    rgb = np.where((s > 0)[..., None], ramp(np.clip(s, 0, 1)), edge)
    d = 1 - r
    return {'star': image('star', rgb, a), 'dot': image('dot', ramp(np.clip(d - 0.35, 0, 1)), np.clip(d, 0, 1) ** 0.9 * np.clip(d / 0.5, 0, 1))}


def sprite_material(im):
    m = bpy.data.materials.new('FX_' + im.name)
    m.use_nodes = True
    m.surface_render_method = 'BLENDED'
    nt = m.node_tree
    nt.nodes.clear()
    N, L = nt.nodes.new, nt.links.new
    tex, info, mul, em, tr, mix, out = (N('ShaderNodeTexImage'), N('ShaderNodeObjectInfo'), N('ShaderNodeMath'),
                                        N('ShaderNodeEmission'), N('ShaderNodeBsdfTransparent'), N('ShaderNodeMixShader'),
                                        N('ShaderNodeOutputMaterial'))
    tex.image = im
    tex.extension = 'CLIP'
    mul.operation = 'MULTIPLY'
    L(tex.outputs['Color'], em.inputs['Color'])
    L(tex.outputs['Alpha'], mul.inputs[0])
    L(info.outputs['Alpha'], mul.inputs[1])
    L(mul.outputs[0], mix.inputs[0])
    L(tr.outputs[0], mix.inputs[1])
    L(em.outputs[0], mix.inputs[2])
    L(mix.outputs[0], out.inputs[0])
    return m


def flat(name, rgb, emit=0.0, alpha=1.0):
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    b = m.node_tree.nodes['Principled BSDF']
    b.inputs['Base Color'].default_value = (*rgb, 1)
    b.inputs['Roughness'].default_value = 0.9
    b.inputs['Specular IOR Level'].default_value = 0.1
    if emit:
        b.inputs['Base Color'].default_value = (0, 0, 0, 1)
        b.inputs['Emission Color'].default_value = (*rgb, 1)
        b.inputs['Emission Strength'].default_value = emit
    if alpha < 1:
        b.inputs['Alpha'].default_value = alpha
        m.surface_render_method = 'BLENDED'
    return m


def coin_materials(me):
    """頂点カラーの色を使い、反射の帯（Object Color：R=位置、G=強さ）を足す。"""
    attr = 'PreviewCol'  # `Col` はUEのMaterial用のトーンマスク
    for m in me.materials:
        nt = m.node_tree
        N, L = nt.nodes.new, nt.links.new
        b = next(n for n in nt.nodes if n.type == 'BSDF_PRINCIPLED')
        col = N('ShaderNodeVertexColor')
        col.layer_name = attr
        L(col.outputs['Color'], b.inputs['Base Color'])
        b.inputs['Roughness'].default_value = 0.6
        b.inputs['Metallic'].default_value = 0.0
        tc, sep, info, icol = N('ShaderNodeTexCoord'), N('ShaderNodeSeparateXYZ'), N('ShaderNodeObjectInfo'), N('ShaderNodeSeparateColor')
        L(tc.outputs['Object'], sep.inputs[0])
        L(info.outputs['Color'], icol.inputs[0])

        def math_node(op, a, b_, c=None):
            n = N('ShaderNodeMath')
            n.operation = op
            for i, v in enumerate((a, b_, c)):
                if v is None:
                    continue
                if isinstance(v, (int, float)):
                    n.inputs[i].default_value = v
                else:
                    L(v, n.inputs[i])
            return n.outputs[0]
        # 帯の座標はワールド基準の向きで斜め（G側で裏表の符号を吸収するためBに符号を入れる）
        side = math_node('MULTIPLY_ADD', icol.outputs['Blue'], 2.0, -1.0)
        y = math_node('MULTIPLY', sep.outputs['Y'], side)
        diag = math_node('SUBTRACT', math_node('MULTIPLY', sep.outputs['Z'], 0.6), math_node('MULTIPLY', y, 0.8))
        pos = math_node('MULTIPLY_ADD', icol.outputs['Red'], 0.8, -0.4)
        dist = math_node('ABSOLUTE', math_node('SUBTRACT', diag, pos), 0.0)
        band = math_node('MINIMUM', math_node('MAXIMUM', math_node('MULTIPLY_ADD', dist, -22.0, 1.5), 0.0), 1.0)
        amount = math_node('MULTIPLY', band, icol.outputs['Green'])
        em = N('ShaderNodeEmission')
        em.inputs[0].default_value = (1.0, 0.93, 0.6, 1)
        mix = N('ShaderNodeMixShader')
        out = next(n for n in nt.nodes if n.type == 'OUTPUT_MATERIAL')
        L(amount, mix.inputs[0])
        L(b.outputs[0], mix.inputs[1])
        L(em.outputs[0], mix.inputs[2])
        L(mix.outputs[0], out.inputs[0])
        if m.name == 'Glow':
            b.inputs['Emission Color'].default_value = (*lin('5FF4FF'), 1)
            b.inputs['Emission Strength'].default_value = 0.6


def box(name, size, loc, mat):
    bpy.ops.mesh.primitive_cube_add(size=1, location=loc)
    o = bpy.context.object
    o.name, o.scale = name, size
    o.data.materials.append(mat)
    return o


def build_set():
    """見張り台に似せた明るい背景。"""
    rng = random.Random(3)
    wood = [flat('wood%d' % i, lin(h)) for i, h in enumerate(('C99A5C', 'D2A466', 'BE8F52'))]
    post = flat('post', lin('A87440'))
    for i in range(16):
        box('plank', (0.29, 9, 0.06), (-2.3 + 0.3 * i, 0, -0.03), wood[rng.randrange(3)])
    for i in range(8):
        box('post', (0.12, 0.12, 1.0), (2.2, -4.2 + 1.2 * i, 0.5), post)
    for z in (0.5, 0.98):
        box('rail', (0.09, 9, 0.13), (2.2, 0, z), post)
    box('grass', (40, 60, 0.1), (20, 0, -1.6), flat('grass', lin('8FBF4A')))
    greens = [flat('leaf%d' % i, lin(h)) for i, h in enumerate(('4F9A48', '6DB356', '3E8443'))]
    for i in range(9):
        bpy.ops.mesh.primitive_ico_sphere_add(subdivisions=2, radius=rng.uniform(1.3, 2.4), location=(rng.uniform(9, 15), -9 + 2.3 * i, rng.uniform(-0.9, 0.6)))
        bpy.context.object.data.materials.append(greens[i % 3])
    sun = bpy.data.objects.new('Sun', bpy.data.lights.new('Sun', 'SUN'))
    sun.data.energy, sun.data.angle, sun.data.color = 2.4, 0.02, (1.0, 0.95, 0.85)
    sun.rotation_euler = (math.radians(28), math.radians(-38), 0)
    bpy.context.scene.collection.objects.link(sun)
    w = bpy.context.scene.world or bpy.data.worlds.new('W')
    bpy.context.scene.world = w
    w.use_nodes = True
    bg = next(n for n in w.node_tree.nodes if n.type == 'BACKGROUND')
    bg.inputs[0].default_value = (*lin('F0F4F2'), 1)
    bg.inputs[1].default_value = 0.95


# ---------------------------------------------------------------- 実行
class Stage:
    def __init__(self):
        sc = bpy.context.scene
        self.sc = sc
        sc.render.engine = 'BLENDER_EEVEE'
        sc.render.resolution_x, sc.render.resolution_y = RES
        sc.render.resolution_percentage = 100
        sc.render.film_transparent = False
        sc.eevee.taa_render_samples = 16
        sc.view_settings.view_transform = 'Standard'
        sc.view_settings.look = 'None'
        src = bpy.data.objects['SM_SpecialCoin']
        coin_materials(src.data)
        self.coins = {}
        for key, _, _ in VARIANTS:
            o = src.copy()
            o.rotation_mode = 'QUATERNION'
            sc.collection.objects.link(o)
            self.coins[key] = o
        src.hide_render = True
        build_set()
        self.cam = bpy.data.objects['Cam']
        self.cam.rotation_mode = 'QUATERNION'
        sc.camera = self.cam
        self.cam.data.type = 'PERSP'
        self.cam.data.clip_start = 0.02
        self.mats = {k: sprite_material(v) for k, v in textures().items()}
        bpy.ops.mesh.primitive_plane_add(size=1)
        base = bpy.context.object
        base.hide_render = True
        self.plane = {}
        for k, m in self.mats.items():
            me = base.data.copy()
            me.materials.clear()
            me.materials.append(m)
            self.plane[k] = me
        self.pool = {k: [] for k in self.mats}
        self.labels = []
        self.font = bpy.data.fonts.load(FONT)
        self.white = flat('label', (1, 1, 1), 1.0)
        self.navy = flat('plate', lin('0B2A56'), 1.0, 0.85)

    def label(self, text, u, v, size):
        """画面座標（-1〜1）に文字を置く。カメラの子なので寄りでも同じ大きさ。"""
        d = 0.1
        half_w = d * 0.5 * self.cam.data.sensor_width / self.cam.data.lens
        half_h = half_w * RES[1] / RES[0]
        c = bpy.data.curves.new('t', 'FONT')
        c.body, c.font, c.size, c.align_x, c.align_y = text, self.font, size * half_h, 'CENTER', 'CENTER'
        c.materials.append(self.white)
        o = bpy.data.objects.new('t', c)
        o.parent = self.cam
        o.location = (u * half_w, v * half_h, -d)
        self.sc.collection.objects.link(o)
        bpy.context.view_layer.update()
        self.labels.append(o)
        return o.dimensions.x / half_w / 2, half_w, half_h

    def caption(self, title, sub, u, v, size):
        w1, hw, hh = self.label(title, u, v, size)
        w2 = self.label(sub, u, v - size * 1.15, size * 0.62)[0] if sub else 0
        bpy.ops.mesh.primitive_plane_add(size=2)
        p = bpy.context.object
        p.data.materials.append(self.navy)
        p.parent = self.cam
        top, bottom = v + size * 0.75, v - size * (1.75 if sub else 0.75)
        p.location = (u * hw * 1.005, (top + bottom) / 2 * hh * 1.005, -0.1005)
        p.scale = ((max(w1, w2) + 0.02) * hw, (top - bottom) / 2 * hh, 1)
        self.labels.append(p)

    def setup(self, shot):
        for o in self.labels:
            bpy.data.objects.remove(o)
        self.labels = []
        keys = [v[0] for v in VARIANTS] if shot == 'all' else [shot]
        self.keys = keys
        self.origin = {k: Vector((0, (len(keys) - 1) / 2 * SPACING - i * SPACING, COIN_Z)) for i, k in enumerate(keys)}
        self.parts = {k: particles(k, 9.0) for k in keys}
        eye, tgt = (Vector((-3.9, 0, 1.15)), Vector((0, 0, 0.6))) if shot == 'all' else (Vector((-1.75, 0.25, 0.95)), Vector((0, 0, 0.57)))
        self.cam.data.lens = 36
        self.cam.location = eye
        self.cam.rotation_quaternion = (tgt - eye).to_track_quat('-Z', 'Y')
        bpy.context.view_layer.update()
        if shot == 'all':
            for i, (k, title, _) in enumerate(VARIANTS):
                self.caption(title, '', (i - 1.5) * 0.505, -0.82, 0.085)
        else:
            _, title, sub = next(v for v in VARIANTS if v[0] == shot)
            self.caption(title, sub, 0, -0.74, 0.1)

    def sprite(self, tex, i):
        pool = self.pool[tex]
        while len(pool) <= i:
            o = bpy.data.objects.new('fx', self.plane[tex])
            o.rotation_mode = 'QUATERNION'
            o.visible_shadow = False
            self.sc.collection.objects.link(o)
            pool.append(o)
        return pool[i]

    def pose(self, t):
        for k, o in self.coins.items():
            o.hide_render = k not in self.keys
        used = {k: 0 for k in self.mats}
        cam_q = self.cam.rotation_quaternion
        for i, k in enumerate(self.keys):
            o = self.coins[k]
            bob = Vector((0, 0, 0.06 * math.sin(math.tau * t / 1.75)))
            angle = math.radians(START_DEG + SPIN_DEG * t)
            q = Quaternion((0, 0, 1), angle)
            o.location = self.origin[k] + bob
            o.rotation_quaternion = q
            s = next((s for s in sweeps(k, 9.0) if s <= t < s + SWEEP_TIME), None)
            facing = 1.0 if math.cos(angle) >= 0 else 0.0
            o.color = ((t - s) / SWEEP_TIME, 0.9, facing, 1) if s is not None else (0, 0, facing, 1)
            for p in self.parts[k]:
                u = (t - p['birth']) / p['life']
                if not 0 <= u < 1:
                    continue
                local = (p['pos'] + p['vel'] * (t - p['birth'])) * 0.01
                if p['space'] == 'coin':
                    local = q @ local
                world = self.origin[k] + local + (bob if p['space'] != 'world' else Vector())
                sp = self.sprite(p['tex'], used[p['tex']])
                used[p['tex']] += 1
                scale = p['size'] * 0.01 * STAR_SCALE * max(pop(u, p['peak']), 0.01)
                sp.location = world
                sp.scale = (scale, scale, 1)
                sp.rotation_quaternion = cam_q @ Quaternion((0, 0, 1), p['roll'] + p['spin'] * (u - 0.3))
                sp.color = (1, 1, 1, min(1.0, (1 - u) / 0.12))
                sp.hide_render = False
        for k, pool in self.pool.items():
            for o in pool[used[k]:]:
                o.hide_render = True

    def shoot(self, path):
        self.sc.render.image_settings.file_format = 'PNG'
        self.sc.render.filepath = path
        bpy.ops.render.render(write_still=True)


def encode(folder='concept_frames', output='SpecialCoin_sparkle_concept.mp4'):
    frames = os.path.join(PREVIEW, folder)
    files = sorted(f for f in os.listdir(frames) if f.startswith('f') and f.endswith('.png'))
    sc = bpy.context.scene
    se = sc.sequence_editor_create()
    strip = se.strips.new_image(name='c', filepath=os.path.join(frames, files[0]), channel=1, frame_start=1)
    for f in files[1:]:
        strip.elements.append(f)
    sc.render.resolution_x, sc.render.resolution_y = RES
    sc.render.resolution_percentage = 100
    sc.render.fps = FPS
    sc.view_settings.view_transform = 'Standard'
    sc.frame_start, sc.frame_end = 1, len(files)
    st = sc.render.image_settings
    if hasattr(st, 'media_type'):
        st.media_type = 'VIDEO'
    st.file_format = 'FFMPEG'
    ff = sc.render.ffmpeg
    ff.format, ff.codec, ff.constant_rate_factor, ff.audio_codec = 'MPEG4', 'H264', 'HIGH', 'NONE'
    sc.render.use_sequencer = True
    sc.render.filepath = os.path.join(PREVIEW, output)
    bpy.ops.render.render(animation=True)
    print('[Concept] wrote', sc.render.filepath, len(files), 'frames')


os.makedirs(FRAMES, exist_ok=True)
if MODE == 'encode':
    encode(*ARGS[1:])
else:
    stage = Stage()
    index = 0
    for name, sec in SHOTS:
        stage.setup(name)
        for i in range(int(sec * FPS)):
            t = i / FPS
            if MODE == 'render':
                stage.pose(t)
                stage.shoot(os.path.join(FRAMES, 'f%04d.png' % index))
            elif i in ((36, 84) if name == 'all' else (24, 42)):
                stage.pose(t)
                stage.shoot(os.path.join(PREVIEW, 'still_%s_%03d.png' % (name, i)))
            index += 1
