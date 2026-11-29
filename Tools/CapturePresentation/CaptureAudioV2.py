"""Capture audio (V2) import and clean-process verification (no PIE).

PlayerControllerのBPには書き込まない。StageのBP_BoarPlayerControllerは捕獲音の4欄に独自のSEを設定しているため、
ここで上書きしないようにしている。
"""
import json, os
from pathlib import Path
import unreal

assets = unreal.EditorAssetLibrary
dest = '/Game/REBoarGetch/Art/Audio/Capture/AKI166'
waves = {
    'capture_impact_v2': ('SFX_CaptureV2_Impact', .155),
    'capture_spiral_v2': ('SFX_CaptureV2_Spiral', 1.),
    'capture_confirm_v2': ('SFX_CaptureV2_Confirm', .32),
    'capture_multi_v2': ('SFX_CaptureV2_Multi', .41),
}
source = Path(unreal.Paths.project_dir()).resolve() / 'SourceArt/Capture/Audio/AKI166'
step = os.environ.get('CAPTURE_AUDIO_STEP', 'verify')
report = {'step': step, 'waves': {}}

if step == 'import':
    for name, _ in waves.values():
        assert not assets.does_asset_exist(dest + '/' + name), name
    for key, (name, _) in waves.items():
        task = unreal.AssetImportTask()
        task.set_editor_property('filename', str(source / (name + '.wav')))
        task.set_editor_property('destination_path', dest)
        task.set_editor_property('automated', True)
        task.set_editor_property('replace_existing', False)
        task.set_editor_property('save', False)
        unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
        wave = unreal.load_asset(dest + '/' + name)
        assert isinstance(wave, unreal.SoundWave), name
        wave.set_editor_property('looping', key == 'capture_spiral_v2')
        wave.set_editor_property('override_concurrency', True)
        settings = wave.get_editor_property('concurrency_overrides')
        settings.set_editor_property('max_count', 1)
        settings.set_editor_property('resolution_rule', unreal.MaxConcurrentResolutionRule.STOP_OLDEST)
        wave.set_editor_property('concurrency_overrides', settings)
        assert assets.save_loaded_asset(wave, only_if_is_dirty=False), name

for key, (name, duration) in waves.items():
    wave = unreal.load_asset(dest + '/' + name)
    assert isinstance(wave, unreal.SoundWave), name
    assert abs(wave.get_editor_property('duration') - duration) < .005, name
    assert wave.get_editor_property('looping') == (key == 'capture_spiral_v2'), name
    assert wave.get_editor_property('override_concurrency'), name
    settings = wave.get_editor_property('concurrency_overrides')
    assert settings.get_editor_property('max_count') == 1, name
    assert settings.get_editor_property('resolution_rule') == unreal.MaxConcurrentResolutionRule.STOP_OLDEST, name
    report['waves'][name] = dict(path=wave.get_path_name(), duration=wave.get_editor_property('duration'),
                                 looping=wave.get_editor_property('looping'), max_count=1)

with open(Path(os.environ['TEMP']) / ('aki166_' + step + '.json'), 'w', encoding='utf-8') as f:
    json.dump(report, f, indent=2, ensure_ascii=False)
unreal.log('CaptureAudioV2 ' + step + ' OK')
