"""Stage選択の静止画（StageConfig.Thumbnail）の撮影候補を、ゲームと同じジオラマ撮影結果から書き出す（PIEを使わない）。

  sh Tools/Verification/run_ue_gui.sh "$PWD/SourceArt/StageSelectUI/Thumbnails/capture_stage_thumbnails.py"

Editor WorldにWBP_LobbyStageSelect_CRTを作り、ゲームと同じ刻み（1/60秒）で進めて、表示中ジオラマの
Render Target（ABoarStagePreviewActorが作る1024×768、SceneColorHDR）を回転30°ごとに読み出す。
UIの枠・文字・CRTは含まれない。出力は Saved/Verification/StageThumbnail/：
  Stage0N_aNNN.bin（float32 RGBA、Render Targetそのまま）, Stage0N_aNNN_ui.png（同時刻の画面全体, 960×540）,
  material.json（M_UI_Dioramaの式）, capture.json。PNGへの変換と選定は make_thumbnails.js が行う。
読み込んだStageConfigの解放条件は撮影後に戻す（保存しない）。"""
import array
import json
import os
import traceback
import unreal

L = unreal.BoarUIAuthoringLibrary
DT = 1.0 / 60.0
WIDGET = '/Game/REBoarGetch/BP/Widget/WBP_LobbyStageSelect_CRT'
STAGES = ('/Game/REBoarGetch/DataAssets/StageConfig/DA_Stage01Config', '/Game/REBoarGetch/DataAssets/StageConfig/DA_Stage02StageConfig')
SAVED_DIR = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_saved_dir())
OUT = os.path.join(SAVED_DIR, 'Verification', 'StageThumbnail')
BACKGROUND = os.path.join(SAVED_DIR, 'Screenshots', 'Retro', '20261023_183456_plaza_mid_ps1.png')
HALF = unreal.Vector2D(960, 540)
STEP_DEGREES = 30
R = {'shots': []}


def dump_material():
    """M_UI_Diorama（ジオラマをUIへ描くMaterial）の式を記録する。静止画の色・透過をこれに合わせる。"""
    ml = unreal.MaterialEditingLibrary
    m = unreal.load_asset('/Game/REBoarGetch/UI/StagePreview/M_UI_Diorama')
    info = {'domain': str(m.get_editor_property('material_domain')), 'blend': str(m.get_editor_property('blend_mode')), 'inputs': {}}
    seen = {}

    def walk(n):
        if not n or n.get_name() in seen:
            return
        d = {'class': n.get_class().get_name()}
        for p in ('code', 'parameter_name', 'default_value', 'constant', 'r', 'const_a', 'const_b', 'sampler_type'):
            try:
                d[p] = str(n.get_editor_property(p))
            except Exception:
                pass
        d['inputs'] = [i.get_name() if i else None for i in ml.get_inputs_for_material_expression(m, n)]
        try:
            d['input_names'] = [str(x) for x in ml.get_material_expression_input_names(n)]
        except Exception:
            pass
        seen[n.get_name()] = d
        for i in ml.get_inputs_for_material_expression(m, n):
            walk(i)

    for prop in ('MP_EMISSIVE_COLOR', 'MP_OPACITY', 'MP_OPACITY_MASK', 'MP_BASE_COLOR'):
        node = ml.get_material_property_input_node(m, getattr(unreal.MaterialProperty, prop))
        info['inputs'][prop] = node.get_name() if node else None
        walk(node)
    info['nodes'] = seen
    with open(os.path.join(OUT, 'material.json'), 'w', encoding='utf-8') as f:
        json.dump(info, f, indent=1, ensure_ascii=False)


def previews():
    world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    return list(unreal.GameplayStatics.get_all_actors_of_class(world, unreal.BoarStagePreviewActor))


def stage_preview(key):
    """指定ステージのジオラマ（BP_<key>_Diorama）。表示中で回転していることも確かめる。"""
    found = [a for a in previews() if a.get_class().get_name() == 'BP_%s_Diorama_C' % key]
    if len(found) != 1 or not found[0].is_actor_tick_enabled():
        raise RuntimeError('%s のジオラマが回転していません: %s' % (key, [(a.get_class().get_name(), a.is_actor_tick_enabled()) for a in previews()]))
    return found[0]


def advance(widget, frames, path=None):
    target = path or os.path.join(OUT, '_tmp.png')
    background = BACKGROUND if os.path.isfile(BACKGROUND) else ''
    if not L.render_widget_to_png(widget, HALF, target, DT, max(1, frames), background, 0.5):
        raise RuntimeError('Widget画像を保存できません: ' + target)


def grab(widget, key, angle):
    """表示中ジオラマのRender Targetをそのまま保存する。angleは撮影開始からの回転量（degree）。"""
    actor = stage_preview(key)
    capture = actor.get_components_by_class(unreal.SceneCaptureComponent2D)[0]
    rt = capture.get_editor_property('texture_target')
    world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    px = unreal.RenderingLibrary.read_render_target_raw(world, rt, False)
    w, h = rt.get_editor_property('size_x'), rt.get_editor_property('size_y')
    if len(px) != w * h:
        raise RuntimeError('Render Targetの画素数が合いません: %d != %d×%d' % (len(px), w, h))
    data = array.array('f', [v for c in px for v in (c.r, c.g, c.b, c.a)])
    name = '%s_a%03d' % (key, angle)
    with open(os.path.join(OUT, name + '.bin'), 'wb') as f:
        data.tofile(f)
    advance(widget, 1, os.path.join(OUT, name + '_ui.png'))
    R['shots'].append({'stage': key, 'angle': angle, 'name': name, 'size': [w, h], 'actor': actor.get_class().get_name(),
                    'turntable_speed': actor.get_editor_property('turntable_speed')})
    unreal.log_warning('[StageThumbnail] %s' % name)


def sweep(widget, key):
    """現在の向きから30°ごとに12枚（1周）撮る。回転の速さ（degree/秒）はジオラマ自身の設定から読む。"""
    speed = stage_preview(key).get_editor_property('turntable_speed')
    if speed <= 0:
        raise RuntimeError('%s のジオラマが回転しない設定です: TurntableSpeed=%s' % (key, speed))
    step = int(round(STEP_DEGREES / speed / DT))
    for i in range(360 // STEP_DEGREES):
        grab(widget, key, i * STEP_DEGREES)
        advance(widget, step - 1)  # grab内の1フレームを合わせて1ステップ


def main():
    os.makedirs(OUT, exist_ok=True)
    unreal.EditorLoadingAndSavingUtils.load_map('/Game/REBoarGetch/Levels/Lobby/L_Lobby_Redesign')
    unreal.SystemLibrary.execute_console_command(None, 'Boar.UI.CRT 1')
    dump_material()
    stages = [unreal.load_asset(p) for p in STAGES]
    original = [s.get_editor_property('unlock_condition').get_editor_property('required_cleared_stage_id') for s in stages]
    try:
        for s in stages:
            c = s.get_editor_property('unlock_condition')
            c.set_editor_property('required_cleared_stage_id', 'None')
            s.set_editor_property('unlock_condition', c)
        cls = unreal.load_class(None, WIDGET + '.' + WIDGET.split('/')[-1] + '_C')
        widget = L.create_verification_widget(cls)
        advance(widget, 1)
        L.show_verification_stage_select(widget, stages, stages[0])
        # 生成直後の撮り直し（1.5秒）が終わるまで待つ。回転は表示開始から進んでいる。
        advance(widget, 120)
        sweep(widget, 'Stage01')
        # Stage 2へ切り替え、切り替え演出（約0.5秒）と撮り直しが終わってから撮る。
        L.call_verification_function(widget, 'NextStage')
        advance(widget, 120)
        sweep(widget, 'Stage02')
        L.call_verification_function(widget, 'HideStageSelection')
        advance(widget, 2)
        widget.remove_from_parent()
    finally:
        for s, rid in zip(stages, original):
            c = s.get_editor_property('unlock_condition')
            c.set_editor_property('required_cleared_stage_id', rid)
            s.set_editor_property('unlock_condition', c)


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
    with open(os.path.join(OUT, 'capture.json'), 'w', encoding='utf-8') as f:
        json.dump(R, f, indent=1, ensure_ascii=False)
    unreal.log_warning('[StageThumbnail] %s' % R.get('status', 'ERROR'))
    if '-RetroQuit' in unreal.SystemLibrary.get_command_line():
        unreal.SystemLibrary.quit_editor()
