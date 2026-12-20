"""ボアレーダーの反応演出（頭上波形HUD・ビープ・端末発光）のアセットを作り、PlayerControllerへ接続する（headless、再実行可）。

1. SourceArt/Radar/Audio/SFX_Radar_Beep.wav（gen_radar_beep.js で生成した仮音源）を
   /Game/REBoarGetch/Art/Audio/Gadget/SFX_Radar_Beep へImportする。
2. /Game/REBoarGetch/DataAssets/Gadget/DA_BoarRadarPresentation（UBoarRadarPresentationData）を作り、BeepSound を設定する。
   既にあれば BeepSound が空のときだけ設定し、ほかの調整値は上書きしない（Editorで調整した値を残す）。
3. BP_BoarPlayerController の RadarPresentation.PresentationData に DA を設定し、Compileして保存する。
   派生BP（BP_PC_Lobby など）は親の値を引き継ぐ。

Editorを閉じた状態で、Git Bashでプロジェクトのルートから実行する：
  node SourceArt/Radar/Scripts/gen_radar_beep.js
  MSYS_NO_PATHCONV=1 bash Tools/Verification/run_ue_py.sh "$PWD/SourceArt/Radar/Scripts/ue_setup_radar_presentation.py"
結果：SourceArt/Radar/Logs/ue_setup_radar_presentation.json
"""
import os, json, traceback, unreal

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
WAV = os.path.join(ROOT, 'Audio', 'SFX_Radar_Beep.wav')
SOUND_DIR = '/Game/REBoarGetch/Art/Audio/Gadget'
SOUND = SOUND_DIR + '/SFX_Radar_Beep'
DA_DIR = '/Game/REBoarGetch/DataAssets/Gadget'
DA = DA_DIR + '/DA_BoarRadarPresentation'
BP_PC = '/Game/REBoarGetch/BP/Player/BP_BoarPlayerController'
CHILD_PCS = ['/Game/REBoarGetch/BP/Lobby/BP_PC_Lobby']

E = unreal.EditorAssetLibrary
TOOLS = unreal.AssetToolsHelpers.get_asset_tools()
LOG = {}


def import_beep():
    t = unreal.AssetImportTask()
    t.set_editor_property('filename', WAV)
    t.set_editor_property('destination_path', SOUND_DIR)
    t.set_editor_property('destination_name', 'SFX_Radar_Beep')
    t.set_editor_property('replace_existing', True)
    t.set_editor_property('automated', True)
    t.set_editor_property('save', True)
    TOOLS.import_asset_tasks([t])
    sound = unreal.load_asset(SOUND)
    assert sound, 'import ' + SOUND
    LOG['sound'] = {'path': SOUND, 'duration': sound.get_editor_property('duration')}
    return sound


def ensure_data(sound):
    cls = unreal.load_class(None, '/Script/REBoarGetch.BoarRadarPresentationData')
    if E.does_asset_exist(DA):
        da = unreal.load_asset(DA)
        created = False
    else:
        da = TOOLS.create_asset('DA_BoarRadarPresentation', DA_DIR, cls, unreal.DataAssetFactory())
        created = True
    assert da, 'create ' + DA
    if da.get_editor_property('beep_sound') is None:
        da.set_editor_property('beep_sound', sound)
    assert E.save_loaded_asset(da, False), 'save ' + DA
    LOG['data'] = {'path': DA, 'created': created,
                   'beep_sound': da.get_editor_property('beep_sound').get_path_name(),
                   'min_beep_interval': da.get_editor_property('min_beep_interval'),
                   'max_beep_interval': da.get_editor_property('max_beep_interval'),
                   'flash_duration': da.get_editor_property('flash_duration')}
    return da


def wire_controller(da):
    bp = unreal.load_asset(BP_PC)
    gen = unreal.load_object(None, BP_PC + '.BP_BoarPlayerController_C')
    cdo = unreal.get_default_object(gen)
    comp = cdo.get_editor_property('radar_presentation')
    assert comp, 'RadarPresentation component on CDO'
    comp.set_editor_property('presentation_data', da)
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    assert E.save_loaded_asset(bp, False), 'save ' + BP_PC
    # 保存後に読み直して確かめる。
    comp = unreal.get_default_object(unreal.load_object(None, BP_PC + '.BP_BoarPlayerController_C')).get_editor_property('radar_presentation')
    LOG['controller'] = {'path': BP_PC, 'presentation_data': comp.get_editor_property('presentation_data').get_path_name()}
    for child in CHILD_PCS:
        if not E.does_asset_exist(child):
            continue
        name = child.rsplit('/', 1)[1]
        c = unreal.get_default_object(unreal.load_object(None, child + '.' + name + '_C'))
        rp = c.get_editor_property('radar_presentation')
        LOG.setdefault('children', {})[child] = {
            'is_boar_controller': rp is not None,
            'presentation_data': rp.get_editor_property('presentation_data').get_path_name() if rp and rp.get_editor_property('presentation_data') else None}


try:
    s = import_beep()
    d = ensure_data(s)
    wire_controller(d)
    LOG['ok'] = True
except Exception:
    LOG['ok'] = False
    LOG['error'] = traceback.format_exc()
    unreal.log_error(LOG['error'])

os.makedirs(os.path.join(ROOT, 'Logs'), exist_ok=True)
with open(os.path.join(ROOT, 'Logs', 'ue_setup_radar_presentation.json'), 'w', encoding='utf-8') as f:
    json.dump(LOG, f, ensure_ascii=False, indent=2)
unreal.log_warning('COMPLETE ue_setup_radar_presentation ok=%s' % LOG['ok'])
