"""CRT UI：Pause・Result・GameOverなどの画面Widgetを、ゲーム画面の背景に重ねてPNGへ描く検証スクリプト（PIEを使わない比較用）。

  sh Tools/Verification/run_ue_gui.sh "$PWD/SourceArt/CRTUI/Scripts/render_screens.py" -CRTRenderJob=<job.json>

job.json:
  {"out_dir": "...", "background": "<PNG>", "tune_overlay": false,
   "shots": [{"name": "...", "widget": "/Game/BP/Widget/WBP_PauseMenu", "kind": "pause|result|gameover|hud",
              "level": 0|1|2, "size": [1920,1080], "scale": 1.0,
              "select": 1,            # 選択中の項目（CRT選択部品があるWidgetのみ。Pause=0..3、GameOver=0..1）
              "times": [0.05, 0.2, 1.5]}]}   # 表示開始からの経過秒ごとに1枚ずつ撮影（既定 [1.5]）
  result の追加項目: "new": 2（NEW個体数）, "coins": 1, "housed": 3, "target": 3, "time": 83.27
出力: <out_dir>/<name>_t<ミリ秒>.png
"""
import json
import os
import sys
import unreal

L = unreal.BoarUIAuthoringLibrary
DT = 1.0 / 60.0
HERE = os.path.dirname(os.path.abspath(__file__))


def job_path():
    for token in unreal.SystemLibrary.get_command_line().split():
        if token.startswith('-CRTRenderJob='):
            return token.split('=', 1)[1].strip('"')
    return None


def stage01_boars(count):
    cfg = unreal.load_asset('/Game/DataAssets/StageConfig/DA_Stage01Config')
    ids = [d.get_editor_property('boar_unique_id') for d in cfg.get_editor_property('boar_spawn_definitions')]
    return cfg.get_editor_property('stage_id'), ids[:count]


def setup(widget, shot):
    kind = shot.get('kind', 'screen')
    if kind == 'hud':
        net = unreal.load_class(None, '/Game/BP/Gadget/BP_NetGadget.BP_NetGadget_C')
        widget.update_health(5.0, 5.0)
        widget.update_capture_count(0, 3)
        widget.update_gadget_slots([net, None, None, None], 0)
    elif kind == 'result':
        stage_id, boars = stage01_boars(int(shot.get('new', 2)))
        L.initialize_verification_result(widget, stage_id, boars, int(shot.get('coins', 1)), int(shot.get('housed', 3)),
                                         int(shot.get('target', 3)), float(shot.get('time', 83.27)))
    if 'select' in shot and hasattr(L, 'set_verification_selection'):
        L.set_verification_selection(widget, int(shot['select']))


def render(shot, out_dir, background):
    unreal.SystemLibrary.execute_console_command(None, 'Boar.UI.CRT %d' % shot.get('level', 1))
    cls = unreal.load_class(None, shot['widget'] + '.' + shot['widget'].split('/')[-1] + '_C')
    widget = L.create_verification_widget(cls)
    size = unreal.Vector2D(*shot.get('size', [1920, 1080]))
    scale = float(shot.get('scale', 1.0))
    tmp = os.path.join(out_dir, '_warmup.png')
    # 1回目の描画でNativeConstructが走る。表示開始の演出はここを0秒として進む。
    L.render_widget_to_png(widget, size, tmp, DT, 1, background, scale)
    setup(widget, shot)
    elapsed = DT
    for t in sorted(shot.get('times', [1.5])):
        frames = max(1, int(round((t - elapsed) / DT)))
        path = os.path.join(out_dir, '%s_t%04d.png' % (shot['name'], int(round(t * 1000))))
        ok = L.render_widget_to_png(widget, size, path, DT, frames, background, scale)
        elapsed += frames * DT
        unreal.log_warning('[CRTRender] %s -> %s (%s)' % (shot['name'], path, ok))
    widget.remove_from_parent()
    if os.path.exists(tmp):
        os.remove(tmp)


def main():
    with open(job_path(), encoding='utf-8') as f:
        job = json.load(f)
    out_dir = job['out_dir']
    os.makedirs(out_dir, exist_ok=True)
    if job.get('tune_overlay'):
        sys.path.insert(0, HERE)
        import tune_overlay
        tune_overlay.apply(save=False)
    for shot in job['shots']:
        try:
            render(shot, out_dir, shot.get('background', job.get('background', '')))
        except Exception as e:  # 1枚の失敗で残りの撮影を止めない
            unreal.log_error('[CRTRender] %s failed: %s' % (shot.get('name'), e))
    unreal.SystemLibrary.execute_console_command(None, 'Boar.UI.CRT -1')
    unreal.log_warning('[CRTRender] COMPLETE')


try:
    main()
finally:
    if '-RetroQuit' in unreal.SystemLibrary.get_command_line():
        unreal.SystemLibrary.quit_editor()
