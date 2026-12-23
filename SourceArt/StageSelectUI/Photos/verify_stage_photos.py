"""Stage選択の情報パネル小枠に出すステージ写真（StageConfig.Photo）の表示確認（PIEを使わない、何も保存しない）。

  sh Tools/Verification/run_ue_gui.sh "$PWD/SourceArt/StageSelectUI/Photos/verify_stage_photos.py"

中央カードはジオラマ（MaterialInstanceDynamic）のまま、小枠のImageが選択中ステージの写真で表示されること、
ステージを切り替えると写真も切り替わることを確かめる。読み込んだStageConfigの解放条件は終了時に戻す。
出力: Saved/Verification/StagePhoto/*.png（1920×1080）, results.json"""
import json
import os
import traceback
import unreal

L = unreal.BoarUIAuthoringLibrary
DT = 1.0 / 60.0
WIDGET = '/Game/REBoarGetch/BP/WBP/Lobby/WBP_LobbyStageSelect_CRT'
STAGES = ('/Game/REBoarGetch/DataAssets/StageConfig/DA_Stage01Config', '/Game/REBoarGetch/DataAssets/StageConfig/DA_Stage02StageConfig')
PHOTOS = ('/Game/REBoarGetch/UI/StagePreview/T_StagePhoto_Stage01', '/Game/REBoarGetch/UI/StagePreview/T_StagePhoto_Stage02')
SAVED_DIR = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_saved_dir())
OUT = os.path.join(SAVED_DIR, 'Verification', 'StagePhoto')
BACKGROUND = os.path.join(SAVED_DIR, 'Screenshots', 'Retro', '20261023_183456_plaza_mid_ps1.png')
FULL = unreal.Vector2D(1920, 1080)
R = {'checks': {}, 'snapshots': {}}


def check(name, ok, detail=None):
    R['checks'][name] = {'ok': bool(ok), 'detail': detail}
    unreal.log_warning('[PhotoCheck] %s %s %s' % ('PASS' if ok else 'FAIL', name, detail))


def render(widget, frames, name=None):
    path = os.path.join(OUT, (name or '_tmp') + '.png')
    background = BACKGROUND if os.path.isfile(BACKGROUND) else ''
    if not L.render_widget_to_png(widget, FULL, path, DT, max(1, frames), background, 1.0):
        raise RuntimeError('Widget画像を保存できません: ' + path)


def snapshot(widget, label):
    def brush_of(name):
        w = widget.get_editor_property(name)
        res = w.get_editor_property('brush').get_editor_property('resource_object')
        return {'resource': res.get_path_name() if res else None, 'class': res.get_class().get_name() if res else None,
                'visibility': str(w.get_visibility())}
    R['snapshots'][label] = {'current_card': brush_of('CarouselCurrentImage'), 'photo': brush_of('StageThumbnail')}
    return R['snapshots'][label]


def main():
    os.makedirs(OUT, exist_ok=True)
    unreal.EditorLoadingAndSavingUtils.load_map('/Game/REBoarGetch/Levels/Lobby/L_Lobby_Redesign')
    unreal.SystemLibrary.execute_console_command(None, 'Boar.UI.CRT 1')
    stages = [unreal.load_asset(p) for p in STAGES]
    photos = [unreal.load_asset(p).get_path_name() for p in PHOTOS]
    check('photo_assigned', [s.get_editor_property('photo').get_path_name() for s in stages] == photos)
    original_ids = [s.get_editor_property('unlock_condition').get_editor_property('required_cleared_stage_id') for s in stages]
    try:
        for s in stages:
            c = s.get_editor_property('unlock_condition')
            c.set_editor_property('required_cleared_stage_id', 'None')
            s.set_editor_property('unlock_condition', c)
        cls = unreal.load_class(None, WIDGET + '.' + WIDGET.split('/')[-1] + '_C')
        widget = L.create_verification_widget(cls)
        render(widget, 1)
        L.show_verification_stage_select(widget, stages, stages[0])
        render(widget, 120, 'stage01')
        for i, label in enumerate(('stage01', 'stage02')):
            if i:
                L.call_verification_function(widget, 'NextStage')
                render(widget, 120, label)
            snap = snapshot(widget, label)
            check(label + '_card_is_diorama', snap['current_card']['class'] == 'MaterialInstanceDynamic', snap['current_card'])
            check(label + '_photo_shown', snap['photo']['resource'] == photos[i] and 'COLLAPSED' not in snap['photo']['visibility']
                  and 'HIDDEN' not in snap['photo']['visibility'], snap['photo'])
        L.call_verification_function(widget, 'HideStageSelection')
        render(widget, 2)
        widget.remove_from_parent()
    finally:
        for s, rid in zip(stages, original_ids):
            c = s.get_editor_property('unlock_condition')
            c.set_editor_property('required_cleared_stage_id', rid)
            s.set_editor_property('unlock_condition', c)


try:
    main()
    R['status'] = 'COMPLETE' if all(c['ok'] for c in R['checks'].values()) else 'FAILED'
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
    unreal.log_warning('[PhotoCheck] %s' % R.get('status', 'ERROR'))
    if '-RetroQuit' in unreal.SystemLibrary.get_command_line():
        unreal.SystemLibrary.quit_editor()
