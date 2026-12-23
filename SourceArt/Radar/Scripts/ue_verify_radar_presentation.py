"""ボアレーダーの反応演出の接続・Compile・Data Validationを確かめる（読むだけ。保存しない）。

  MSYS_NO_PATHCONV=1 bash Tools/Verification/run_ue_py.sh "$PWD/SourceArt/Radar/Scripts/ue_verify_radar_presentation.py"
結果：SourceArt/Radar/Logs/ue_verify_radar_presentation.json
"""
import os, json, traceback, unreal

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
DA = '/Game/REBoarGetch/DataAssets/Gadget/DA_BoarRadarPresentation'
SOUND = '/Game/REBoarGetch/Art/Audio/Gadget/SFX_Radar_Beep'
BPS = ['/Game/REBoarGetch/BP/Player/BP_BoarPlayerController', '/Game/REBoarGetch/BP/Lobby/BP_PC_Lobby',
       '/Game/REBoarGetch/BP/Gadget/BP_BoarRadarGadget', '/Game/REBoarGetch/Animation/Player/ABP_Player']
MESH = '/Game/REBoarGetch/Art/Meshes/BoarRadar/SM_BoarRadar'
LOG = {}


def compile_all():
    out = {}
    for path in BPS:
        bp = unreal.load_asset(path)
        unreal.BlueprintEditorLibrary.compile_blueprint(bp)
        status = bp.get_editor_property('status') if hasattr(bp, 'status') else None
        out[path] = str(status)
    LOG['compile'] = out


def check_wiring():
    for path in BPS[:2]:
        name = path.rsplit('/', 1)[1]
        cdo = unreal.get_default_object(unreal.load_object(None, path + '.' + name + '_C'))
        comp = cdo.get_editor_property('radar_presentation')
        data = comp.get_editor_property('presentation_data') if comp else None
        LOG.setdefault('wiring', {})[path] = data.get_path_name() if data else None
    da = unreal.load_asset(DA)
    LOG['data'] = {k: str(da.get_editor_property(k)) for k in (
        'beep_sound', 'beep_volume', 'min_beep_interval', 'max_beep_interval', 'flash_duration', 'head_offset',
        'waveform_size', 'screen_slot_name', 'glow_slot_name')}
    mesh = unreal.load_asset(MESH)
    LOG['mesh_slots'] = [str(m.get_editor_property('material_slot_name')) for m in mesh.get_editor_property('static_materials')]
    # BP_BoarRadarGadget の Mesh Component が SM_BoarRadar を使っているか。
    gen = unreal.load_object(None, BPS[2] + '.BP_BoarRadarGadget_C')
    sub = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
    handles = sub.k2_gather_subobject_data_for_blueprint(unreal.load_asset(BPS[2]))
    comps = []
    for h in handles:
        d = unreal.SubobjectDataBlueprintFunctionLibrary.get_data(h)
        o = unreal.SubobjectDataBlueprintFunctionLibrary.get_object(d)
        if isinstance(o, unreal.StaticMeshComponent):
            comps.append({'name': o.get_name(), 'mesh': o.get_editor_property('static_mesh').get_path_name() if o.get_editor_property('static_mesh') else None})
    LOG['radar_meshes'] = comps


def validate():
    reg = unreal.AssetRegistryHelpers.get_asset_registry()
    datas = [reg.get_asset_by_object_path(p + '.' + p.rsplit('/', 1)[1]) for p in BPS + [DA, SOUND, MESH]]
    settings = unreal.ValidateAssetsSettings()
    settings.set_editor_property('skip_excluded_directories', False)
    settings.set_editor_property('show_if_no_failures', True)
    sub = unreal.get_editor_subsystem(unreal.EditorValidatorSubsystem)
    r = sub.validate_assets_with_settings(datas, settings)
    results = r[1] if isinstance(r, tuple) else r
    get = lambda k: results.get_editor_property(k) if hasattr(results, 'get_editor_property') else None
    LOG['validation'] = {'raw': str(r), 'checked': get('num_checked'), 'invalid': get('num_invalid'), 'warnings': get('num_warnings'),
                         'valid': get('num_valid'), 'skipped': get('num_skipped')}


try:
    compile_all()
    check_wiring()
    validate()
    LOG['ok'] = True
except Exception:
    LOG['ok'] = False
    LOG['error'] = traceback.format_exc()
    unreal.log_error(LOG['error'])

with open(os.path.join(ROOT, 'Logs', 'ue_verify_radar_presentation.json'), 'w', encoding='utf-8') as f:
    json.dump(LOG, f, ensure_ascii=False, indent=2)
unreal.log_warning('COMPLETE ue_verify_radar_presentation ok=%s' % LOG['ok'])
