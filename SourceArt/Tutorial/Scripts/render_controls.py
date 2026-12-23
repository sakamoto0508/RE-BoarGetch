"""操作一覧・設定画面・タイトルのオプションをPNGへ描画する確認用スクリプトです（PIEを使わず、オフスクリーンのEditorで描画）。

  sh Tools/Verification/run_ue_gui.sh C:/UnrealGames/REBoarGetch/SourceArt/Tutorial/Scripts/render_controls.py
  node SourceArt/Tutorial/Scripts/make_tutorial_gifs.js     （連番からGIFを作る）

出力: Saved/Verification/Controls/<name>.png
      Saved/Verification/Controls/seq/<name>/f0000.png …（1枚 = 1/30秒）
操作一覧の入力表記は、Controllerが無いEditorでも実際のMapping Context（BP_BoarPlayerControllerの設定）から求めたものです。
Tutorial ON/OFFはGameInstanceが無いため、既定のONを有効な見た目で表示します（実行時はGameInstanceの値）。
"""
import os
import shutil
import unreal

L = unreal.BoarUIAuthoringLibrary
DT = 1.0 / 60.0
ROOT = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())
OUT = os.path.join(ROOT, 'Saved', 'Verification', 'Controls')
STAGE_BG = os.path.join(ROOT, 'SourceArt', 'StageIntroduction', 'Screenshots', 'L_Stage01', '3_landmark1_mid.png')
TITLE_BG = os.path.join(ROOT, 'Saved', 'Verification', 'CRTAudit', 'after1_1080', 'title_off.png')
CONTROLS = '/Game/REBoarGetch/BP/WBP/Menu/WBP_Controls_CRT.WBP_Controls_CRT_C'
SETTINGS = '/Game/REBoarGetch/BP/WBP/Menu/WBP_Settings_CRT.WBP_Settings_CRT_C'
TITLE_OPTIONS = '/Game/REBoarGetch/BP/WBP/Title/WBP_TitleOptions.WBP_TitleOptions_C'
FULL, HD = ((1920, 1080), 1.0), ((1280, 720), 0.6667)


def render(widget, name, size, scale, background, frames=60):
    path = os.path.join(OUT, name + '.png')
    ok = L.render_widget_to_png(widget, unreal.Vector2D(*size), path, DT, frames, background, scale)
    unreal.log_warning('[ControlsRender] %s (%s)' % (name, ok))
    return path


def capture(widget, folder, count, start, background):
    for i in range(count):
        L.render_widget_to_png(widget, unreal.Vector2D(1920, 1080), os.path.join(folder, 'f%04d.png' % (start + i)), DT, 2, background, 1.0)
    return start + count


def new_folder(name):
    folder = os.path.join(OUT, 'seq', name)
    if os.path.isdir(folder):
        shutil.rmtree(folder)
    os.makedirs(folder)
    return folder


def enable_tutorial_row(widget, background):
    """最初の描画でWidgetが組み立てられ、GameInstanceが無いため行が無効になる。その後で有効に戻す。
    背景を変えると描画用の木が作り直される（行がまた無効になる）ため、本番と同じ背景で1枚描いておく。"""
    L.render_widget_to_png(widget, unreal.Vector2D(1920, 1080), os.path.join(OUT, 'tmp.png'), DT, 1, background, 1.0)
    L.set_verification_widget_enabled(widget, 'TutorialButton', True)


def main():
    os.makedirs(OUT, exist_ok=True)
    controls = unreal.load_class(None, CONTROLS)

    # 起動直後の1枚目はTextureが間に合わず抜けることがあるため、捨てる1枚を先に描く。
    warm = L.create_verification_widget(controls)
    L.show_verification_controls(warm, True)
    L.render_widget_to_png(warm, unreal.Vector2D(1920, 1080), os.path.join(OUT, 'tmp.png'), DT, 30, STAGE_BG, 1.0)
    warm.remove_from_parent()

    for name, gamepad, (size, scale) in (('1_controls_gamepad', True, FULL), ('2_controls_keyboard_mouse', False, FULL),
                                         ('5_controls_720p_gamepad', True, HD), ('5_controls_720p_keyboard_mouse', False, HD)):
        w = L.create_verification_widget(controls)
        L.show_verification_controls(w, gamepad)
        render(w, name, size, scale, STAGE_BG)
        w.remove_from_parent()

    options = L.create_verification_widget(unreal.load_class(None, TITLE_OPTIONS))
    L.open_verification_title_options(options)
    enable_tutorial_row(options, TITLE_BG)
    render(options, '3_title_options', FULL[0], FULL[1], TITLE_BG)
    render(options, '3_title_options_720p', HD[0], HD[1], TITLE_BG)
    options.remove_from_parent()

    settings = L.create_verification_widget(unreal.load_class(None, SETTINGS))
    enable_tutorial_row(settings, STAGE_BG)
    render(settings, '4_pause_settings', FULL[0], FULL[1], STAGE_BG)
    render(settings, '4_pause_settings_720p', HD[0], HD[1], STAGE_BG)
    settings.remove_from_parent()

    # 出現 → 閲覧（ゲームパッド）→ タブ切替（キーボード・マウス）→ 閲覧 → 終了
    w = L.create_verification_widget(controls)
    folder = new_folder('controls_open_switch_close')
    L.show_verification_controls(w, True)
    index = capture(w, folder, 36, 0, STAGE_BG)
    w.select_device(False)
    index = capture(w, folder, 30, index, STAGE_BG)
    w.select_device(True)
    index = capture(w, folder, 24, index, STAGE_BG)
    L.dismiss_verification_controls(w)
    index = capture(w, folder, 10, index, STAGE_BG)
    unreal.log_warning('[ControlsRender] sequence controls_open_switch_close: %d frames' % index)
    unreal.log_warning('[ControlsRender] COMPLETE')


main()
