"""CRT UI：檻HPゲージのWBPを、ゲームと同じRender Target寸法（640x100）で状態ごとにPNGへ描きます（PIEを使わない比較用）。

  sh Tools/Verification/run_ue_gui.sh "$PWD/SourceArt/CRTUI/Scripts/render_cage_gauge.py" -WUIGauge=/Game/REBoarGetch/BP/Widget/WBP_CageHealth -WUITag=before
出力: Saved/Verification/CRTUI/c5/flat/<Tag>_<状態>.png（透明背景）
色と閾値はBP_CageのUCageVisualComponentと同じ値（C++の既定値）を使います。
"""
import os
import unreal

L = unreal.BoarUIAuthoringLibrary
args = unreal.SystemLibrary.get_command_line().split()
arg = lambda k, d: next((t.split('=', 1)[1] for t in args if t.startswith('-' + k + '=')), d)
GAUGE = arg('WUIGauge', '/Game/REBoarGetch/BP/Widget/WBP_CageHealth')
TAG = arg('WUITag', 'before')
OUT = os.path.join(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir()), 'Saved/Verification/CRTUI/c5/flat')
os.makedirs(OUT, exist_ok=True)
vis = unreal.get_default_object(unreal.CageVisualComponent)
def color(f):
    if f <= vis.get_editor_property('low_threshold'):
        return vis.get_editor_property('gauge_low_color')
    if f <= vis.get_editor_property('medium_threshold'):
        return vis.get_editor_property('gauge_medium_color')
    return vis.get_editor_property('gauge_high_color')
STATES = [('normal', 1.0, 1.0, 0.0, 0.0), ('damage', 0.72, 0.86, 1.0, 0.0), ('damage_half', 0.72, 0.86, 0.5, 0.0), ('medium', 0.45, 0.52, 0.0, 0.0),
          ('low', 0.18, 0.24, 0.0, 1.0), ('low_dim', 0.18, 0.24, 0.0, 0.0), ('empty', 0.0, 0.05, 0.0, 1.0)]
cls = unreal.load_class(None, GAUGE + '.' + GAUGE.split('/')[-1] + '_C')
for name, f, t, fl, p in STATES:
    w = L.create_verification_widget(cls)
    path = os.path.join(OUT, '%s_%s.png' % (TAG, name))
    L.render_widget_to_png(w, unreal.Vector2D(640, 100), path, 1 / 60, 1, '', 1.0)
    L.set_verification_cage_presentation(w, f, t, color(f), fl, p)
    L.render_widget_to_png(w, unreal.Vector2D(640, 100), path, 1 / 60, 2, '', 1.0)
unreal.SystemLibrary.quit_editor()
