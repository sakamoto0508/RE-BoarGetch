"""CRT表現（通常時・UI出現・研究所通信）の変更前後を比べる静止画と連番を描き、描画時間も測ります（オフスクリーン、PIE不要）。

  sh Tools/Verification/run_ue_gui.sh "$PWD/SourceArt/CRTUI/Scripts/render_crt_polish.py" -CRTTag=after [-CRTOnly=lab,pause] [-CRTPerf]
  node SourceArt/CRTUI/Scripts/make_crt_polish_gifs.js after

出力: Saved/Verification/CRTPolish/<tag>/<scene>/f0000.png …（1枚 = 1/30秒）、<tag>/<scene>_<大きさ>.png、<tag>/perf.json
各画面は表示した瞬間から撮り始めるので、先頭が出現演出、その後が通常時です。セーブ・進行データは読み書きしません。
"""
import json
import os
import random
import shutil
import time
import unreal

L = unreal.BoarUIAuthoringLibrary
DT = 1.0 / 60.0
ROOT = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())
LAB_BG = os.path.join(ROOT, 'Saved', 'Verification', 'Phase8A', 'portal', 'unselected_overview_guide.png')
STAGE_BG = os.path.join(ROOT, 'SourceArt', 'StageIntroduction', 'Screenshots', 'L_Stage01', '3_landmark1_mid.png')
WBP = '/Game/REBoarGetch/BP/WBP/'
GI = '/Game/REBoarGetch/BP/Core/BP_BoarGameInstance.BP_BoarGameInstance_C'
NET, RADAR = 'Net', 'BoarRadar'
COMM_TEXT = 'こちら研究所。イノシシを見つけたら、ネットガジェットを当てて動きを止めよう。'
COMMAND = unreal.SystemLibrary.get_command_line()


def arg(name, default):
    for token in COMMAND.split():
        if token.startswith('-%s=' % name):
            return token.split('=', 1)[1].strip('"')
    return default


TAG = arg('CRTTag', 'after')
ONLY = [s for s in arg('CRTOnly', '').split(',') if s]
OUT = os.path.join(ROOT, 'Saved', 'Verification', 'CRTPolish', TAG)
TMP = os.path.join(OUT, 'tmp.png')


def load(path):
    return unreal.load_class(None, WBP + path + '.' + path.split('/')[-1] + '_C')


def draw(w, path, frames, bg, size=(1920, 1080), scale=1.0):
    return L.render_widget_to_png(w, unreal.Vector2D(*size), path, DT, frames, bg, scale)


class Scene:
    """1画面分。openでWidgetを作り、showは最初の描画の後に呼ぶ（値の反映・通信の開始）。"""

    def __init__(self, path, bg, show=None, seconds=6.0):
        self.path, self.bg, self.show, self.seconds = path, bg, show, seconds

    def open(self, pad=True):
        return L.create_verification_widget(load(self.path))

    def close(self, w):
        w.remove_from_parent()


class LabScene(Scene):
    def open(self, pad=True):
        return L.create_verification_loadout(load(self.path), unreal.load_class(None, GI), True, 0, [NET, RADAR], 1, 'None',
                                             [NET, RADAR, 'None', 'None'], pad)

    def close(self, w):
        w.remove_from_parent()
        L.end_verification_loadout()


def show_hud(w):
    net = unreal.load_class(None, '/Game/REBoarGetch/BP/Gadget/BP_NetGadget.BP_NetGadget_C')
    w.update_health(4.0, 5.0)
    w.update_capture_count(1, 3)
    w.update_gadget_slots([net, None, None, None], 0)


def show_comm(w):
    L.show_verification_tutorial(w, 1, COMM_TEXT, 'R1 + □', '○', False, True, True, None, 'None')


def show_title(w):
    # タイトルはイントロの後に表示されるため、見える状態にするだけ（イントロ・入力は再現しない）。
    for name in ('LogoImage', 'PressStartText', 'OptionsButton'):
        L.set_verification_visible(w, name, True)


def show_stage_select(w):
    stages = [unreal.load_asset('/Game/REBoarGetch/DataAssets/StageConfig/DA_Stage%02dConfig' % i) for i in (1, 2)]
    stages = [s for s in stages if s]
    L.show_verification_stage_select(w, stages, stages[0])


def show_result(w):
    cfg = unreal.load_asset('/Game/REBoarGetch/DataAssets/StageConfig/DA_Stage01Config')
    ids = [d.get_editor_property('boar_unique_id') for d in cfg.get_editor_property('boar_spawn_definitions')]
    L.initialize_verification_result(w, cfg.get_editor_property('stage_id'), ids[:2], 1, 3, 3, 83.27)


SCENES = {
    'lab': LabScene('Gameplay/WBP_GadgetLoadout_CRT', LAB_BG, lambda w: L.focus_verification_loadout_entry(w, 'Slots', 1)),
    'pause': Scene('Menu/WBP_PauseMenu_CRT', STAGE_BG),
    'comm': Scene('Tutorial/WBP_Tutorial_CRT', STAGE_BG, show_comm),
    'hud': Scene('Gameplay/WBP_PlayerHUD_CRT', STAGE_BG, show_hud),
    'title': Scene('Title/WBP_Title', STAGE_BG, show_title, 3.0),
    'titleoptions': Scene('Title/WBP_TitleOptions', STAGE_BG, lambda w: L.open_verification_title_options(w), 1.0),
    'stageselect': Scene('Lobby/WBP_LobbyStageSelect_CRT', LAB_BG, show_stage_select, 3.0),
    'result': Scene('StageFlow/WBP_Result_CRT', STAGE_BG, show_result, 3.0),
    'settings': Scene('Menu/WBP_Settings_CRT', STAGE_BG, None, 3.0),
    'book': Scene('Archive/WBP_BoarEncyclopedia_CRT', LAB_BG, None, 3.0),
    'controls': Scene('Menu/WBP_Controls_CRT', STAGE_BG, None, 1.0),
}
SIZES = [('720p', (1280, 720), 720 / 1080.0), ('1440p', (2560, 1440), 1440 / 1080.0), ('4k', (3840, 2160), 2.0)]


def folder(name):
    path = os.path.join(OUT, name)
    shutil.rmtree(path, ignore_errors=True)
    os.makedirs(path)
    return path


def capture(name, scene):
    w = scene.open()
    if not w:
        unreal.log_error('[CRTPolish] open failed: ' + name)
        return
    out = folder(name)
    # 1回目の描画でWidgetの参照が揃い、表示開始の演出の待機が始まる。
    draw(w, TMP, 1, scene.bg)
    if scene.show:
        scene.show(w)
    for i in range(int(scene.seconds * 30)):
        draw(w, os.path.join(out, 'f%04d.png' % i), 2 if i else 1, scene.bg)
    scene.close(w)
    unreal.log_warning('[CRTPolish] %s done' % name)


def stills(name, scene):
    for label, size, scale in SIZES:
        w = scene.open()
        draw(w, TMP, 1, scene.bg, size, scale)
        if scene.show:
            scene.show(w)
        draw(w, os.path.join(OUT, '%s_%s.png' % (name, label)), 80, scene.bg, size, scale)
        scene.close(w)


def churn(name, scene):
    """開いてすぐ閉じる操作を繰り返した後、普通に開いて、前の演出が残っていないかを見る（1枚だけ保存）。"""
    for frames in (1, 2, 3, 5, 1, 2, 8, 1):
        w = scene.open()
        draw(w, TMP, frames, scene.bg)
        scene.close(w)
    w = scene.open()
    draw(w, os.path.join(OUT, name + '_after_churn.png'), 45, scene.bg)
    scene.close(w)


def reveal():
    """ガジェット解放演出：装備画面の上に重ね、認証→形成→実体化→成功を撮る（解放・保存はしない）。"""
    out = folder('reveal')
    scene = SCENES['lab']
    lo = L.create_verification_loadout(load(scene.path), unreal.load_class(None, GI), True, 1, [NET, RADAR], 1, 'None', [NET, 'None', 'None', 'None'], True)
    draw(lo, TMP, 2, LAB_BG)
    rv = L.create_verification_unlock_reveal(lo, load('Gameplay/WBP_GadgetUnlockReveal_CRT'))
    L.seek_verification_unlock_reveal(rv, lo, RADAR, 0.0, True)
    bg = os.path.join(OUT, 'reveal_bg.png')
    draw(lo, bg, 60, LAB_BG)
    draw(rv, TMP, 2, bg)
    L.seek_verification_unlock_reveal(rv, lo, RADAR, 0.0, True)
    for i in range(110):
        draw(rv, os.path.join(out, 'f%04d.png' % i), 2, bg)
    lo.remove_from_parent()
    L.end_verification_loadout()
    unreal.log_warning('[CRTPolish] reveal done')


def cost(scene, level, seconds_in):
    """1フレームの描画時間（ms、CPU＋GPUを合わせた実測の壁時計）。枚数の違う2回の差を取り、読み戻しとPNG保存の時間を除く。"""
    unreal.SystemLibrary.execute_console_command(None, 'Boar.UI.CRT %d' % level)
    w = scene.open()
    draw(w, TMP, 1, scene.bg)
    if scene.show:
        scene.show(w)
    draw(w, TMP, int(seconds_in * 60), scene.bg)
    result = []
    for _ in range(5):
        t0 = time.perf_counter()
        draw(w, TMP, 10, scene.bg)
        t1 = time.perf_counter()
        draw(w, TMP, 610, scene.bg)
        t2 = time.perf_counter()
        result.append(((t2 - t1) - (t1 - t0)) / 600.0 * 1000.0)
    scene.close(w)
    result.sort()
    return {'median_ms': round(result[2], 4), 'min_ms': round(result[0], 4), 'max_ms': round(result[4], 4)}


def perf():
    out = {}
    for name in ('lab', 'pause', 'hud', 'comm'):
        for level in (0, 1, 0, 1):
            out.setdefault('%s_crt%d' % (name, level), []).append(cost(SCENES[name], level, 2.0))
            unreal.log_warning('[CRTPolish] perf %s crt=%d %s' % (name, level, out['%s_crt%d' % (name, level)][-1]))
    mel = unreal.MaterialEditingLibrary
    for m in ('M_UI_CRT_Overlay', 'M_UI_CRT_SignalEffect'):
        s = mel.get_statistics(unreal.load_asset('/Game/REBoarGetch/UI/CRT/' + m))
        out[m] = {k: s.get_editor_property(k) for k in ('num_pixel_shader_instructions', 'num_pixel_texture_samples', 'num_samplers')}
    with open(os.path.join(OUT, 'perf.json'), 'w', encoding='utf-8') as f:
        json.dump(out, f, indent=1)


def main():
    os.makedirs(OUT, exist_ok=True)
    random.seed(1)
    unreal.SystemLibrary.execute_console_command(None, 'Boar.UI.CRT %s' % arg('CRTLevel', '1'))
    # 起動直後の1画面目はTextureの読込が間に合わず抜けるため、捨てる1回を先に描く。
    warm = SCENES['lab'].open()
    draw(warm, TMP, 60, LAB_BG)
    SCENES['lab'].close(warm)
    if '-CRTPerf' in COMMAND:
        perf()
    else:
        for name, scene in SCENES.items():
            if not ONLY or name in ONLY:
                capture(name, scene)
        for name in ('lab', 'hud'):
            if not ONLY or name + '_sizes' in ONLY:
                stills(name, SCENES[name])
        if not ONLY or 'churn' in ONLY:
            churn('pause', SCENES['pause'])
        if not ONLY or 'reveal' in ONLY:
            reveal()
    if os.path.exists(TMP):
        os.remove(TMP)
    unreal.SystemLibrary.execute_console_command(None, 'Boar.UI.CRT -1')
    unreal.log_warning('[CRTPolish] COMPLETE')


try:
    main()
finally:
    L.end_verification_loadout()
    if '-RetroQuit' in COMMAND:
        unreal.SystemLibrary.quit_editor()
