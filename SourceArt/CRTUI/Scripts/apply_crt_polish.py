"""CRT表現（走査線・走査帯・横ノイズ・横ずれ）の共通Materialと、画面ごとの強さを適用します。何度実行しても同じ結果になります。

  sh Tools/Verification/run_ue_py.sh "$PWD/SourceArt/CRTUI/Scripts/apply_crt_polish.py"   （エディタを閉じた状態で実行）

変えるもの：M_UI_CRT_Overlay / M_UI_CRT_SignalEffect の中身、MI_UI_CRT_Overlay_* の値（tune_overlay.py）、
下の表にあるWBPのCRT部品（UBoarCRTScreen / UBoarCRTImage）の倍率だけ。配置・文字・色・ほかの部品には触れません。
値が変わらないWBPは保存しません。
"""
import pathlib
import sys
import unreal

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
import setup_crt_ui  # noqa: E402
import tune_overlay  # noqa: E402

L = unreal.BoarUIAuthoringLibrary
WBP = '/Game/REBoarGetch/BP/WBP/'
SIGNAL = unreal.BoarCRTSignal


def screen(normal, duration=None, distortion=None, show=None):
    """normal=通常時の横ずれの倍率（0で通常時はRetainしない）、duration・distortion=表示開始の演出の長さと乱れの倍率。"""
    v = {'normal_distortion_scale': normal}
    if duration is not None:
        v['duration_scale'] = duration
    if distortion is not None:
        v['distortion_scale'] = distortion
    if show is not None:
        v['show_signal'] = show
    return v


def overlay(noise, intensity=None):
    """noise=通常時の横ノイズと走査帯の倍率、intensity=走査線などOverlay全体の倍率。"""
    v = {'normal_noise_scale': noise}
    if intensity is not None:
        v['intensity_scale'] = intensity
    return v


SCREENS = {
    # しっかり見せる画面（施設・メニュー・通信）。
    'Gameplay/WBP_GadgetLoadout_CRT': {'LabScreen': screen(1.0, 1.0)},
    'Archive/WBP_BoarEncyclopedia_CRT': {'BookScreen': screen(1.0, 1.0)},
    'Archive/WBP_ArchiveDisplaySelection_CRT': {'ArchiveScreen': screen(1.0, 1.0)},
    'Menu/WBP_PauseMenu_CRT': {'PauseScreen': screen(1.0, 0.85)},
    'Menu/WBP_Settings_CRT': {'SettingsScreen': screen(0.8, 0.85)},
    'Menu/WBP_Controls_CRT': {'ManualScreen': screen(0.6, 0.85, 0.8), 'ManualCRTOverlay': overlay(0.7, 0.5)},
    'Title/WBP_TitleOptions': {'PanelScreen': screen(0.8, 0.85, 0.6)},
    'Lobby/WBP_LobbyStageSelect_CRT': {'HeaderScreen': screen(1.0, 1.0), 'InfoScreen': screen(0.8, 1.0),
                                       'BackdropCRTOverlay': overlay(0.6)},
    'StageFlow/WBP_Result_CRT': {'ReportScreen': screen(0.8, 1.0, 0.6, SIGNAL.TRANSITION)},
    'Tutorial/WBP_Tutorial_CRT': {'CommunicationScreen': screen(0.8, 0.95, 1.0), 'CommCRTOverlay': overlay(1.0, 0.7),
                                  # 小さな操作ガイドは読むことを優先する。
                                  'GuideScreen': screen(0.0, 0.8), 'GuideCRTOverlay': overlay(0.3, 0.35)},
    # 弱める画面（常に見るHUD・目的・警告・解放演出）。走査線は変更前と同じくらいの濃さに保つ。
    'Gameplay/WBP_PlayerHUD_CRT': dict(
        {n: screen(0.0) for n in ('HealthScreen', 'CaptureScreen', 'GadgetScreen')},
        HPCRTOverlay=overlay(0.35, 0.75), CaptureCRTOverlay=overlay(0.35, 0.75),
        **{'GadgetSlot%dCRTOverlay' % i: overlay(0.3, 0.6) for i in range(1, 5)}),
    'Lobby/WBP_LobbyHUD_CRT': {'ObjectiveScreen': screen(0.0, 0.8), 'ObjectiveCRTOverlay': overlay(0.35, 0.6)},
    'Lobby/WBP_LobbyExitConfirmation_CRT': {'ConfirmScreen': screen(0.0), 'ConfirmCRTOverlay': overlay(0.4, 0.7)},
    'Title/WBP_SaveResetConfirm': {'ConfirmScreen': screen(0.0), 'ConfirmCRTOverlay': overlay(0.4, 0.7)},
    'Title/WBP_SaveResetFailed': {'ConfirmScreen': screen(0.0), 'ConfirmCRTOverlay': overlay(0.4, 0.7)},
    'Title/WBP_SaveResetSucceeded': {'ConfirmScreen': screen(0.0), 'ConfirmCRTOverlay': overlay(0.4, 0.7)},
    'StageFlow/WBP_GameOver_CRT': {'HeadingScreen': screen(0.0), 'BackdropCRTOverlay': overlay(0.5, 0.85)},
    'StageFlow/WBP_StageIntroductionTitle': {'TitleScreen': screen(0.0, 0.85), 'TitleCRTOverlay': overlay(0.5)},
    # 解放演出は装備画面と同じ端末に見せる（LabCRTOverlayと同じ強さ）。
    'Gameplay/WBP_GadgetUnlockReveal_CRT': {'WindowCRT': overlay(1.0, 0.8)},
}


def differs(a, b):
    return abs(a - b) > 0.0005 if isinstance(b, float) else a != b


def apply_screens():
    changed = []
    for path, parts in SCREENS.items():
        wbp = unreal.load_asset(WBP + path)
        dirty = False
        for name, values in parts.items():
            w = L.find_blueprint_widget(wbp, name)
            if w is None:
                raise RuntimeError('widget not found: %s.%s' % (path, name))
            for prop, value in values.items():
                before = w.get_editor_property(prop)
                if differs(before, value):
                    w.set_editor_property(prop, value)
                    dirty = True
                    changed.append('%s.%s %s %s -> %s' % (path, name, prop, before, value))
        if dirty:
            unreal.BlueprintEditorLibrary.compile_blueprint(wbp)
            if not unreal.EditorAssetLibrary.save_loaded_asset(wbp, False):
                raise RuntimeError('save failed: ' + path)
    return changed


def main():
    setup_crt_ui.build_overlay_and_effect()
    saved = dict(setup_crt_ui.OUT.get('materials', {}))
    saved.update(tune_overlay.apply(save=True))
    changed = apply_screens()
    for line in changed:
        unreal.log('[CRTPolish] ' + line)
    if not all(saved.values()):
        raise RuntimeError('save failed: %s' % saved)
    unreal.log_warning('[CRTPolish] COMPLETE changed=%d' % len(changed))


if __name__ == '__main__':
    main()
