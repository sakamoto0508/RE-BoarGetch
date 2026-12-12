"""AudioManager（UBoarAudioManagerSubsystem）を通さずに鳴るSEを、オプションのSE音量に従わせるためのアセットを作る関数。単体では実行しない。

Level SequenceのAudio Trackと画面遷移（ACF Transition）は、再生側が音量を決めるのでAudioManagerの倍率が掛からない。
そこで元の音源をSound Cueで包み、専用のSound Classを付ける。ゲームはこのClass全体へSE音量を掛ける。
元の音源にClassを付けないのは、同じ音源をゲーム中にAudioManagerでも鳴らしていて、音量が二重に掛かるため。
"""
import unreal

E = unreal.EditorAssetLibrary
FOLDER = '/Game/REBoarGetch/Art/Audio/DirectSE'
CLASS_NAME = 'SC_DirectSE'
MIX_NAME = 'SCM_DirectSE'


def _ensure(name, cls, factory):
    path = FOLDER + '/' + name
    if E.does_asset_exist(path):
        return unreal.load_asset(path)
    asset = unreal.AssetToolsHelpers.get_asset_tools().create_asset(name, FOLDER, cls, factory)
    if asset is None:
        raise RuntimeError('create failed: ' + path)
    return asset


def _save(asset):
    if not E.save_loaded_asset(asset, False):
        raise RuntimeError('save failed: ' + asset.get_path_name())


def ensure_class_and_mix():
    """Config/DefaultGame.ini の DirectSoundEffectClass / DirectSoundEffectMix が指すアセット。音量はゲーム側が実行時に上書きする。"""
    sound_class = _ensure(CLASS_NAME, unreal.SoundClass, unreal.SoundClassFactory())
    mix = _ensure(MIX_NAME, unreal.SoundMix, unreal.SoundMixFactory())
    # 音量の変更を待たせずに反映する。
    mix.set_editor_property('initial_delay', 0.0)
    mix.set_editor_property('fade_in_time', 0.0)
    mix.set_editor_property('fade_out_time', 0.0)
    mix.set_editor_property('duration', -1.0)
    _save(sound_class)
    _save(mix)
    return sound_class


def ensure_cue(role, sound):
    """role（用途の名前）のSound Cueで sound を包んで返す。既にこのフォルダのCueならそのまま返す。音量・ピッチは元の音源のまま。"""
    if sound.get_path_name().startswith(FOLDER + '/'):
        return sound
    path = '%s/Cue_%s' % (FOLDER, role)
    cue = unreal.BoarUIAuthoringLibrary.ensure_sound_cue(path, sound)
    if cue is None:
        raise RuntimeError('cue failed: ' + path)
    cue.set_editor_property('sound_class_object', unreal.load_asset(FOLDER + '/' + CLASS_NAME))
    # SE音量0%の間も再生位置を進める。既定では聞こえない音として終了し、Sequenceが毎フレーム再生し直してしまう。
    cue.set_editor_property('virtualization_mode', unreal.VirtualizationMode.PLAY_WHEN_SILENT)
    _save(cue)
    return cue
