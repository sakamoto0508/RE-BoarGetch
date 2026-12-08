"""compose_preview.js が作った連番PNGを、Blender（FFmpeg内蔵）でMP4にする（確認用）。

    blender -b --factory-startup --python SourceArt/TitleMovie/Scripts/encode_preview.py

出力: SourceArt/TitleMovie/Preview/TitleMovie_full.mp4（イントロ→背景ループ1周）、TitleMovie_loop.mp4（背景ループ2周）。
Preview/ はGit管理外。音は入れない（SEはSequencerのAudio Trackにあり、エディタで再生して確認する）。
"""
import os

import bpy

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), '..', '..', '..'))
PREVIEW = os.path.join(ROOT, 'SourceArt', 'TitleMovie', 'Preview')
FPS = 30
OUTPUTS = {'full': 'TitleMovie_full.mp4', 'loop': 'TitleMovie_loop.mp4'}


def encode(name, out_name):
    src = os.path.join(PREVIEW, 'composite', name)
    files = sorted(f for f in os.listdir(src) if f.endswith('.png'))
    scene = bpy.context.scene
    if scene.sequence_editor:
        scene.sequence_editor_clear()
    se = scene.sequence_editor_create()
    strips = se.strips if hasattr(se, 'strips') else se.sequences
    strip = strips.new_image(name=name, filepath=os.path.join(src, files[0]), channel=1, frame_start=1)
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
    scene.render.filepath = os.path.join(PREVIEW, out_name)
    bpy.ops.render.render(animation=True)
    print('[TitleMovie] wrote', scene.render.filepath, len(files), 'frames')


for key, out in OUTPUTS.items():
    encode(key, out)
