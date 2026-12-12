"""Stage選択の静止画（StageConfig.Thumbnail）の表示確認（PIEを使わない、何も保存しない）。

  sh Tools/Verification/run_ue_gui.sh "$PWD/SourceArt/StageSelectUI/Thumbnails/verify_stage_thumbnails.py"

1. 通常: 中央・隣のカードがジオラマ（MaterialInstanceDynamic）で描かれ、Mission Dataの小枠のImageが畳まれていること。
2. フォールバック: 読み込んだStageConfigのPreviewActorClassをメモリ上だけ外し、カードが対応する静止画になること。
   ステージを切り替えても静止画が一致すること（Stage番号はText_StageNumberが変数でないため画像で確認する）。終了時にPreviewActorClassと解放条件を戻す。
出力: Saved/Verification/StageThumbnail/verify/*.png（1920×1080 と比較用 960×540）, results.json"""
import json
import os
import traceback
import unreal

L = unreal.BoarUIAuthoringLibrary
DT = 1.0 / 60.0
WIDGET = '/Game/BP/Widget/WBP_LobbyStageSelect_CRT'
STAGES = ('/Game/DataAssets/StageConfig/DA_Stage01Config', '/Game/DataAssets/StageConfig/DA_Stage02StageConfig')
THUMBS = ('/Game/UI/StagePreview/T_StageThumbnail_Stage01', '/Game/UI/StagePreview/T_StageThumbnail_Stage02')
SAVED_DIR = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_saved_dir())
OUT = os.path.join(SAVED_DIR, 'Verification', 'StageThumbnail', 'verify')
BACKGROUND = os.path.join(SAVED_DIR, 'Screenshots', 'Retro', '20261023_183456_plaza_mid_ps1.png')
FULL = unreal.Vector2D(1920, 1080)
HALF = unreal.Vector2D(960, 540)
R = {'checks': {}, 'cards': {}}


def check(name, ok, detail=None):
    R['checks'][name] = {'ok': bool(ok), 'detail': detail}
    unreal.log_warning('[ThumbCheck] %s %s %s' % ('PASS' if ok else 'FAIL', name, detail))


def render(widget, frames, name=None, half=False):
    path = os.path.join(OUT, (name or '_tmp') + '.png')
    size, scale = (HALF, 0.5) if half else (FULL, 1.0)
    background = BACKGROUND if os.path.isfile(BACKGROUND) else ''
    if not L.render_widget_to_png(widget, size, path, DT, max(1, frames), background, scale):
        raise RuntimeError('Widget画像を保存できません: ' + path)


def card(widget, slot):
    """カルーセルのカード画像のBrush（何で描いているか・大きさ）と表示状態。"""
    bp_widget = widget.get_editor_property('Carousel%sImage' % slot)
    brush = bp_widget.get_editor_property('brush')
    res = brush.get_editor_property('resource_object')
    size = brush.get_editor_property('image_size')
    return {'resource': res.get_path_name() if res else None, 'class': res.get_class().get_name() if res else None,
            'image_size': [size.get_editor_property('x'), size.get_editor_property('y')], 'visibility': str(bp_widget.get_visibility())}


def info_thumb(widget):
    w = widget.get_editor_property('StageThumbnail')
    res = w.get_editor_property('brush').get_editor_property('resource_object')
    return {'resource': res.get_path_name() if res else None, 'visibility': str(w.get_visibility())}


def snapshot(widget, label):
    R['cards'][label] = {s: card(widget, s) for s in ('Previous', 'Current', 'Next')}
    R['cards'][label]['info_thumbnail'] = info_thumb(widget)
    return R['cards'][label]


def main():
    os.makedirs(OUT, exist_ok=True)
    unreal.EditorLoadingAndSavingUtils.load_map('/Game/Level/L_Lobby_Redesign')
    unreal.SystemLibrary.execute_console_command(None, 'Boar.UI.CRT 1')
    stages = [unreal.load_asset(p) for p in STAGES]
    thumbs = [unreal.load_asset(p) for p in THUMBS]
    thumb_paths = [t.get_path_name() for t in thumbs]
    check('thumbnail_assigned', [s.get_editor_property('thumbnail') for s in stages] == thumbs,
          [str(s.get_editor_property('thumbnail')) for s in stages])
    original_ids = [s.get_editor_property('unlock_condition').get_editor_property('required_cleared_stage_id') for s in stages]
    original_classes = [s.get_editor_property('preview_actor_class') for s in stages]
    try:
        for s in stages:
            c = s.get_editor_property('unlock_condition')
            c.set_editor_property('required_cleared_stage_id', 'None')
            s.set_editor_property('unlock_condition', c)
        cls = unreal.load_class(None, WIDGET + '.' + WIDGET.split('/')[-1] + '_C')
        widget = L.create_verification_widget(cls)
        render(widget, 1)

        # 1. 通常: ジオラマ優先。比較用の半分サイズは capture_stage_thumbnails.py の Stage01_a000_ui.png と同じ時刻。
        L.show_verification_stage_select(widget, stages, stages[0])
        render(widget, 120)
        render(widget, 1, 'normal_stage01_half', half=True)
        render(widget, 1, 'normal_stage01')
        snap = snapshot(widget, 'normal_stage01')
        check('normal_current_is_diorama', snap['Current']['class'] == 'MaterialInstanceDynamic', snap['Current'])
        check('normal_next_is_diorama', snap['Next']['class'] == 'MaterialInstanceDynamic', snap['Next'])
        check('normal_info_panel_has_no_thumbnail', snap['info_thumbnail']['resource'] not in thumb_paths and 'COLLAPSED' in snap['info_thumbnail']['visibility'], snap['info_thumbnail'])
        L.call_verification_function(widget, 'NextStage')
        render(widget, 120, 'normal_stage02')
        snap = snapshot(widget, 'normal_stage02')
        check('normal_stage02_current_is_diorama', snap['Current']['class'] == 'MaterialInstanceDynamic', snap['Current'])
        L.call_verification_function(widget, 'HideStageSelection')
        render(widget, 2)

        # 2. フォールバック: ジオラマを表示できない（PreviewActorClassが無い）ときは静止画。
        for s in stages:
            s.set_editor_property('preview_actor_class', None)
        L.show_verification_stage_select(widget, stages, stages[0])
        render(widget, 120)
        render(widget, 1, 'fallback_stage01_half', half=True)
        render(widget, 1, 'fallback_stage01')
        snap = snapshot(widget, 'fallback_stage01')
        check('fallback_s1_current_is_thumbnail', snap['Current']['resource'] == thumb_paths[0], snap['Current'])
        check('fallback_s1_next_is_stage02_thumbnail', snap['Next']['resource'] == thumb_paths[1], snap['Next'])
        check('fallback_s1_info_panel_has_no_thumbnail', snap['info_thumbnail']['resource'] not in thumb_paths and 'COLLAPSED' in snap['info_thumbnail']['visibility'], snap['info_thumbnail'])
        check('fallback_spawns_no_preview', len(unreal.GameplayStatics.get_all_actors_of_class(
            unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world(), unreal.BoarStagePreviewActor)) == 0)

        L.call_verification_function(widget, 'NextStage')
        render(widget, 60, 'fallback_stage02')
        snap = snapshot(widget, 'fallback_stage02')
        check('fallback_s2_current_is_thumbnail', snap['Current']['resource'] == thumb_paths[1], snap['Current'])
        check('fallback_s2_previous_is_stage01_thumbnail', snap['Previous']['resource'] == thumb_paths[0], snap['Previous'])

        L.call_verification_function(widget, 'PreviousStage')
        render(widget, 60, 'fallback_back_to_stage01')
        snap = snapshot(widget, 'fallback_back_to_stage01')
        check('fallback_back_current_is_stage01', snap['Current']['resource'] == thumb_paths[0], snap['Current'])
        L.call_verification_function(widget, 'HideStageSelection')
        render(widget, 2)
        widget.remove_from_parent()
    finally:
        for s, rid, pc in zip(stages, original_ids, original_classes):
            c = s.get_editor_property('unlock_condition')
            c.set_editor_property('required_cleared_stage_id', rid)
            s.set_editor_property('unlock_condition', c)
            s.set_editor_property('preview_actor_class', pc)
        R['restored'] = {s.get_name(): {'preview_actor_class': str(s.get_editor_property('preview_actor_class')),
                                        'required_cleared_stage_id': str(s.get_editor_property('unlock_condition')
                                                                         .get_editor_property('required_cleared_stage_id'))}
                         for s in stages}


try:
    main()
    R['status'] = 'COMPLETE'
except Exception:
    R['error'] = traceback.format_exc()
    unreal.log_error(R['error'])
finally:
    unreal.SystemLibrary.execute_console_command(None, 'Boar.UI.CRT -1')
    tmp = os.path.join(OUT, '_tmp.png')
    if os.path.exists(tmp):
        os.remove(tmp)
    with open(os.path.join(OUT, 'results.json'), 'w', encoding='utf-8') as f:
        json.dump(R, f, indent=1, ensure_ascii=False)
    unreal.log_warning('[ThumbCheck] %s' % R.get('status', 'ERROR'))
    if '-RetroQuit' in unreal.SystemLibrary.get_command_line():
        unreal.SystemLibrary.quit_editor()
