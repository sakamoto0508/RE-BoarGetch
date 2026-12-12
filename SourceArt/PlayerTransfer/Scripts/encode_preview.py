"""capture_player_transfer.py が撮った連番PNGを、Blender（FFmpeg内蔵）でMP4にする（確認用、30fps、音なし）。

    blender -b --factory-startup --python SourceArt/PlayerTransfer/Scripts/encode_preview.py

入力: SourceArt/PlayerTransfer/Preview/frames/<clip>/f0000.png …
出力: SourceArt/PlayerTransfer/Preview/PlayerTransfer_<clip>.mp4（Preview/ はGit管理外）
"""
import os

import bpy

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), '..', '..', '..'))
PREVIEW = os.path.join(ROOT, 'SourceArt', 'PlayerTransfer', 'Preview')
FRAMES = os.path.join(PREVIEW, 'frames')
FPS = 30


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
    scene.render.resolution_x, scene.render.resolution_y = img.size[0], img.size[1]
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
    scene.render.filepath = os.path.join(PREVIEW, 'PlayerTransfer_%s.mp4' % clip)
    bpy.ops.render.render(animation=True)
    print('[PlayerTransfer] wrote', scene.render.filepath, len(files), 'frames')


for name in sorted(os.listdir(FRAMES)):
    if os.path.isdir(os.path.join(FRAMES, name)):
        encode(name)
