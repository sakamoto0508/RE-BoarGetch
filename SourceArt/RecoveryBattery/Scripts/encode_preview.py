"""capture_recovery_battery_pickup.py が撮った連番PNGを、Blender（FFmpeg内蔵）でMP4にする（確認用、30fps、音なし）。

    blender -b --factory-startup --python SourceArt/RecoveryBattery/Scripts/encode_preview.py

入力: SourceArt/RecoveryBattery/Preview/frames/<clip>/f0000.png …
出力: SourceArt/RecoveryBattery/Preview/RecoveryBattery_<clip>.mp4（Preview/ はGit管理外）
     pickup は Playerの周りを切り出した寄り（RecoveryBattery_pickup_closeup.mp4、回復VFXを見る用）も作る。
"""
import os

import bpy
import numpy as np

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), '..', '..', '..'))
PREVIEW = os.path.join(ROOT, 'SourceArt', 'RecoveryBattery', 'Preview')
FRAMES = os.path.join(PREVIEW, 'frames')
FPS = 30
CLOSEUP = {'pickup': (0.26, 0.38, 0.45)}
"""寄りの切り出し：clip → (左端, 上端, 幅) を画面に対する割合で。高さは16:9。TPSカメラなのでPlayerはほぼ画面中央下に居る。"""


def make_closeup(clip, rect):
    src = os.path.join(FRAMES, clip)
    dst = os.path.join(FRAMES, clip + '_closeup')
    os.makedirs(dst, exist_ok=True)
    for f in os.listdir(dst):
        os.remove(os.path.join(dst, f))
    for f in sorted(f for f in os.listdir(src) if f.endswith('.png')):
        im = bpy.data.images.load(os.path.join(src, f))
        w, h = im.size
        px = np.empty(w * h * 4, dtype=np.float32)
        im.pixels.foreach_get(px)
        px = px.reshape(h, w, 4)[::-1]
        cw = int(w * rect[2]); ch = cw * 9 // 16
        x0, y0 = int(w * rect[0]), int(h * rect[1])
        crop = np.ascontiguousarray(px[y0:y0 + ch, x0:x0 + cw][::-1])
        out = bpy.data.images.new('c', cw, ch)
        out.pixels.foreach_set(crop.ravel())
        out.filepath_raw = os.path.join(dst, f)
        out.file_format = 'PNG'
        out.save()
        bpy.data.images.remove(out)
        bpy.data.images.remove(im)


def encode_size(clip, w, h):
    if clip.endswith('_closeup'):
        return 1280, 720
    return w, h


def encode(clip):
    src = os.path.join(FRAMES, clip)
    files = sorted(f for f in os.listdir(src) if f.endswith('.png'))
    if not files:
        return
    scene = bpy.context.scene
    if scene.sequence_editor:
        scene.sequence_editor_clear()
    se = scene.sequence_editor_create()
    strips = se.strips if hasattr(se, 'strips') else se.sequences
    strip = strips.new_image(name=clip, filepath=os.path.join(src, files[0]), channel=1, frame_start=1)
    for f in files[1:]:
        strip.elements.append(f)
    img = bpy.data.images.load(os.path.join(src, files[0]))
    scene.render.resolution_x, scene.render.resolution_y = encode_size(clip, img.size[0], img.size[1])
    scene.render.resolution_percentage = 100
    scene.render.fps = FPS
    scene.frame_start, scene.frame_end = 1, len(files)
    settings = scene.render.image_settings
    if hasattr(settings, 'media_type'):
        settings.media_type = 'VIDEO'
    settings.file_format = 'FFMPEG'
    scene.render.ffmpeg.format = 'MPEG4'
    scene.render.ffmpeg.codec = 'H264'
    scene.render.ffmpeg.constant_rate_factor = 'HIGH'
    scene.render.ffmpeg.audio_codec = 'NONE'
    scene.render.use_sequencer = True
    scene.render.filepath = os.path.join(PREVIEW, 'RecoveryBattery_%s.mp4' % clip)
    bpy.ops.render.render(animation=True)
    print('[BatteryCapture] wrote', scene.render.filepath, len(files), 'frames')


for clip, rect in CLOSEUP.items():
    if os.path.isdir(os.path.join(FRAMES, clip)):
        make_closeup(clip, rect)

for name in sorted(os.listdir(FRAMES)):
    if os.path.isdir(os.path.join(FRAMES, name)):
        encode(name)
