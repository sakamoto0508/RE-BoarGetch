"""verify_title_flow.sh が撮った連番PNGを、Blender（FFmpeg内蔵）でMP4にする（確認用、音なし）。

    "C:/Program Files/Blender Foundation/Blender 5.2/blender.exe" -b --factory-startup --python "$PWD/SourceArt/TitleScreen/Scripts/encode_frames.py" -- <scenario> [fps]

入力: Saved/TitleScreen/frames/<scenario>/f*.png、出力: Saved/TitleScreen/title_<scenario>.mp4（どちらもGit管理外）。
連番は固定タイムステップ 1/30秒の2 Tickに1枚なので、既定の15fpsで実時間になる。
"""
import os
import sys

import bpy

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), '..', '..', '..'))
SHOT_FPS = 15


def main():
    args = sys.argv[sys.argv.index('--') + 1:] if '--' in sys.argv else []
    scenario = args[0] if args else 'normal'
    fps = int(args[1]) if len(args) > 1 else SHOT_FPS
    src = os.path.join(ROOT, 'Saved', 'TitleScreen', 'frames', scenario)
    out = os.path.join(ROOT, 'Saved', 'TitleScreen', 'title_%s.mp4' % scenario)
    files = sorted(f for f in os.listdir(src) if f.endswith('.png'))
    scene = bpy.context.scene
    se = scene.sequence_editor_create()
    strips = se.strips if hasattr(se, 'strips') else se.sequences
    strip = strips.new_image(name=scenario, filepath=os.path.join(src, files[0]), channel=1, frame_start=1)
    for f in files[1:]:
        strip.elements.append(f)
    img = bpy.data.images.load(os.path.join(src, files[0]))
    scene.render.resolution_x, scene.render.resolution_y = img.size[0], img.size[1]
    scene.render.resolution_percentage = 100
    scene.render.fps = fps
    scene.frame_start, scene.frame_end = 1, len(files)
    settings = scene.render.image_settings
    if hasattr(settings, 'media_type'):
        settings.media_type = 'VIDEO'
    settings.file_format = 'FFMPEG'
    scene.render.ffmpeg.format = 'MPEG4'
    scene.render.ffmpeg.codec = 'H264'
    scene.render.ffmpeg.constant_rate_factor = 'HIGH'
    scene.render.filepath = out
    bpy.ops.render.render(animation=True)
    print('[TitleEncode] %s frames=%d fps=%d -> %s' % (scenario, len(files), fps, out))


main()
