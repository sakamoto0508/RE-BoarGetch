"""Stage選択ジオラマの検証（PIEを使わない）。回転・切り替えの連番PNGを描き、開閉・連打・切り替え中の終了で
プレビューActorが残らないこと、回っているのが表示中のステージだけであることを数えてJSONへ書く。

  sh Tools/Verification/run_ue_gui.sh "$PWD/SourceArt/CRTUI/Scripts/render_stage_diorama.py" -DioramaOut=C:/.../out

出力: <out>/full/*.png（1920×1080）, <out>/rot1|rot2|switch|rapid/####.png（960×540）, <out>/results.json
Editor WorldにWBP_LobbyStageSelect_CRTを作り、ゲームと同じ刻み（1/60秒）でWidgetとプレビューActorを進める。
読み込んだStageConfigの解放条件は撮影後に戻す（保存しない）。背景は -DioramaBackground で指定できる。"""
import json
import os
import re
import time
import traceback
import unreal

L = unreal.BoarUIAuthoringLibrary
DT = 1.0 / 60.0
WIDGET = '/Game/REBoarGetch/BP/Widget/WBP_LobbyStageSelect_CRT'
STAGES = ('/Game/REBoarGetch/DataAssets/StageConfig/DA_Stage01Config', '/Game/REBoarGetch/DataAssets/StageConfig/DA_Stage02StageConfig')
SAVED_DIR = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_saved_dir())
FULL = unreal.Vector2D(1920, 1080)
HALF = unreal.Vector2D(960, 540)
R = {'checks': {}, 'counts': {}, 'timing': {}}


def arg(name, default):
    pattern = r'(?:^|\s)-' + re.escape(name) + r'=(?:"([^"]*)"|(\S+))'
    match = re.search(pattern, unreal.SystemLibrary.get_command_line())
    if not match:
        return default
    return match.group(1) if match.group(1) is not None else match.group(2)


OUT = arg('DioramaOut', os.path.join(SAVED_DIR, 'Verification', 'StageDiorama', 'after'))
BACKGROUND = arg('DioramaBackground', os.path.join(SAVED_DIR, 'Screenshots', 'Retro', '20261023_183456_plaza_mid_ps1.png'))


def check(name, ok, detail=None):
    R['checks'][name] = {'ok': bool(ok), 'detail': detail}
    unreal.log_warning('[DioramaCheck] %s %s %s' % ('PASS' if ok else 'FAIL', name, detail))


class Runner:
    def __init__(self, widget):
        self.widget = widget
        self.tmp = os.path.join(OUT, '_tmp.png')

    def run(self, frames, path=None, half=False):
        """framesフレーム進め、最後の1枚をpathへ保存する（pathが無ければ捨てる）。"""
        size, scale = (HALF, 0.5) if half else (FULL, 1.0)
        target = path or self.tmp
        os.makedirs(os.path.dirname(target), exist_ok=True)
        background = BACKGROUND if os.path.isfile(BACKGROUND) else ''
        if not L.render_widget_to_png(self.widget, size, target, DT, max(1, frames), background, scale):
            raise RuntimeError('Widget画像を保存できません: ' + target)

    def seq(self, folder, count, step_frames, half=True, start=0):
        for i in range(count):
            self.run(step_frames, os.path.join(OUT, folder, '%04d.png' % (start + i)), half)

    def call(self, fn):
        ok = L.call_verification_function(self.widget, fn)
        unreal.log_warning('[DioramaCheck] call %s (%s)' % (fn, ok))
        return ok


def previews():
    world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    return list(unreal.GameplayStatics.get_all_actors_of_class(world, unreal.BoarStagePreviewActor))


def ticking():
    """Tickしている（＝回転中か撮り直し中の）プレビューActorのクラス名。"""
    return sorted(a.get_class().get_name() for a in previews() if a.is_actor_tick_enabled())


def main():
    os.makedirs(OUT, exist_ok=True)
    unreal.EditorLoadingAndSavingUtils.load_map('/Game/REBoarGetch/Levels/Lobby/L_Lobby_Redesign')
    unreal.SystemLibrary.execute_console_command(None, 'Boar.UI.CRT 1')
    stages = [unreal.load_asset(p) for p in STAGES]
    if any(stage is None for stage in stages):
        raise RuntimeError('検証対象のStageConfigを読み込めません: ' + ', '.join(STAGES))
    if not os.path.isfile(BACKGROUND):
        unreal.log_warning('[DioramaCheck] 背景画像が見つからないため背景なしで撮影します: ' + BACKGROUND)

    original_required_ids = [stage.get_editor_property('unlock_condition').get_editor_property('required_cleared_stage_id')
                             for stage in stages]
    original_preview_class = stages[0].get_editor_property('preview_actor_class')
    try:
        for stage in stages:
            condition = stage.get_editor_property('unlock_condition')
            condition.set_editor_property('required_cleared_stage_id', 'None')
            stage.set_editor_property('unlock_condition', condition)
        run_checks(stages)
    finally:
        for stage, required_id in zip(stages, original_required_ids):
            condition = stage.get_editor_property('unlock_condition')
            condition.set_editor_property('required_cleared_stage_id', required_id)
            stage.set_editor_property('unlock_condition', condition)
        stages[0].set_editor_property('preview_actor_class', original_preview_class)


def run_checks(stages):
    cls = unreal.load_class(None, WIDGET + '.' + WIDGET.split('/')[-1] + '_C')
    w = Runner(L.create_verification_widget(cls))
    w.run(1)
    L.show_verification_stage_select(w.widget, stages, stages[0])
    w.run(1)
    R['counts']['open'] = len(previews())
    check('open_spawns_current_and_next_only', len(previews()) == 2, [a.get_class().get_name() for a in previews()])

    # 生成直後の撮り直し（1.5秒）が終わった後は、表示中のStage 1だけがTickする。
    w.run(120, os.path.join(OUT, 'full', 's1_t2000.png'))
    check('only_shown_stage_ticks_s1', ticking() == ['BP_Stage01_Diorama_C'], ticking())

    t0 = time.monotonic()
    w.seq('rot1', 144, 15)            # 0.25秒ごとに36秒＝1周（10°/秒）
    R['timing']['rot1_seconds'] = time.monotonic() - t0
    w.run(1, os.path.join(OUT, 'full', 's1_rot_end.png'))

    # 切り替え: 1/60秒ごとに0.5秒。入れ替えでActorを作らない（隣のジオラマは生成済み）。
    before = len(previews())
    w.call('NextStage')
    w.seq('switch', 30, 1)
    check('switch_spawns_nothing', len(previews()) == before, len(previews()))
    check('switch_rotates_new_stage_only', ticking() == ['BP_Stage02_Diorama_C'], ticking())
    w.run(60, os.path.join(OUT, 'full', 's2_t2000.png'))
    w.seq('rot2', 144, 15)
    w.run(1, os.path.join(OUT, 'full', 's2_rot_end.png'))

    # 連打: 前→次→前を2フレームおきに。最終的にStage 1が回り、途中の表示が破綻しないこと。
    w.call('PreviousStage')
    w.seq('rapid', 3, 1)
    w.call('NextStage')
    w.seq('rapid', 3, 1, start=3)
    w.call('PreviousStage')
    w.seq('rapid', 40, 1, start=6)
    check('rapid_ends_on_stage1', ticking() == ['BP_Stage01_Diorama_C'], ticking())
    w.run(1, os.path.join(OUT, 'full', 'rapid_end.png'))

    # 切り替え中に閉じる → Actorが全て破棄され、再表示は通常の見え方から始まる。
    w.call('NextStage')
    w.run(4)
    w.call('HideStageSelection')
    w.run(5)
    R['counts']['closed_mid_switch'] = len(previews())
    check('close_mid_switch_destroys_previews', len(previews()) == 0, len(previews()))
    L.show_verification_stage_select(w.widget, stages, stages[0])
    w.run(120, os.path.join(OUT, 'full', 'reopen_after_mid_switch.png'))
    check('reopen_spawns_two', len(previews()) == 2, len(previews()))
    check('reopen_rotates_stage1', ticking() == ['BP_Stage01_Diorama_C'], ticking())

    # 開閉の繰り返しでActorが増えない。
    counts = []
    for _ in range(10):
        w.call('HideStageSelection')
        w.run(2)
        counts.append(len(previews()))
        L.show_verification_stage_select(w.widget, stages, stages[1])
        w.run(2)
        counts.append(len(previews()))
    R['counts']['open_close_cycle'] = counts
    check('open_close_cycle_stable', counts == [0, 2] * 10, counts)
    unreal.SystemLibrary.collect_garbage()

    # PreviewActorClassが無いステージは、従来どおりThumbnail（無ければ「素材未登録」表示）へ戻る。
    w.call('HideStageSelection')
    stages[0].set_editor_property('preview_actor_class', None)
    L.show_verification_stage_select(w.widget, stages, stages[0])
    w.run(30, os.path.join(OUT, 'full', 'fallback_no_preview.png'))
    R['counts']['fallback'] = len(previews())
    check('fallback_spawns_only_next', [a.get_class().get_name() for a in previews()] == ['BP_Stage02_Diorama_C'],
          [a.get_class().get_name() for a in previews()])
    w.call('HideStageSelection')
    w.run(2)
    check('final_close_destroys_previews', len(previews()) == 0, len(previews()))
    w.widget.remove_from_parent()
    if os.path.exists(w.tmp):
        os.remove(w.tmp)


try:
    main()
    R['status'] = 'COMPLETE'
except Exception:
    R['error'] = traceback.format_exc()
    unreal.log_error(R['error'])
finally:
    unreal.SystemLibrary.execute_console_command(None, 'Boar.UI.CRT -1')
    with open(os.path.join(OUT, 'results.json'), 'w', encoding='utf-8') as f:
        json.dump(R, f, indent=1, ensure_ascii=False)
    unreal.log_warning('[DioramaCheck] %s' % R.get('status', 'ERROR'))
    if '-RetroQuit' in unreal.SystemLibrary.get_command_line():
        unreal.SystemLibrary.quit_editor()
