"""CRT UI：Pause・Result・GameOverなどの画面Widgetを、ゲーム画面の背景に重ねてPNGへ描く検証スクリプト（PIEを使わない比較用）。

  sh Tools/Verification/run_ue_gui.sh "$PWD/SourceArt/CRTUI/Scripts/render_screens.py" -CRTRenderJob=<job.json>

job.json:
  {"out_dir": "...", "background": "<PNG>", "tune_overlay": false, "map": "/Game/REBoarGetch/Levels/Lobby/L_Lobby_Redesign"（任意）,
   "shots": [{"name": "...", "widget": "/Game/REBoarGetch/BP/Widget/WBP_PauseMenu", "kind": "pause|result|gameover|hud",
              "level": 0|1|2, "size": [1920,1080], "scale": 1.0,
              "select": 1,            # 選択中の項目（CRT選択部品があるWidgetのみ。Pause=0..3、GameOver=0..1）
              "times": [0.05, 0.2, 1.5]}]}   # 表示開始からの経過秒ごとに1枚ずつ撮影（既定 [1.5]）
  fill（任意）: {"texts": {"Heading": "..."}, "percents": {"BGMFill": 0.8}, "lists": [{"panel": "SlotsList", "entry": "/Game/REBoarGetch/BP/Widget/WBP_LoadoutEntry", "labels": [...], "selected": 0, "available": [true, false]}]}
  actions には "feedback:Select" のようにタグを書くと PlayCRTFeedback を再生します。
  stageselect の追加項目: "stage": 0（最初に選ぶステージ）, "actions": [[0.6, "NextStage"], ...]（指定秒にUFUNCTIONを呼ぶ）,
    "unlock_all": true（読み込んだStageConfigの解放条件をメモリ上だけ外す。保存しない）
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
    cfg = unreal.load_asset('/Game/REBoarGetch/DataAssets/StageConfig/DA_Stage01Config')
    ids = [d.get_editor_property('boar_unique_id') for d in cfg.get_editor_property('boar_spawn_definitions')]
    return cfg.get_editor_property('stage_id'), ids[:count]


def setup(widget, shot):
    kind = shot.get('kind', 'screen')
    if kind == 'hud':
        net = unreal.load_class(None, '/Game/REBoarGetch/BP/Gadget/BP_NetGadget.BP_NetGadget_C')
        widget.update_health(5.0, 5.0)
        widget.update_capture_count(0, 3)
        widget.update_gadget_slots([net, None, None, None], 0)
    elif kind == 'stageselect':
        stages = [unreal.load_asset(p) for p in ('/Game/REBoarGetch/DataAssets/StageConfig/DA_Stage01Config', '/Game/REBoarGetch/DataAssets/StageConfig/DA_Stage02StageConfig')]
        if shot.get('unlock_all'):
            # 進行データの無いEditor Worldでは解放条件付きのStageがLOCKED表示になる。読み込んだAssetだけを書き換え、保存はしない。
            for stage in stages:
                cond = stage.get_editor_property('unlock_condition')
                cond.set_editor_property('required_cleared_stage_id', 'None')
                stage.set_editor_property('unlock_condition', cond)
        L.show_verification_stage_select(widget, stages, stages[int(shot.get('stage', 0))])
    elif kind == 'result':
        stage_id, boars = stage01_boars(int(shot.get('new', 2)))
        L.initialize_verification_result(widget, stage_id, boars, int(shot.get('coins', 1)), int(shot.get('housed', 3)),
                                         int(shot.get('target', 3)), float(shot.get('time', 83.27)))
    # fill: 進行データが無いEditor Worldで見た目を比べるための仮の表示（texts: {名前: 文字}, lists: [{panel, entry, labels, selected, available}]）。
    fill = shot.get('fill', {})
    for name, value in fill.get('texts', {}).items():
        L.set_verification_text(widget, name, unreal.Text(value))
    # percents: {Progress Bar・Slider名: 0～1}（設定画面の量のバー・つまみなど、進行データが無いと既定値のままの表示）。
    for name, value in fill.get('percents', {}).items():
        L.set_verification_percent(widget, name, float(value))
    for lst in fill.get('lists', []):
        entry = unreal.load_class(None, lst['entry'] + '.' + lst['entry'].split('/')[-1] + '_C')
        L.add_verification_entries(widget, lst['panel'], entry, [unreal.Text(t) for t in lst['labels']],
                                   int(lst.get('selected', -1)), [bool(v) for v in lst.get('available', [])])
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
    # 撮影（times）と操作（actions: [秒, UFUNCTION名]、例 [0.5, 'NextStage']）を時刻順に進める。
    timeline = [(t, 'shot', None) for t in shot.get('times', [1.5])] + [(a[0], 'call', a[1]) for a in shot.get('actions', [])]
    for t, kind, arg in sorted(timeline, key=lambda e: (e[0], e[1] == 'shot')):
        frames = max(1, int(round((t - elapsed) / DT)))
        path = os.path.join(out_dir, '%s_t%04d.png' % (shot['name'], int(round(t * 1000)))) if kind == 'shot' else tmp
        ok = L.render_widget_to_png(widget, size, path, DT, frames, background, scale)
        elapsed += frames * DT
        if kind == 'call' and arg.startswith('feedback:'):
            unreal.log_warning('[CRTRender] %s feedback %s (%s)' % (shot['name'], arg, L.play_verification_feedback(widget, arg.split(':', 1)[1])))
        elif kind == 'call':
            unreal.log_warning('[CRTRender] %s call %s at %.2f (%s)' % (shot['name'], arg, t, L.call_verification_function(widget, arg)))
        else:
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
    if job.get('map'):
        # ジオラマの撮影には照明のあるLevelが要る（ゲームではLobbyの照明で撮影される）。
        unreal.EditorLoadingAndSavingUtils.load_map(job['map'])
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
