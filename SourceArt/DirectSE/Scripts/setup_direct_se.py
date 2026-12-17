"""AudioManagerを通さずに鳴るSE（タイトルムービー・画面遷移）を、オプションのSE音量に従わせる。

    sh Tools/Verification/run_ue_py.sh "$PWD/SourceArt/DirectSE/Scripts/setup_direct_se.py"

- /Game/REBoarGetch/Audio/SE/DirectSE に Sound Class・Sound Mix と、用途ごとの Sound Cue を作る。
- LS_Title_Intro / LS_Title_IdleLoop のAudio Trackの音源を、そのCueへ差し替える（区間の位置・音量・有効/無効は変えない）。
- ゲームで使う画面遷移Preset（Config/DefaultGame.ini の BoarLevelTransitionSettings）の Close / Open の音を、そのCueへ差し替える。

何度実行しても同じ結果になる。エディタを閉じてから実行する。遷移Presetの音を変えたときは再実行する。
"""
import os
import sys

import unreal

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import direct_se  # noqa: E402

SEQUENCES = ['/Game/REBoarGetch/Cinematics/Title/LS_Title_Intro', '/Game/REBoarGetch/Cinematics/Title/LS_Title_IdleLoop']
PRESET_DIR = '/ActionCameraFramework/Transitions/Presets/DA_ACFTransition_'
PRESETS = ['12_DigitalGlitch', '29_HologramTransfer', '30_WireframeConversion', '32_CRTPowerOff']


def log(msg):
    unreal.log_warning('[DirectSE] ' + msg)


def save(asset):
    if not unreal.EditorAssetLibrary.save_loaded_asset(asset, False):
        raise RuntimeError('save failed: ' + asset.get_path_name())


def convert_sequence(path):
    seq = unreal.load_asset(path)
    changed = 0
    for track in seq.find_tracks_by_type(unreal.MovieSceneAudioTrack):
        for sec in track.get_sections():
            sound = sec.get_sound()
            if sound is None:
                continue
            cue = direct_se.ensure_cue('Title_' + str(track.get_display_name()), sound)
            if cue != sound:
                sec.set_sound(cue)
                changed += 1
    if changed:
        save(seq)
    log('%s sections changed=%d' % (path, changed))


def convert_preset(name):
    preset = unreal.load_asset(PRESET_DIR + name)
    changed = 0
    for phase in ('close', 'open'):
        settings = preset.get_editor_property(phase)
        sound = settings.get_editor_property('sound')
        if sound is None:
            continue
        cue = direct_se.ensure_cue('Transition_%s_%s' % (name.split('_', 1)[1], phase.capitalize()), sound)
        if cue != sound:
            settings.set_editor_property('sound', cue)
            preset.set_editor_property(phase, settings)
            changed += 1
        log('%s %s sound=%s' % (name, phase, sound.get_path_name()))
    if changed:
        save(preset)


def main():
    direct_se.ensure_class_and_mix()
    for path in SEQUENCES:
        convert_sequence(path)
    for name in PRESETS:
        convert_preset(name)
    log('COMPLETE')


main()
