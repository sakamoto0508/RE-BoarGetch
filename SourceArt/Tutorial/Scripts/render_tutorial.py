"""Tutorialの共通表示（A・B・C）をPNGへ描画する確認用スクリプトです（PIEを使わず、オフスクリーンのEditorで描画）。

  sh Tools/Verification/run_ue_gui.sh C:/UnrealGames/REBoarGetch/SourceArt/Tutorial/Scripts/render_tutorial.py
  node SourceArt/Tutorial/Scripts/make_tutorial_gifs.js     （連番からGIFを作る）

出力: Saved/Verification/Tutorial/<name>.png（ゲーム画面のスクリーンショットを背景に重ねます）
      Saved/Verification/Tutorial/seq/<name>/f0000.png …（出現 → 表示中 → 終了の連番、1枚 = 1/30秒）
C（Menu強調）はPause MenuのRoot Canvasへ表示を重ね、Pauseの［装備］Buttonを指した状態を描画します。
入力表記は実行時にEnhanced InputのMappingから解決するため、ここでは同じ書式の文字を直接入れています。
"""
import os
import shutil
import unreal

L = unreal.BoarUIAuthoringLibrary
DT = 1.0 / 60.0
ROOT = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())
OUT = os.path.join(ROOT, 'Saved', 'Verification', 'Tutorial')
BACKGROUND = os.path.join(ROOT, 'SourceArt', 'StageIntroduction', 'Screenshots', 'L_Stage01', '3_landmark1_mid.png')
TUTORIAL = '/Game/REBoarGetch/BP/WBP/Tutorial/WBP_Tutorial_CRT.WBP_Tutorial_CRT_C'
PAUSE = '/Game/REBoarGetch/BP/WBP/Menu/WBP_PauseMenu_CRT.WBP_PauseMenu_CRT_C'

GUIDE, COMM, FOCUS = 0, 1, 2
HIDE_NORMAL, HIDE_SUCCESS = 0, 1
FULL, HD = ((1920, 1080), 1.0), ((1280, 720), 0.6667)
NET = 'こちら研究所。イノシシを見つけたら、ネットガジェットを当てて動きを止めよう。'
LONG = ('こちら研究所。長い説明文の折り返しを確認しています。文字の大きさや解像度が変わっても、'
        '文の途中で切れたり省略されたりせずに、最後まで読めることを確かめてください。'
        '確認が終わったら閉じる操作で通信を終了できます。')

SHOTS = [
    # name, presentation, message, input, confirm, mouse, confirmable, dim(停止型), (size, scale)
    ('A_guide_pad', GUIDE, 'ガジェットを使う', 'R1 + □', '○', False, True, True, FULL),
    ('A_guide_kbm', GUIDE, 'ガジェットを使う', 'Ctrl + 左クリック', '左クリック', True, True, True, FULL),
    ('A_guide_practice_kbm', GUIDE, 'ガジェットを使ってみよう', 'Ctrl + 左クリック', '', False, False, False, FULL),
    ('B_comm_stop_pad', COMM, NET, 'R1 + □', '○', False, True, True, FULL),
    ('B_comm_stop_kbm', COMM, NET, 'Ctrl + 左クリック', '左クリック', True, True, True, FULL),
    ('B_comm_continue', COMM, '移動しながらでも読めるよう、この通信ではゲームを止めていません。', 'Space', '', False, False, False, FULL),
    ('B_comm_timed_stop', COMM, '研究所へようこそ。この通信は数秒で自動的に閉じます。', '', '', False, False, True, FULL),
    ('B_comm_long_720p_kbm', COMM, LONG, 'Ctrl + 左クリック', '左クリック', True, True, True, HD),
    ('B_comm_long_1080p_pad', COMM, LONG, 'R1 + □', '○', False, True, True, FULL),
]

# 出現から終了まで：name, presentation, message, input, confirm, mouse, confirmable, dim, 表示中の秒数, 終了の種類
SEQUENCES = [
    ('A_guide_kbm', GUIDE, 'ガジェットを使う', 'Ctrl + 左クリック', '左クリック', True, True, True, 2.6, HIDE_NORMAL),
    ('B_comm_stop_pad', COMM, NET, 'R1 + □', '○', False, True, True, 2.6, HIDE_NORMAL),
]


def render(widget, name, size, scale, frames=60):
    path = os.path.join(OUT, name + '.png')
    ok = L.render_widget_to_png(widget, unreal.Vector2D(*size), path, DT, frames, BACKGROUND, scale)
    unreal.log_warning('[TutorialRender] %s (%s)' % (name, ok))
    return path


def capture(widget, folder, count, start):
    for i in range(count):
        L.render_widget_to_png(widget, unreal.Vector2D(1920, 1080), os.path.join(folder, 'f%04d.png' % (start + i)), DT, 2, BACKGROUND, 1.0)
    return start + count


def new_folder(name):
    folder = os.path.join(OUT, 'seq', name)
    shutil.rmtree(folder, ignore_errors=True)
    os.makedirs(folder)
    return folder


def focus_setup(cls):
    pause_cls = unreal.load_class(None, PAUSE)
    target = unreal.get_default_object(pause_cls).get_editor_property('loadout_button_name')
    pause = L.create_verification_widget(pause_cls)
    L.render_widget_to_png(pause, unreal.Vector2D(1920, 1080), os.path.join(OUT, 'tmp.png'), DT, 1, BACKGROUND, 1.0)
    tut = L.create_verification_widget(cls)
    if not L.show_verification_tutorial(tut, FOCUS, 'ここから装備を変更できます。', '', '', False, False, False, pause, target):
        unreal.log_error('[TutorialRender] focus target not found: %s' % target)
        return None, None
    return pause, tut


def main():
    os.makedirs(OUT, exist_ok=True)
    unreal.SystemLibrary.execute_console_command(None, 'Boar.UI.CRT 1')
    cls = unreal.load_class(None, TUTORIAL)
    # 起動直後の1枚目は枠のTextureが間に合わず抜けることがあるため、捨てる1枚を先に描く。
    warm = L.create_verification_widget(cls)
    L.render_widget_to_png(warm, unreal.Vector2D(1920, 1080), os.path.join(OUT, 'tmp.png'), DT, 1, BACKGROUND, 1.0)
    L.show_verification_tutorial(warm, COMM, NET, 'R1 + □', '○', False, True, True, None, 'None')
    L.render_widget_to_png(warm, unreal.Vector2D(1920, 1080), os.path.join(OUT, 'tmp.png'), DT, 30, BACKGROUND, 1.0)
    warm.remove_from_parent()
    for name, kind, msg, key, confirm, mouse, confirmable, dim, (size, scale) in SHOTS:
        w = L.create_verification_widget(cls)
        L.render_widget_to_png(w, unreal.Vector2D(*size), os.path.join(OUT, name + '.png'), DT, 1, BACKGROUND, scale)
        if not L.show_verification_tutorial(w, kind, msg, key, confirm, mouse, confirmable, dim, None, 'None'):
            unreal.log_error('[TutorialRender] show failed: ' + name)
            continue
        render(w, name, size, scale)
        w.remove_from_parent()

    # C：Pause Menuの［装備］Buttonを強調。
    pause, tut = focus_setup(cls)
    if pause:
        render(pause, 'C_focus_pause', (1920, 1080), 1.0)

    # 出現 → 表示中 → 終了の連番（GIF用）。
    for name, kind, msg, key, confirm, mouse, confirmable, dim, hold, style in SEQUENCES:
        w = L.create_verification_widget(cls)
        L.render_widget_to_png(w, unreal.Vector2D(1920, 1080), os.path.join(OUT, 'tmp.png'), DT, 1, BACKGROUND, 1.0)
        L.show_verification_tutorial(w, kind, msg, key, confirm, mouse, confirmable, dim, None, 'None')
        folder = new_folder(name)
        index = capture(w, folder, int(hold * 30), 0)
        L.hide_verification_tutorial(w, style)
        index = capture(w, folder, 18, index)
        unreal.log_warning('[TutorialRender] sequence %s: %d frames' % (name, index))
        w.remove_from_parent()

    # C：表示開始の広がる光 → 脈動 → 実践成功の発光 → 消える。
    pause, tut = focus_setup(cls)
    if pause:
        folder = new_folder('C_focus_success')
        index = capture(pause, folder, int(2.4 * 30), 0)
        L.hide_verification_tutorial(tut, HIDE_SUCCESS)
        index = capture(pause, folder, 24, index)
        unreal.log_warning('[TutorialRender] sequence C_focus_success: %d frames' % index)
    if os.path.exists(os.path.join(OUT, 'tmp.png')):
        os.remove(os.path.join(OUT, 'tmp.png'))

    unreal.SystemLibrary.execute_console_command(None, 'Boar.UI.CRT -1')
    unreal.log_warning('[TutorialRender] COMPLETE')


try:
    main()
finally:
    if '-RetroQuit' in unreal.SystemLibrary.get_command_line():
        unreal.SystemLibrary.quit_editor()
